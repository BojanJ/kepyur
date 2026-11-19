# kepyur-hd environment (same nixpkgs pin as ../kepyur):  nix-shell --run 'python3 spike/analyze.py ...'
# native/: nix-shell --run 'cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release && cmake --build native/build -j'
let
  nixpkgs = fetchTarball {
    url = "https://github.com/NixOS/nixpkgs/archive/b5d476ea3060e8e5a804609137458c695a90fc0e.tar.gz";
    sha256 = "0bcj93n4sxr8sfd72g7fkxkw2yvi94022341vlampwyjvrlb9zpv";
  };
  pkgs = import nixpkgs { };
in
pkgs.mkShell { packages = [ (pkgs.python3.withPackages (ps: [ ps.numpy ps.matplotlib ])) pkgs.cmake pkgs.gcc pkgs.gnumake ]; }
