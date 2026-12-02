{
  pkgs,
  liblawnch,
  ...
}:

pkgs.stdenv.mkDerivation {
  pname = "lawnch-daemon";
  version = "0.1.0-alpha";

  src = ../.;

  nativeBuildInputs = with pkgs; [
    cmake
    pkg-config
  ];

  buildInputs = [
    liblawnch
    pkgs.tomlplusplus
    pkgs.cli11
  ];

  cmakeFlags = [
    "-DCMAKE_BUILD_TYPE=Release"
    "-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON"
  ];

  doCheck = true;
  enableParallelBuilding = true;

  meta = with pkgs.lib; {
    description = "Headless background daemon (lawnchd) and CLI client (lawnchctl) for liblawnch";
    homepage = "https://github.com/hoppxi/lawnch-daemon";
    license = licenses.mit;
    platforms = platforms.linux;
    mainProgram = "lawnchd";
  };
}
