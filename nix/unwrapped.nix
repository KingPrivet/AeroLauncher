{
  lib,
  stdenv,
  cmake,
  cmark,
  gamemode,
  jdk17,
  kdePackages,
  libarchive,
  libnbtplusplus,
  ninja,
  pkg-config,
  qrencode,
  stripJavaArchivesHook,
  tomlplusplus,
  zlib,
}:

let
  cmakeConfig = builtins.readFile ../CMakeLists.txt;
  versionPart =
    part:
    let
      matches = builtins.filter builtins.isList (
        builtins.split "set\\(Launcher_VERSION_${part} ([0-9]+)\\)" cmakeConfig
      );
    in
    if builtins.length matches == 1 then
      builtins.head (builtins.head matches)
    else
      throw "Expected one Launcher_VERSION_${part} in CMakeLists.txt";
in
stdenv.mkDerivation {
  pname = "aerolauncher-unwrapped";
  version = lib.concatMapStringsSep "." versionPart [
    "MAJOR"
    "MINOR"
    "PATCH"
  ];

  src = lib.fileset.toSource {
    root = ../.;
    fileset = lib.fileset.unions [
      ../CMakeLists.txt
      ../LICENSE
      ../COPYING.md
      ../buildconfig
      (lib.fileset.difference ../cmake (lib.fileset.maybeMissing ../cmake/vcpkg))
      ../launcher
      (lib.fileset.difference ../libraries (lib.fileset.maybeMissing ../libraries/libnbtplusplus))
      ../program_info
      ../tests
    ];
  };

  postUnpack = ''
    ln -s ${libnbtplusplus} "$sourceRoot/libraries/libnbtplusplus"
  '';

  # A shortcut needs to launch the wrapped binary with the Nix runtime environment.
  postPatch = ''
    substituteInPlace launcher/minecraft/ShortcutUtils.cpp \
      --replace-fail '#include <QFileDialog>' $'#include <QFileDialog>\n#include <QProcessEnvironment>' \
      --replace-fail 'QApplication::applicationFilePath()' 'QProcessEnvironment::systemEnvironment().value("NIX_LAUNCHER_WRAPPER", "${placeholder "out"}/bin/aerolauncher")'
  '';

  nativeBuildInputs = [
    cmake
    ninja
    kdePackages.extra-cmake-modules
    pkg-config
    jdk17
    stripJavaArchivesHook
  ];

  buildInputs = [
    cmark
    gamemode
    kdePackages.qtbase
    kdePackages.qtnetworkauth
    qrencode
    libarchive
    tomlplusplus
    zlib
  ];

  cmakeFlags = [
    (lib.cmakeFeature "Launcher_BUILD_PLATFORM" "NixOS")
    # Use the JDKs from the wrapper rather than unpacking non-Nix binaries.
    (lib.cmakeBool "Launcher_ENABLE_JAVA_DOWNLOADER" false)
    (lib.cmakeFeature "Launcher_UPDATER_GITHUB_REPO" "")
    (lib.cmakeFeature "Launcher_BUILD_ARTIFACT" "")
    (lib.cmakeBool "BUILD_TESTING" true)
  ];

  doCheck = true;
  preCheck = ''
    export QT_QPA_PLATFORM=offscreen
  '';
  dontWrapQtApps = true;

  meta = {
    description = "Minecraft launcher with a Frutiger Aero theme";
    homepage = "https://github.com/KingPrivet/AeroLauncher";
    changelog = "https://github.com/KingPrivet/AeroLauncher/releases";
    license = lib.licenses.gpl3Only;
    mainProgram = "aerolauncher";
    platforms = [ "x86_64-linux" ];
  };
}
