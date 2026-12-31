# Aero 1.0.1 release gate

1. Read AGENTS.md. Keep the candidate on the release branch; do not write to the
   main or publish branch while implementation or review is underway.
2. Record the base and candidate revisions, and two independent reviews after
   all changes. Both reviewers must explicitly check for regressions and cover
   affected failure/cancellation, upgrade and data-retention paths. Resolve
   findings and repeat independent reviews on the changed candidate.
3. Push the reviewed candidate to `release/aero-1.0.1`. The Build workflow
   compiles and executes tests on Windows x64, Debian 13, Ubuntu 26.04/26.10,
   Arch x86_64 and the pinned Nix x86_64 flake. Packages are smoke-tested.
   Inspect every job and its artifact before promoting the *same* SHA.
4. Only after all required checks are green and release is approved, fast-forward
   main to that exact SHA. Create `publish/aero-1.0.1` at the same SHA (the
   push/branch creation is the publication trigger). Do not modify the publish
   branch, manually create the tag, or publish from another SHA.
5. The release workflow checks main, verifies successful push CI for the exact
   commit and public repository, downloads six binary artifacts, archives the
   exact tracked source revision and pinned submodules, and creates checksums.
   Only the final publish job has write permission. It refuses to overwrite an
   existing release or tag and verifies the eight draft assets before making the
   release public. If publication fails, stop and inspect before attempting any
   retry; do not delete or move an existing tag automatically.

Windows checks include actual installer install, same-version reinstall, uninstall, fixtures
for shared protocol ownership, the runtime DLLs and Java jars, and launch from
the installed files on a disposable runner. The app must create its early
`live.check` and later `main.ready` after the main window is logically visible,
the Frutiger Aero stylesheet is set and the GUI event loop is running. This does
not certify pixel layout or test launching Minecraft. No account is needed.
A separate mandatory disposable Windows runner additionally tests the actual
published v1.0.0 installer (asset 895782471, 19,470,215 bytes; GitHub-published
SHA256 dbb2f0a53f45e328a66bc7c1f7221a8b3755e91658e1590018bfff2cb9513b0e).
It verifies the pinned public release/asset metadata and bytes, and never
executes an unverified replacement. Both installers run as a new standard
local user with no inherited CI credentials or SDK paths. This checks the
old release's actual 12.0.0.0 PE version, installation/registry migration,
preservation of a foreign protocol handler, removal of old Aero commands, new
1.0.1 files, and unchanged synthetic world/config data across upgrade and
uninstall. This separate migration test is not a game launch or a visual
GUI test. No account or real world is used.

The Windows artifacts are unsigned; there is no Aero signing identity configured.

The built-in updater is disabled until a compatible Aero update channel is
configured and tested. Native packages should be updated via their system
package manager. The 1.0.1 release does not attempt to reconstruct third-party
protocol commands overwritten by old installers; these can be restored by
re-registering their original applications in Windows.

NixOS: use the tagged flake in your system configuration, not a foreign
binary cache or a portable tarball containing Nix store paths. The actual
Nix build and layout check are mandatory in the Build workflow.
