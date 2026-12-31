# Aero Launcher on NixOS

Aero Launcher has a native Nix package for **x86_64-linux**. The flake builds Aero
from this repository, with the exact dependency revisions in `flake.lock`. It
installs the executable and the desktop entry, including Qt, Java, and the
native libraries needed by the game. It does not import the installed Prism
Launcher package, require an AppImage, or ask you to trust an extra binary cache.

## Add it to your system

Add this input to your existing NixOS flake. Pin it to an Aero Launcher release
tag instead of building from a moving branch:

```nix
inputs.aerolauncher.url = "github:KingPrivet/AeroLauncher/v1.0.1";
```

Add `aerolauncher` to your `outputs` argument list and add this module alongside
your existing `configuration.nix` in the host's `nixpkgs.lib.nixosSystem.modules`:

```nix
({ pkgs, ... }: {
  environment.systemPackages = [
    aerolauncher.packages.${pkgs.stdenv.hostPlatform.system}.aerolauncher
  ];
})
```

Apply your configuration with `sudo nixos-rebuild switch --flake .#YOUR_HOST`.
Launch **Aero Launcher** from the app menu or run `aerolauncher`. The built-in
launcher updater is disabled; update the input in your system flake and rebuild
to change versions.

The package uses Java 8, 17, 21, and 25 from nixpkgs. Downloading other Java
builds from inside the launcher is disabled on NixOS so it does not select a
binary that cannot run there. The first build may take a while.

## Try it without changing your system

```sh
nix run 'github:KingPrivet/AeroLauncher/v1.0.1#aerolauncher'
```

## Build and validate from a checkout

```sh
nix flake check --no-build --no-write-lock-file
nix flake check --print-build-logs --no-write-lock-file
nix build --print-build-logs --no-write-lock-file .#aerolauncher
```

The check builds the launcher, runs its CTest suite, and checks the package's
binary, desktop metadata, icon, and Java helper JARs. Building inside Nix does
not require a local libnbtplusplus checkout. With untracked local changes, use
`path:$PWD#aerolauncher` instead of `.#aerolauncher`; the latter evaluates a
Git flake and excludes untracked files.

On a system without flakes, run `nix-build -A aerolauncher` from the checkout.
The build uses the same pinned dependencies. For advanced customization, the
flake overlay exposes `aerolauncher` and `aerolauncher-unwrapped`. Prefer the
wrapped package for desktop use.

Aero Launcher remains a fork of Prism Launcher; the upstream project and
contributors are credited in the project README and source files.
