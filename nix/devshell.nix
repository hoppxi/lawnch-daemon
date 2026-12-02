{
  pkgs,
  inputsFrom ? [ ],
  extraPackages ? [ ],
}:

pkgs.mkShell {
  inherit inputsFrom;
  packages =
    (with pkgs; [
      pkg-config
    ])
    ++ extraPackages;
}
