{
  description = "Headless background daemon (lawnchd) and CLI client (lawnchctl) for liblawnch";

  inputs = {
    nixpkgs.url = "github:nixos/nixpkgs/nixos-unstable";

    lawnch = {
      url = "github:hoppxi/lawnch";
      inputs.nixpkgs.follows = "nixpkgs";
    };

    lawnch-modules = {
      url = "github:hoppxi/lawnch-modules";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs = inputs: import ./nix inputs;
}
