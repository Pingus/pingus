# Ubuntu Touch port review

Reviewed the [proposed Click package](https://github.com/ex-nihilo-ref/pingus/commit/bed86f88e1068af8781fef92a58efcfc9729d08c)
from [issue 216](https://github.com/Pingus/pingus/issues/216) against
the current SDL3, GLES2 and XDG code. The contributor reports a device
launch. This review covers the source changes only.

## Recommended integration

Keep Click packaging optional. Reuse `PINGUS_USE_GLES`, `DATA_PREFIX` and
the existing SDL3 and SDL3_image CMake package discovery. Isolate the
manifest, launcher and staging rules in a port directory like the other
ports. The proposed Wayland preference can live in the launcher as
`SDL_VIDEO_DRIVER=wayland,x11`. Keep the native desktop default unchanged.

Before merging, address these points.

1. **Profile paths.** The patch changes only `find_userdir()`. Today
   `UserDirectories::create()` separately chooses the data, state and
   cache roots. Verify each path under confinement, including saves,
   editor recovery, resume and atomic replacement. If the platform only
   provides one writable application directory, the launcher can use
   `--userdir`. Include a migration test for an existing port profile.
2. **Package identity.** The manifest, data prefix and config path all
   hardcode the contributor's package ID. Derive them from one packaging
   setting. Agree on the OpenStore maintainer and upgrade path with the
   contributor before distributing an upstream package.
3. **Reproducibility.** The patch fetches two SDL repositories while
   configuring CMake and forces static library settings. Supply pinned
   sources in the packaging build and pass their package directories to
   the existing targets. Check the target sysroot for the stb headers
   and jsoncpp development files. The proposed dependency list omits
   both. Inspect all shared library dependencies in the staged Click,
   including audio codecs and image decoders.
4. **Manifest and policy.** The proposed AppArmor profile contains
   `@APPARMOR_POLICY@` but the CMake install rule copies it verbatim.
   Verify the final artifact after Clickable substitution. Check the
   framework, policy version, architecture and launcher paths together.
5. **Current device tests.** On a clean install and upgrade, try the
   tutorial on a touch screen, release a drag across suspension, rotate
   and resize, check music and effects, background and reopen the level,
   and save a level in the editor. Verify that exiting returns to Lomiri.
