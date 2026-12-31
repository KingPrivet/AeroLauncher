{
  description = "Aero Launcher, a native Minecraft launcher with a Frutiger Aero theme";

  inputs = {
    nixpkgs.url = "https://channels.nixos.org/nixos-unstable/nixexprs.tar.xz";

    # Match the gitlink in libraries/libnbtplusplus so all packages build the same dependency.
    libnbtplusplus = {
      url = "github:PrismLauncher/libnbtplusplus/3538933614059f0f44388a2b16f3db25ce42285b";
      flake = false;
    };
  };

  outputs =
    { self, nixpkgs, libnbtplusplus }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
      aeroPackages = import ./nix/packages.nix { inherit pkgs libnbtplusplus; };
    in
    {
      packages.${system} = aeroPackages // {
        default = aeroPackages.aerolauncher;
      };

      checks.${system}.package-layout = import ./nix/check-package.nix {
        inherit pkgs;
        package = self.packages.${system}.default;
      };

      overlays.default =
        final: prev:
        import ./nix/packages.nix {
          inherit libnbtplusplus;
          pkgs = final;
        };

      devShells.${system}.default = (pkgs.mkShell.override { inherit (pkgs.llvmPackages_22) stdenv; }) {
        inputsFrom = [ aeroPackages.aerolauncher-unwrapped ];
        packages = [ pkgs.llvmPackages_22.clang-tools ];
        inherit (aeroPackages.aerolauncher-unwrapped) cmakeFlags;
        cmakeBuildType = "Debug";
      };

      formatter.${system} = pkgs.nixfmt-rfc-style;
    };
}
