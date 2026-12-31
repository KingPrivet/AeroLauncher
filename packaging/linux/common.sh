#!/usr/bin/env bash
# Common CMake settings for packages that use distro libraries.

aero_die() {
    printf 'AeroLauncher: %s\n' "$*" >&2
    exit 1
}

aero_version() {
    local root=$1 name part
    local -a parts=()
    for name in MAJOR MINOR PATCH; do
        part=$(sed -nE "s/^[[:space:]]*set\\(Launcher_VERSION_${name}[[:space:]]+([0-9]+)\\).*$/\\1/p" "$root/CMakeLists.txt")
        [[ $part =~ ^[0-9]+$ ]] || aero_die "Could not read Launcher_VERSION_${name} from CMakeLists.txt"
        parts+=("$part")
    done
    printf '%s.%s.%s\n' "${parts[@]}"
}

aero_jobs() {
    local jobs=${AERO_BUILD_JOBS:-2}
    [[ $jobs =~ ^[1-9][0-9]*$ ]] || aero_die 'AERO_BUILD_JOBS must be a positive integer'
    printf '%s\n' "$jobs"
}

aero_validate_checkout() {
    local root=$1
    [[ -f "$root/CMakeLists.txt" ]] || aero_die "Not an AeroLauncher checkout: $root"
    [[ -f "$root/libraries/libnbtplusplus/CMakeLists.txt" ]] ||
        aero_die 'Missing libnbtplusplus. Initialize with git submodule update --init libraries/libnbtplusplus.'
}

aero_configure() {
    local root=$1 build=$2 platform=$3
    aero_validate_checkout "$root"
    cmake -S "$root" -B "$build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr \
        -DCMAKE_C_COMPILER_LAUNCHER= \
        -DCMAKE_CXX_COMPILER_LAUNCHER= \
        -DKDE_INSTALL_USE_QT_SYS_PATHS=OFF \
        -DBUILD_TESTING=ON \
        -DENABLE_LTO=OFF \
        -DLauncher_ENABLE_JAVA_DOWNLOADER=OFF \
        -DLauncher_ENABLE_GAMEMODE=ON \
        -DLauncher_UPDATER_GITHUB_REPO= \
        -DLauncher_BUILD_ARTIFACT= \
        "-DLauncher_BUILD_PLATFORM=$platform"
}

aero_build_and_check() {
    local build=$1 jobs
    jobs=$(aero_jobs)
    cmake --build "$build" --parallel "$jobs"
    aero_check "$build" "$jobs"
}

aero_check() {
    # Use Qt headlessly rather than depending on a runner display server.
    QT_QPA_PLATFORM=offscreen ctest --test-dir "$1" --output-on-failure --no-tests=error --parallel "$2"
}

aero_verify_staging() {
    local stage=$1
    local app=org.aerolauncher.AeroLauncher
    local jar
    [[ -x "$stage/usr/bin/aerolauncher" ]] || aero_die 'Package is missing the AeroLauncher executable'
    [[ -f "$stage/usr/share/applications/$app.desktop" ]] || aero_die 'Package is missing the desktop entry'
    [[ -f "$stage/usr/share/icons/hicolor/scalable/apps/$app.svg" ]] || aero_die 'Package is missing its desktop icon'
    for jar in NewLaunch.jar NewLaunchLegacy.jar JavaCheck.jar; do
        [[ -f "$stage/usr/share/AeroLauncher/$jar" ]] || aero_die "Package is missing $jar"
    done
    desktop-file-validate "$stage/usr/share/applications/$app.desktop"
}
