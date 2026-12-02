# lawnch-daemon

`lawnch-daemon` wraps [`liblawnch`](https://github.com/hoppxi/lawnch) in a headless UNIX-socket daemon (`lawnchd`) and provides a scriptable client (`lawnchctl`). This program exsts so any external client can query modules, navigate submenus, activate actions, manage history, pins and modules over NDJSON without linking `liblawnch.so`.

### building

```bash
cmake -B build -DBUILD_TESTING=ON
cmake --build build -j$(nproc)
# run test
ctest --test-dir build --output-on-failure
```

### nix

```bash
nix build -L
nix flake check
nix develop
```

### usage

```bash
lawnchd --module-dir /path/to/lib/modules --print-logs --verbose

lawnchctl ping
lawnchctl modules --enabled
lawnchctl query -m app firefox
lawnchctl --json query "2 + 2"
lawnchctl activate 1:0 --record-history
lawnchctl kill
```

## installtion

```nix
# inputs.lawnch-daemon.homeModules.lawnchd (or nixosModules.lawnchd)
imports = [ inputs.lawnch-daemon.homeModules.lawnchd ];

services.lawnchd = {
  enable = true;
  # moduleRepository defaults to lawnch-modules.packages.${pkgs.system}
  # use: lawnchctl module-install <module-id>, for other than offical modules
  settings = {
    launch.terminal = "foot";
    results.limit = 50;
  };
  modules.app.enable = true;
  modules.powermenu = {
    enable = true;
    settings.order = [ "lockscreen" "shutdown" "reboot" ];
  };
};
```
