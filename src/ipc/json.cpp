#include "json.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace Lawnch::Ipc::Json {

bool Value::as_bool(bool fallback) const noexcept {
  return type_ == Type::Bool ? bool_val_ : fallback;
}

int64_t Value::as_int(int64_t fallback) const noexcept {
  if (type_ == Type::Int)
    return int_val_;
  if (type_ == Type::Double)
    return static_cast<int64_t>(double_val_);
  return fallback;
}

double Value::as_double(double fallback) const noexcept {
  if (type_ == Type::Double)
    return double_val_;
  if (type_ == Type::Int)
    return static_cast<double>(int_val_);
  return fallback;
}

std::string Value::as_string(const std::string &fallback) const {
  return type_ == Type::String ? str_val_ : fallback;
}

std::vector<std::string> Value::as_string_list() const {
  std::vector<std::string> out;
  if (type_ != Type::Array)
    return out;
  out.reserve(arr_val_.size());
  for (const auto &item : arr_val_) {
    if (item.is_string()) {
      out.push_back(item.as_string());
    }
  }
  return out;
}

void Value::push(Value v) {
  if (type_ != Type::Array) {
    type_ = Type::Array;
    arr_val_.clear();
  }
  arr_val_.push_back(std::move(v));
}

void Value::set(const std::string &key, Value v) {
  if (type_ != Type::Object) {
    type_ = Type::Object;
    obj_val_.clear();
  }
  for (auto &[k, val] : obj_val_) {
    if (k == key) {
      val = std::move(v);
      return;
    }
  }
  obj_val_.emplace_back(key, std::move(v));
}

const Value *Value::find(const std::string &key) const {
  if (type_ != Type::Object)
    return nullptr;
  for (const auto &[k, val] : obj_val_) {
    if (k == key)
      return &val;
  }
  return nullptr;
}

bool Value::get_bool(const std::string &key, bool fallback) const {
  const Value *v = find(key);
  return v ? v->as_bool(fallback) : fallback;
}

int64_t Value::get_int(const std::string &key, int64_t fallback) const {
  const Value *v = find(key);
  return v ? v->as_int(fallback) : fallback;
}

std::string Value::get_string(const std::string &key,
                              const std::string &fallback) const {
  const Value *v = find(key);
  return v ? v->as_string(fallback) : fallback;
}

namespace {

constexpr int kMaxNestingDepth = 128;

void write_escaped(std::ostringstream &out, const std::string &s) {
  out << '"';
  for (unsigned char c : s) {
    switch (c) {
    case '"':
      out << "\\\"";
      break;
    case '\\':
      out << "\\\\";
      break;
    case '\b':
      out << "\\b";
      break;
    case '\f':
      out << "\\f";
      break;
    case '\n':
      out << "\\n";
      break;
    case '\r':
      out << "\\r";
      break;
    case '\t':
      out << "\\t";
      break;
    default:
      if (c < 0x20) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
        out << buf;
      } else {
        out << static_cast<char>(c);
      }
      break;
    }
  }
  out << '"';
}

void write_indent(std::ostringstream &out, int indent) {
  for (int i = 0; i < indent; ++i)
    out << ' ';
}

void dump_value(std::ostringstream &out, const Value &v, bool pretty,
                int indent) {
  switch (v.type()) {
  case Value::Type::Null:
    out << "null";
    break;
  case Value::Type::Bool:
    out << (v.as_bool() ? "true" : "false");
    break;
  case Value::Type::Int:
    out << v.as_int();
    break;
  case Value::Type::Double:
    out << v.as_double();
    break;
  case Value::Type::String:
    write_escaped(out, v.as_string());
    break;
  case Value::Type::Array: {
    const auto &items = v.items();
    if (items.empty()) {
      out << "[]";
      break;
    }
    out << '[';
    for (size_t i = 0; i < items.size(); ++i) {
      if (i > 0)
        out << ',';
      if (pretty) {
        out << '\n';
        write_indent(out, indent + 2);
      }
      dump_value(out, items[i], pretty, indent + 2);
    }
    if (pretty) {
      out << '\n';
      write_indent(out, indent);
    }
    out << ']';
    break;
  }
  case Value::Type::Object: {
    const auto &entries = v.entries();
    if (entries.empty()) {
      out << "{}";
      break;
    }
    out << '{';
    for (size_t i = 0; i < entries.size(); ++i) {
      if (i > 0)
        out << ',';
      if (pretty) {
        out << '\n';
        write_indent(out, indent + 2);
      }
      write_escaped(out, entries[i].first);
      out << (pretty ? ": " : ":");
      dump_value(out, entries[i].second, pretty, indent + 2);
    }
    if (pretty) {
      out << '\n';
      write_indent(out, indent);
    }
    out << '}';
    break;
  }
  }
}

void append_utf8(std::string &out, uint32_t cp) {
  if (cp <= 0x7F) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FF) {
    out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp <= 0xFFFF) {
    out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp <= 0x10FFFF) {
    out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    throw std::runtime_error("Invalid Unicode codepoint in JSON");
  }
}

class Parser {
public:
  explicit Parser(const std::string &src) : src_(src) {}

  Value parse_root() {
    skip_ws();
    Value v = parse_value(0);
    skip_ws();
    if (pos_ != src_.size()) {
      throw std::runtime_error("Unexpected trailing characters in JSON");
    }
    return v;
  }

private:
  void skip_ws() {
    while (pos_ < src_.size() &&
           std::isspace(static_cast<unsigned char>(src_[pos_]))) {
      ++pos_;
    }
  }

  char peek() const { return pos_ < src_.size() ? src_[pos_] : '\0'; }

  char get() {
    if (pos_ >= src_.size())
      throw std::runtime_error("Unexpected end of JSON input");
    return src_[pos_++];
  }

  uint32_t parse_hex4() {
    if (pos_ + 4 > src_.size())
      throw std::runtime_error("Incomplete \\u escape in JSON");
    uint32_t val = 0;
    for (int i = 0; i < 4; ++i) {
      char c = src_[pos_++];
      val <<= 4;
      if (c >= '0' && c <= '9')
        val |= static_cast<uint32_t>(c - '0');
      else if (c >= 'a' && c <= 'f')
        val |= static_cast<uint32_t>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F')
        val |= static_cast<uint32_t>(c - 'A' + 10);
      else
        throw std::runtime_error("Invalid hex digit in \\u escape");
    }
    return val;
  }

  std::string parse_string() {
    if (get() != '"')
      throw std::runtime_error("Expected '\"'");
    std::string out;
    while (true) {
      char c = get();
      if (c == '"')
        return out;
      if (static_cast<unsigned char>(c) < 0x20)
        throw std::runtime_error("Unescaped control character in JSON string");
      if (c == '\\') {
        char esc = get();
        switch (esc) {
        case '"':
          out.push_back('"');
          break;
        case '\\':
          out.push_back('\\');
          break;
        case '/':
          out.push_back('/');
          break;
        case 'b':
          out.push_back('\b');
          break;
        case 'f':
          out.push_back('\f');
          break;
        case 'n':
          out.push_back('\n');
          break;
        case 'r':
          out.push_back('\r');
          break;
        case 't':
          out.push_back('\t');
          break;
        case 'u': {
          uint32_t cp = parse_hex4();
          if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 2 <= src_.size() &&
              src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
            pos_ += 2;
            uint32_t low = parse_hex4();
            if (low >= 0xDC00 && low <= 0xDFFF) {
              cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
            }
          }
          append_utf8(out, cp);
          break;
        }
        default:
          throw std::runtime_error("Invalid escape sequence in JSON string");
        }
      } else {
        out.push_back(c);
      }
    }
  }

  Value parse_number() {
    size_t start = pos_;
    if (peek() == '-')
      ++pos_;
    if (!std::isdigit(static_cast<unsigned char>(peek())))
      throw std::runtime_error("Invalid JSON number");
    while (std::isdigit(static_cast<unsigned char>(peek())))
      ++pos_;

    bool is_float = false;
    if (peek() == '.') {
      is_float = true;
      ++pos_;
      if (!std::isdigit(static_cast<unsigned char>(peek())))
        throw std::runtime_error("Invalid JSON fractional number");
      while (std::isdigit(static_cast<unsigned char>(peek())))
        ++pos_;
    }
    if (peek() == 'e' || peek() == 'E') {
      is_float = true;
      ++pos_;
      if (peek() == '+' || peek() == '-')
        ++pos_;
      if (!std::isdigit(static_cast<unsigned char>(peek())))
        throw std::runtime_error("Invalid JSON exponent");
      while (std::isdigit(static_cast<unsigned char>(peek())))
        ++pos_;
    }

    std::string token = src_.substr(start, pos_ - start);
    if (is_float) {
      return Value(std::strtod(token.c_str(), nullptr));
    }
    return Value(
        static_cast<int64_t>(std::strtoll(token.c_str(), nullptr, 10)));
  }

  Value parse_array(int depth) {
    get(); // '['
    Value arr = Value::array();
    skip_ws();
    if (peek() == ']') {
      get();
      return arr;
    }
    while (true) {
      skip_ws();
      arr.push(parse_value(depth + 1));
      skip_ws();
      char next = get();
      if (next == ']')
        return arr;
      if (next != ',')
        throw std::runtime_error("Expected ',' or ']' in JSON array");
    }
  }

  Value parse_object(int depth) {
    get(); // '{'
    Value obj = Value::object();
    skip_ws();
    if (peek() == '}') {
      get();
      return obj;
    }
    while (true) {
      skip_ws();
      std::string key = parse_string();
      skip_ws();
      if (get() != ':')
        throw std::runtime_error("Expected ':' after JSON object key");
      skip_ws();
      obj.set(key, parse_value(depth + 1));
      skip_ws();
      char next = get();
      if (next == '}')
        return obj;
      if (next != ',')
        throw std::runtime_error("Expected ',' or '}' in JSON object");
    }
  }

  Value parse_value(int depth) {
    if (depth > kMaxNestingDepth) {
      throw std::runtime_error("JSON nesting depth exceeded");
    }
    skip_ws();
    char c = peek();
    if (c == '"')
      return Value(parse_string());
    if (c == '{')
      return parse_object(depth);
    if (c == '[')
      return parse_array(depth);
    if (c == 't' && src_.compare(pos_, 4, "true") == 0) {
      pos_ += 4;
      return Value(true);
    }
    if (c == 'f' && src_.compare(pos_, 5, "false") == 0) {
      pos_ += 5;
      return Value(false);
    }
    if (c == 'n' && src_.compare(pos_, 4, "null") == 0) {
      pos_ += 4;
      return Value(nullptr);
    }
    if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
      return parse_number();
    }
    throw std::runtime_error("Unexpected token in JSON input");
  }

  const std::string &src_;
  size_t pos_ = 0;
};

} // namespace

std::string Value::dump(bool pretty, int indent) const {
  std::ostringstream out;
  dump_value(out, *this, pretty, indent);
  return out.str();
}

Value parse(const std::string &text) {
  Parser p(text);
  return p.parse_root();
}

} // namespace Lawnch::Ipc::Json
