# Native Linux packages

The packages target **x86_64**. Use the build matching your distribution, not a package from a different release. They use the distribution's Qt and Java packages and are updated via the package manager, not the in-app updater. A matching Java installation must be available to run Minecraft; older Minecraft versions can require older Java versions.

| System | Package | Install |
| --- | --- | --- |
| Debian 13 | `aerolauncher_*~debian13_amd64.deb` | `sudo apt install ./aerolauncher_*~debian13_amd64.deb` |
| Ubuntu 26.04 LTS | `aerolauncher_*~ubuntu26.04_amd64.deb` | `sudo apt install ./aerolauncher_*~ubuntu26.04_amd64.deb` |
| Ubuntu 26.10 | `aerolauncher_*~ubuntu26.10_amd64.deb` | `sudo apt install ./aerolauncher_*~ubuntu26.10_amd64.deb` |
| Arch Linux | `aerolauncher-*-x86_64.pkg.tar.zst` | `sudo pacman -U ./aerolauncher-*-x86_64.pkg.tar.zst` |

For installation from source, use a checkout of the exact release you want, then initialize the pinned library with `git submodule update --init libraries/libnbtplusplus`.

## Debian / Ubuntu

On the target distro version:

```sh
sudo apt update
xargs -r sudo apt-get install -y --no-install-recommends < packaging/deb/build-deps.txt
bash packaging/deb/build-deb.sh "$PWD/dist"
```

Ubuntu must have the official `universe` component enabled for Qt and other development dependencies. The script runs CTest with Qt offscreen before staging the package. Its generated dependency list comes from the actual executable and the selected distro's library metadata. `AERO_BUILD_JOBS` controls parallelism (default: 2), and `AERO_BUILD_DIR` can preserve the CMake build directory for reuse.

To package an existing **already-tested** Release build on the same distribution, use `bash packaging/deb/package-deb.sh <build-directory> <output-directory>`.

## Arch

```sh
bash packaging/arch/build-pkg.sh --print-deps | xargs -r sudo pacman -S --needed
bash packaging/arch/build-pkg.sh "$PWD/dist"
```

Start on a fully updated Arch install with `base-devel`. The second command must run as an ordinary user. It wraps the repository-local PKGBUILD, builds from the current checkout, and runs its `check()` before packaging. Use an empty output directory when building several versions; install the exact package you intend rather than every matching file.
