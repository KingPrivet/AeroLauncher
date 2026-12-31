#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
source "$root/packaging/linux/common.sh"

[[ $# -le 1 ]] || aero_die 'Usage: build-deb.sh [output-directory]'
output=${1:-"$PWD/dist"}
aero_validate_checkout "$root"
if [[ -n ${AERO_BUILD_DIR:-} ]]; then
    mkdir -p -- "$AERO_BUILD_DIR"
    build=$(cd -- "$AERO_BUILD_DIR" && pwd)
else
    build=$(mktemp -d "${TMPDIR:-/tmp}/aerolauncher-deb-build.XXXXXXXX")
    trap 'rm -rf -- "$build"' EXIT
fi
# The package script validates the release and architecture against os-release.
source /etc/os-release
aero_configure "$root" "$build" "${ID}-${VERSION_ID}-amd64"
aero_build_and_check "$build"
bash "$root/packaging/deb/package-deb.sh" "$build" "$output"
