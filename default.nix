# The non-flake entry point uses the very same locked dependencies as the flake.
let
  inputs = (builtins.fromJSON (builtins.readFile ./flake.lock)).nodes;
  nixpkgs = inputs.nixpkgs.locked;
  nbt = inputs.libnbtplusplus.locked;
  pkgs = import (builtins.fetchTarball {
    inherit (nixpkgs) url;
    sha256 = nixpkgs.narHash;
  }) { };
  libnbtplusplus = builtins.fetchTarball {
    url = "https://github.com/${nbt.owner}/${nbt.repo}/archive/${nbt.rev}.tar.gz";
    sha256 = nbt.narHash;
  };
in
import ./nix/packages.nix { inherit pkgs libnbtplusplus; }
