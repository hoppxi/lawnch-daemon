{
  lib,
  pkgs,
  lawnch-daemon,
  defaultModules ? { },
  ...
}:

with lib;

let
  moduleSubmodule = types.submodule {
    options = {
      enable = mkOption {
        type = types.bool;
        default = true;
        description = "Whether this module is enabled in lawnchd.";
      };

      package = mkOption {
        type = types.nullOr types.package;
        default = null;
        description = "Optional derivation providing lib/liblawnch-<id>.so.";
      };

      settings = mkOption {
        type = types.attrsOf types.anything;
        default = { };
        description = "Module-specific settings written under [module.<id>].";
      };
    };
  };
in
{
  options.services.lawnchd = {
    enable = mkEnableOption "lawnchd headless launcher daemon";

    package = mkOption {
      type = types.package;
      default = lawnch-daemon;
      description = "lawnch-daemon package providing lawnchd and lawnchctl.";
    };

    autoStart = mkOption {
      type = types.bool;
      default = true;
      description = "Whether to start lawnchd automatically via a systemd user service.";
    };

    socketPath = mkOption {
      type = types.nullOr types.str;
      default = null;
      description = "Optional custom UNIX socket path passed via --socket (default: $XDG_RUNTIME_DIR/lawnchd.sock).";
    };

    clientId = mkOption {
      type = types.nullOr types.str;
      default = null;
      description = "Optional client_id namespace passed via --client-id (default: lawnchd).";
    };

    stateDir = mkOption {
      type = types.nullOr types.str;
      default = null;
      description = "Optional State DB base directory passed via --state-dir.";
    };

    cacheDir = mkOption {
      type = types.nullOr types.str;
      default = null;
      description = "Optional Cache DB base directory passed via --cache-dir.";
    };

    stateDbPath = mkOption {
      type = types.nullOr types.str;
      default = null;
      description = "Optional explicit State SQLite DB path passed via --state-db.";
    };

    cacheDbPath = mkOption {
      type = types.nullOr types.str;
      default = null;
      description = "Optional explicit Cache SQLite DB path passed via --cache-db.";
    };

    moduleDirs = mkOption {
      type = types.listOf types.str;
      default = [ ];
      description = "Explicit module search directories passed via --module-dir.";
    };

    resolveIcons = mkOption {
      type = types.bool;
      default = true;
      description = "Resolve freedesktop icon paths in query results.";
    };

    verbose = mkOption {
      type = types.bool;
      default = false;
      description = "Enable verbose debug logging on lawnchd.";
    };

    printLogs = mkOption {
      type = types.bool;
      default = false;
      description = "Mirror lawnchd logs to stderr instead of only logging to file.";
    };

    extraArgs = mkOption {
      type = types.listOf types.str;
      default = [ ];
      description = "Extra command-line arguments passed to lawnchd.";
    };

    moduleRepository = mkOption {
      type = types.attrsOf types.package;
      default = defaultModules;
      description = "Attribute set mapping module IDs to derivations providing lib/liblawnch-<id>.so (defaults to lawnch-modules.packages.<system>).";
    };

    modules = mkOption {
      type = types.attrsOf moduleSubmodule;
      default = { };
      description = "Per-module packages, enable flags, and TOML settings under [module.<id>].";
    };

    settings = mkOption {
      type = (pkgs.formats.toml { }).type;
      default = { };
      description = "Core configuration written to lawnchd/config.toml.";
    };
  };
}
