#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
source "$root/packaging/linux/common.sh"

[[ $# -eq 2 ]] || aero_die 'Usage: package-deb.sh <configured build-directory> <output-directory>'
build=$1
mkdir -p -- "$2"
output=$(cd -- "$2" && pwd)
version=$(aero_version "$root")
arch=$(dpkg --print-architecture)
[[ $arch = amd64 ]] || aero_die 'These .deb recipes currently target amd64 only'

source /etc/os-release
case "${ID:-}:${VERSION_ID:-}" in
    debian:13) target=debian13 ;;
    ubuntu:26.04|ubuntu:26.10) target=ubuntu$VERSION_ID ;;
    *) aero_die "Unsupported .deb build host: ${ID:-unknown} ${VERSION_ID:-unknown}" ;;
esac
pkg=aerolauncher
revision=${AERO_DEB_REVISION:-1}
[[ $revision =~ ^[1-9][0-9]*$ ]] || aero_die 'AERO_DEB_REVISION must be a positive integer'
pkgversion="$version-$revision~$target"

work=$(mktemp -d "${TMPDIR:-/tmp}/aerolauncher-deb-package.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
stage="$work/$pkg"
mkdir -p -- "$stage/DEBIAN" "$work/debian"

if [[ -n ${AERO_DEB_STAGE:-} ]]; then
    # For dev/test containers with a separately prepared stage. Do not edit that directory.
    [[ -d "$AERO_DEB_STAGE/usr" && ! -e "$AERO_DEB_STAGE/DEBIAN" ]] || aero_die 'AERO_DEB_STAGE must contain staged usr/ and not DEBIAN/'
    cp -a -- "$AERO_DEB_STAGE/usr" "$stage/"
else
    DESTDIR="$stage" cmake --install "$build" --prefix /usr --config Release
fi
aero_verify_staging "$stage"

# Use distro symbols metadata to calculate the correct binary package names
# (e.g. t64 and other distro-specific ABI differences) and minimum versions.
cat > "$work/debian/control" <<'CONTROL'
Source: aerolauncher
Section: games
Priority: optional
Maintainer: KingPrivet <197280387+KingPrivet@users.noreply.github.com>
Standards-Version: 4.7.2

Package: aerolauncher
Architecture: amd64
Description: Frutiger Aero-themed Minecraft Java Edition launcher
CONTROL
shlibdeps_cmd=${AERO_DEB_SHLIBDEPS_CMD:-dpkg-shlibdeps}
if [[ $shlibdeps_cmd = */* ]]; then
    shlibdeps_cmd=$(realpath -- "$shlibdeps_cmd")
fi
shlib_info=$(cd -- "$work" && "$shlibdeps_cmd" -O "-e$stage/usr/bin/aerolauncher")
shlib_deps=$(printf '%s\n' "$shlib_info" | sed -n 's/^shlibs:Depends=//p')
[[ -n "$shlib_deps" ]] || aero_die 'dpkg-shlibdeps did not produce runtime library dependencies'

# Image/platform plugins are loaded dynamically, so shlibdeps cannot list them.
# Wayland is a recommendation: X11 remains supported when it is not installed.
install -d "$stage/usr/share/doc/$pkg"
install -m 644 "$root/COPYING.md" "$stage/usr/share/doc/$pkg/third-party-notices"
gzip -n -9 "$stage/usr/share/doc/$pkg/third-party-notices"
cat > "$stage/usr/share/doc/$pkg/copyright" <<'COPYRIGHT'
Upstream-Name: AeroLauncher
Source: https://github.com/KingPrivet/AeroLauncher

Copyright: Aero Launcher, Prism Launcher, PolyMC and MultiMC contributors
License: GPL-3
 Aero Launcher is distributed under the GNU General Public License, version 3.
 Individual files and bundled components may specify additional licenses.
 See third-party-notices.gz and the source tree for the applicable notices.
 On Debian systems the full license text is in /usr/share/common-licenses/GPL-3.
COPYRIGHT
size=$(du -sk "$stage/usr" | cut -f 1)
cat > "$stage/DEBIAN/control" <<CONTROL
Package: $pkg
Version: $pkgversion
Architecture: $arch
Section: games
Priority: optional
Maintainer: KingPrivet <197280387+KingPrivet@users.noreply.github.com>
Installed-Size: $size
Homepage: https://github.com/KingPrivet/AeroLauncher
Depends: $shlib_deps, qt6-qpa-plugins, qt6-svg-plugins
Recommends: qt6-wayland, openjdk-21-jre | java-runtime, qt6-image-formats-plugins
Suggests: libglfw3, libopenal1, libgamemode0
Description: Frutiger Aero-themed Minecraft Java Edition launcher
 AeroLauncher manages Minecraft Java Edition instances, mods and setups.
 This package uses the distribution's Qt and Java packages and leaves
 launcher updates to the operating system package manager.
CONTROL
(
    cd -- "$stage"
    find usr -type f -print0 | LC_ALL=C sort -z | xargs -0r md5sum > DEBIAN/md5sums
)
out="$output/${pkg}_${pkgversion}_${arch}.deb"
dpkg-deb --root-owner-group --build "$stage" "$work/output.deb"
dpkg-deb --field "$work/output.deb" Package Version Architecture Depends
mv -- "$work/output.deb" "$out"
printf 'Package: %s\n' "$out"
