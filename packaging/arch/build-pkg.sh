#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
source "$root/packaging/linux/common.sh"
recipe="$root/packaging/arch/PKGBUILD"

if [[ ${1:-} = --print-deps && $# -eq 1 ]]; then
    # Do not pass dependency version operators to pacman -S.
    source "$recipe"
    deps=("${depends[@]}" "${makedepends[@]}")
    for dep in "${deps[@]}"; do
        printf '%s\n' "${dep%%[<>=]*}"
    done
    exit
fi
[[ $# -le 1 ]] || aero_die 'Usage: build-pkg.sh [output-directory] or build-pkg.sh --print-deps'
[[ $EUID -ne 0 ]] || aero_die 'makepkg must run as an unprivileged user'
[[ $(uname -m) = x86_64 ]] || aero_die 'The Arch package currently targets x86_64 only'
aero_validate_checkout "$root"
source "$recipe"
version=$(aero_version "$root")
[[ $pkgver = "$version" ]] || aero_die "PKGBUILD version $pkgver does not match CMake version $version"

mkdir -p -- "${1:-"$PWD/dist"}"
PKGDEST=$(cd -- "${1:-"$PWD/dist"}" && pwd)
AEROLAUNCHER_SOURCE_ROOT=$root
export PKGDEST AEROLAUNCHER_SOURCE_ROOT
work=$(mktemp -d "${TMPDIR:-/tmp}/aerolauncher-arch.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
cp -- "$recipe" "$work/PKGBUILD"
cd -- "$work"
makepkg --cleanbuild --force --noconfirm

package_file="$PKGDEST/$pkgname-$pkgver-$pkgrel-x86_64.pkg.tar.zst"
[[ -s $package_file ]] || aero_die "makepkg did not produce the expected archive: $package_file"
pacman -Qip "$package_file"
printf 'Package: %s\n' "$package_file"
