{ pkgs, package }:

pkgs.runCommand "aerolauncher-package-layout" { } ''
  test -x ${package}/bin/aerolauncher
  test ! -e ${package}/bin/prismlauncher
  grep -Fx 'Exec=aerolauncher %U' ${package}/share/applications/org.aerolauncher.AeroLauncher.desktop
  grep -Fx 'Icon=org.aerolauncher.AeroLauncher' ${package}/share/applications/org.aerolauncher.AeroLauncher.desktop
  grep -Fx 'Name=Aero Launcher' ${package}/share/applications/org.aerolauncher.AeroLauncher.desktop
  test -s ${package}/share/metainfo/org.aerolauncher.AeroLauncher.metainfo.xml
  test -s ${package}/share/icons/hicolor/scalable/apps/org.aerolauncher.AeroLauncher.svg
  test -s ${package}/share/icons/hicolor/256x256/apps/org.aerolauncher.AeroLauncher.png
  test -s ${package}/share/AeroLauncher/JavaCheck.jar
  test -s ${package}/share/AeroLauncher/NewLaunch.jar
  test -s ${package}/share/AeroLauncher/NewLaunchLegacy.jar
  touch "$out"
''
