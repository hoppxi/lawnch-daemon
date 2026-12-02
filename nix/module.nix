{
  config,
  lib,
  pkgs,
  lawnch-daemon,
  defaultModules ? { },
  platform ? "home-manager",
  ...
}:

with lib;

let
  cfg = config.services.lawnchd;
  isHm = platform == "home-manager";
  tomlFormat = pkgs.formats.toml { };

  optsDecl = import ./options.nix {
    inherit
      lib
      pkgs
      lawnch-daemon
      defaultModules
      ;
  };

  moduleToml = mapAttrs (_name: mCfg: { enable = mCfg.enable; } // mCfg.settings) cfg.modules;

  mergedSettings = recursiveUpdate cfg.settings (
    optionalAttrs (moduleToml != { }) { module = moduleToml; }
  );

  hasTomlConfig = mergedSettings != { };
  configFile = tomlFormat.generate "lawnchd-config.toml" mergedSettings;

  resolveModulePkg =
    name: mCfg:
    if !mCfg.enable then
      null
    else if mCfg.package != null then
      mCfg.package
    else if cfg.moduleRepository ? ${name} then
      cfg.moduleRepository.${name}
    else
      null;

  enabledModulePkgs = filter (pkg: pkg != null) (mapAttrsToList resolveModulePkg cfg.modules);

  modulesBundle =
    if enabledModulePkgs != [ ] then
      pkgs.symlinkJoin {
        name = "lawnchd-modules";
        paths = enabledModulePkgs;
      }
    else
      null;

  allModuleDirs = cfg.moduleDirs ++ optionals (modulesBundle != null) [ "${modulesBundle}/lib" ];

  daemonArgs =
    optionals hasTomlConfig [
      "--config"
      (toString configFile)
    ]
    ++ optionals (cfg.socketPath != null) [
      "--socket"
      cfg.socketPath
    ]
    ++ optionals (cfg.clientId != null) [
      "--client-id"
      cfg.clientId
    ]
    ++ optionals (cfg.stateDir != null) [
      "--state-dir"
      cfg.stateDir
    ]
    ++ optionals (cfg.cacheDir != null) [
      "--cache-dir"
      cfg.cacheDir
    ]
    ++ optionals (cfg.stateDbPath != null) [
      "--state-db"
      cfg.stateDbPath
    ]
    ++ optionals (cfg.cacheDbPath != null) [
      "--cache-db"
      cfg.cacheDbPath
    ]
    ++ concatMap (dir: [
      "--module-dir"
      dir
    ]) allModuleDirs
    ++ optionals (!cfg.resolveIcons) [ "--no-icons" ]
    ++ optionals cfg.verbose [ "--verbose" ]
    ++ optionals cfg.printLogs [ "--print-logs" ]
    ++ cfg.extraArgs;

  execLine = concatStringsSep " " ([ "${cfg.package}/bin/lawnchd" ] ++ map escapeShellArg daemonArgs);

  hmConfig = mkMerge [
    {
      home.packages = [ cfg.package ];
    }
    (mkIf hasTomlConfig {
      xdg.configFile."lawnchd/config.toml".source = configFile;
    })
    (mkIf cfg.autoStart {
      systemd.user.services.lawnchd = {
        Unit = {
          Description = "Lawnch headless launcher daemon";
          After = [ "default.target" ];
        };
        Service = {
          ExecStart = execLine;
          Restart = "on-failure";
          RestartSec = 2;
        };
        Install = {
          WantedBy = [ "default.target" ];
        };
      };
    })
  ];

  nixosConfig = mkMerge [
    {
      environment.systemPackages = [ cfg.package ];
    }
    (mkIf hasTomlConfig {
      environment.etc."xdg/lawnchd/config.toml".source = configFile;
    })
    (mkIf cfg.autoStart {
      systemd.user.services.lawnchd = {
        description = "Lawnch headless launcher daemon";
        wantedBy = [ "default.target" ];
        serviceConfig = {
          ExecStart = execLine;
          Restart = "on-failure";
          RestartSec = 2;
        };
      };
    })
  ];
in
{
  inherit (optsDecl) options;
  config = mkIf cfg.enable (if isHm then hmConfig else nixosConfig);
}
