# kepyur-hd spike environment (same nixpkgs pin as ../kepyur):  nix-shell --run 'python3 spike/analyze.py ...'
let
  nixpkgs = fetchTarball {
    url = "https://github.com/NixOS/nixpkgs/archive/b5d476ea3060e8e5a804609137458c695a90fc0e.tar.gz";
    sha256 = "0bcj93n4sxr8sfd72g7fkxkw2yvi94022341vlampwyjvrlb9zpv";
  };
  pkgs = import nixpkgs { };
in
pkgs.mkShell { packages = [ (pkgs.python3.withPackages (ps: [ ps.numpy ps.matplotlib ])) ]; }
