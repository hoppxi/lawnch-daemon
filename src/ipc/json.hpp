#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Lawnch::Ipc::Json {

class Value {
public:
  enum class Type { Null, Bool, Int, Double, String, Array, Object };

  using Array = std::vector<Value>;
  using Object = std::vector<std::pair<std::string, Value>>;

  Value() : type_(Type::Null) {}
  Value(std::nullptr_t) : type_(Type::Null) {}
  Value(bool b) : type_(Type::Bool), bool_val_(b) {}
  Value(int i) : type_(Type::Int), int_val_(i) {}
  Value(int64_t i) : type_(Type::Int), int_val_(i) {}
  Value(uint64_t i) : type_(Type::Int), int_val_(static_cast<int64_t>(i)) {}
  Value(double d) : type_(Type::Double), double_val_(d) {}
  Value(const char *s)
      : type_(s ? Type::String : Type::Null), str_val_(s ? s : "") {}
  Value(std::string s) : type_(Type::String), str_val_(std::move(s)) {}

  static Value array() {
    Value v;
    v.type_ = Type::Array;
    return v;
  }

  static Value object() {
    Value v;
    v.type_ = Type::Object;
    return v;
  }

  Type type() const noexcept { return type_; }
  bool is_null() const noexcept { return type_ == Type::Null; }
  bool is_bool() const noexcept { return type_ == Type::Bool; }
  bool is_int() const noexcept { return type_ == Type::Int; }
  bool is_double() const noexcept { return type_ == Type::Double; }
  bool is_number() const noexcept {
    return type_ == Type::Int || type_ == Type::Double;
  }
  bool is_string() const noexcept { return type_ == Type::String; }
  bool is_array() const noexcept { return type_ == Type::Array; }
  bool is_object() const noexcept { return type_ == Type::Object; }

  bool as_bool(bool fallback = false) const noexcept;
  int64_t as_int(int64_t fallback = 0) const noexcept;
  double as_double(double fallback = 0.0) const noexcept;
  std::string as_string(const std::string &fallback = "") const;
  std::vector<std::string> as_string_list() const;

  const Array &items() const noexcept { return arr_val_; }
  Array &items() noexcept { return arr_val_; }
  const Object &entries() const noexcept { return obj_val_; }
  Object &entries() noexcept { return obj_val_; }

  void push(Value v);
  void set(const std::string &key, Value v);
  const Value *find(const std::string &key) const;

  bool get_bool(const std::string &key, bool fallback = false) const;
  int64_t get_int(const std::string &key, int64_t fallback = 0) const;
  std::string get_string(const std::string &key,
                         const std::string &fallback = "") const;

  std::string dump(bool pretty = false, int indent = 0) const;

private:
  Type type_ = Type::Null;
  bool bool_val_ = false;
  int64_t int_val_ = 0;
  double double_val_ = 0.0;
  std::string str_val_;
  Array arr_val_;
  Object obj_val_;
};

Value parse(const std::string &text);

} // namespace Lawnch::Ipc::Json
