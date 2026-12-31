{
  addDriverRunpath,
  aerolauncher-unwrapped,
  alsa-lib,
  flite,
  gamemode,
  glfw3-minecraft,
  jdk17,
  jdk21,
  jdk25,
  jdk8,
  kdePackages,
  lib,
  libGL,
  libX11,
  libXcursor,
  libXext,
  libXrandr,
  libXxf86vm,
  libdecor,
  libjack2,
  libpulseaudio,
  libusb1,
  mesa-demos,
  openal,
  pciutils,
  pipewire,
  sdl3,
  stdenv,
  symlinkJoin,
  udev,
  vulkan-loader,
  wayland,
  wrapGAppsHook3,
  xrandr,
  additionalLibs ? [ ],
  additionalPrograms ? [ ],
  controllerSupport ? true,
  gamemodeSupport ? true,
  jdks ? [
    jdk25
    jdk21
    jdk17
    jdk8
  ],
  textToSpeechSupport ? true,
}:

let
  runtimeLibs = [
    (lib.getLib stdenv.cc.cc)
    glfw3-minecraft
    openal
    sdl3
    alsa-lib
    libjack2
    libpulseaudio
    pipewire
    libGL
    libX11
    libXcursor
    libXext
    libXrandr
    libXxf86vm
    wayland
    libdecor
    udev
    vulkan-loader
  ]
  ++ lib.optional textToSpeechSupport flite
  ++ lib.optional gamemodeSupport gamemode.lib
  ++ lib.optional controllerSupport libusb1
  ++ additionalLibs;

  runtimePrograms = [
    mesa-demos
    pciutils
    xrandr
  ]
  ++ additionalPrograms;
in
symlinkJoin {
  name = "aerolauncher-${aerolauncher-unwrapped.version}";
  inherit (aerolauncher-unwrapped) version meta;

  paths = [ aerolauncher-unwrapped ];

  nativeBuildInputs = [
    kdePackages.wrapQtAppsHook
    wrapGAppsHook3
  ];

  buildInputs = [
    kdePackages.qtbase
    kdePackages.qtimageformats
    kdePackages.qtsvg
    kdePackages.qtwayland
  ];

  postBuild = ''
    gappsWrapperArgsHook
    qtWrapperArgs+=("''${gappsWrapperArgs[@]}")
    wrapQtAppsHook
  '';

  qtWrapperArgs = [
    "--set NIX_LAUNCHER_WRAPPER ${placeholder "out"}/bin/aerolauncher"
    "--set LD_LIBRARY_PATH ${addDriverRunpath.driverLink}/lib:${lib.makeLibraryPath runtimeLibs}"
    "--prefix PATH : ${lib.makeBinPath runtimePrograms}"
  ]
  ++ lib.optional (jdks != [ ]) "--prefix AEROLAUNCHER_JAVA_PATHS : ${lib.makeSearchPath "bin/java" jdks}";
}
