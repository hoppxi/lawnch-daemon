{
  self,
  nixpkgs,
  lawnch,
  lawnch-modules,
  ...
}:

let
  systems = [
    "x86_64-linux"
    "aarch64-linux"
  ];

  forAllSystems = nixpkgs.lib.genAttrs systems;

  mkPackages =
    system:
    let
      pkgs = nixpkgs.legacyPackages.${system};
      liblawnch = lawnch.packages.${system}.liblawnch;
      lawnch-daemon = import ./package.nix { inherit pkgs liblawnch; };
    in
    {
      inherit lawnch-daemon;
      lawnchd = lawnch-daemon;
      default = lawnch-daemon;
    };

  mkModule =
    platform:
    {
      config,
      lib,
      pkgs,
      ...
    }:
    let
      system = pkgs.stdenv.hostPlatform.system;
    in
    import ./module.nix {
      inherit
        config
        lib
        pkgs
        platform
        ;
      lawnch-daemon = self.packages.${system}.lawnch-daemon;
      defaultModules = lawnch-modules.packages.${system};
    };
in
{
  packages = forAllSystems mkPackages;

  checks = forAllSystems (system: {
    default = self.packages.${system}.lawnch-daemon;
  });

  devShells = forAllSystems (
    system:
    let
      pkgs = nixpkgs.legacyPackages.${system};
    in
    {
      default = import ./devshell.nix {
        inherit pkgs;
        inputsFrom = [ self.packages.${system}.lawnch-daemon ];
        extraPackages = with pkgs; [
          cmake
          gcc
          gdb
        ];
      };
    }
  );

  homeModules = {
    default = mkModule "home-manager";
    lawnch-daemon = mkModule "home-manager";
    lawnchd = mkModule "home-manager";
  };

  nixosModules = {
    default = mkModule "nixos";
    lawnch-daemon = mkModule "nixos";
    lawnchd = mkModule "nixos";
  };
}
