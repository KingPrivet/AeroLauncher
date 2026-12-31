{ pkgs, libnbtplusplus }:

let
  inherit (pkgs.llvmPackages_22) stdenv;

  aerolauncher-unwrapped = pkgs.callPackage ./unwrapped.nix {
    inherit stdenv libnbtplusplus;
  };
in
{
  inherit aerolauncher-unwrapped;
  aerolauncher = pkgs.callPackage ./wrapper.nix {
    inherit aerolauncher-unwrapped;
  };
}
