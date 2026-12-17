# TODO — Pingus ports, flake, and external/ work

See the [development roadmap](doc/roadmap.md) for gameplay, storage,
rendering and community milestones.

Living checklist for the current development push (git subtrees, Nix flake
cleanup, experimental WASM / Android / R36S). Update this file when items
land or scope changes.

## Done

### Process / repo hygiene

- [x] Restore AppStream metadata and validate it offline in the dev shell.

- [x] Add `AGENTS.md` (coding standards, git-bundle handoffs, AI attribution)
- [x] Clarify handoffs: **only** `git bundle` + `git pull`; never `git fetch` /
      `git cherry-pick` as a substitute for stacking
- [x] Flake Windows outputs under **host** system (`pingus-win64` /
      `pingus-win32`), not `packages.*-windows`
- [x] Drop `x86_64-darwin` from `eachSystem` (nixpkgs unstable dropped it)

### `external/` subtrees

- [x] Vendor helper libraries under `external/` via `git subtree add --squash`
  - tinycmmc, uitest, argpp, geomcpp, logmich, sexpcpp, priocpp, strutcpp,
    tinygettext, xdgcpp, wstsound
- [x] Avoid recursive submodule checkout when adding subtrees
- [x] Nested upstream gitlinks (`external/*/external/tinycmmc`) left as
      gitlinks only — real modules live at `external/tinycmmc`

### CMake + Nix using `external/`

- [x] Supply the stb TrueType and rectangle packing headers for native,
      Windows, Android, WebAssembly and R36S builds and ship Pingus Flipper
      with its OFL license in the game data
- [x] Use Source Sans 3 Medium for small editor and sprite viewer text
      and ship the TrueType font and OFL license with the game
- [x] `tinycmmc_find_dependency`: monorepo paths + aliases
      (`geom`→`geomcpp`, `prio`→`priocpp`, `strut`→`strutcpp`, `sexp`→`sexpcpp`)
- [x] Bootstrap `TinyCMMC.cmake` falls back to top-level `external/tinycmmc`
- [x] Hardcoded module paths in argpp/logmich/strut/wstsound fixed for monorepo
- [x] `sexp` ordered before `prio` for in-tree builds
- [x] Flake builds helpers with `callPackage` from `external/*/` (no flake
      inputs for those libs)
- [x] Flake inputs reduced to nixpkgs, flake-utils, Win32 SDL ports (+ SDL
      source tarballs for Android/wasm)

### Experimental ports (scaffolding from SuperTux Milestone 1)

- [x] Copy/adapt `mk/{wasm,android,r36s}` and `nix/{wasm,android,r36s}.nix`
      (GP2X/Wiz **not** brought over)
- [x] Wire host-system packages: `pingus-wasm`, `pingus-android`,
      `pingus-r36s`, PortMaster zips, `arkos-sysroot`, SDL helper outputs
- [x] CMake: `SDL3_DIR` / `SDL3_image_DIR`, `PINGUS_USE_GLES`, `EMSCRIPTEN_LINK_FLAGS`,
      html suffix, skip `xdgcpp` on Emscripten/Android
- [x] `PINGUS_ENABLE_SOUND` optional on Emscripten (was forced OFF; now ON via flake when wstsound path is ready)
- [x] wasm `build-app.sh` uses Pingus CMake options (not SuperTux `ENABLE_*`)

## In progress / next

### SDL3

- [x] Respect palette transparency and packed PNG pixels in terrain
      collision and removal masks
- [x] Add live UI scaling to the SDL and OpenGL renderers with native
      TrueType rasterization and pixel-precise level input
- [x] Port the C++ code from SDL2 / SDL2_image to SDL3 / SDL3_image
- [x] CMake: `find_package(SDL3)` / `find_package(SDL3_image)` (CONFIG)
- [x] tinygettext: `TINYGETTEXT_WITH_SDL3` (SDL_iconv)
- [x] Native Nix build (`pkgs.sdl3`, `pkgs.sdl3-image`)
- [x] Windows: SDL3 + SDL3_image cross-built from nixpkgs sources
      (`nix/windows.nix`), replacing the SDL2-win32 flake inputs
- [x] WASM: SDL3 + SDL3_image static builds instead of `build-sdl2*.sh`
- [x] Android: SDL3 (ndk-build, Java glue from SDL3), real SDL3_image
      (static, stb backend) instead of the `img_stb_min.c` shim
- [ ] Android: test the SDL3 APK on a device
- [x] R36S: build SDL3 (KMSDRM + GLES) + SDL3_image against `arkos-sysroot`
      and ship `libSDL3.so.0` / `libSDL3_image.so.0` in the port
- [ ] R36S: test the SDL3 build on the device (KMSDRM + GLES, joystick)
- [x] Drop the now unused `sdl2-*-src`, `libxmp-src` and `SDL2*-win32` flake inputs

### Dependencies

- [x] Replace `{fmt}` with `std::format` / `std::vformat` (C++20) in Pingus,
      logmich, and priocpp
- [x] Replace libsigc++ with the small `pingus::Signal` (`src/util/signal.hpp`)
- [x] Provide **glm** for Emscripten (`EXTRA_PREFIX_PATH`)
      and confirm `find_package` / pkg-config under FIND_ROOT BOTH


### WASM (`.#pingus-wasm`)

- [x] Strip SuperTux-only `EXPORTED_FUNCTIONS` (`_st_emscripten_*`) from the
      link line; keep `_main` + main-loop pause/resume only
- [x] ~~Legacy GL emulation~~ superseded by real GLES2 shaders (`FULL_ES2` only)
- [x] Soften `mk/wasm/shell.html` when optional `_st_emscripten_*` symbols
      are absent (guards already present; exports no longer require them)
- [x] Get a full `emcmake` + link of `pingus` past compile/link errors
- [x] Runtime: main loop / filesystem (`data/` preload at `/data`), canvas
      resize, input
- [x] **wstsound on Emscripten OpenAL** (see section below) — not SDL2_mixer


## WASM audio — wstsound on Emscripten OpenAL

Goal: real SFX + module music in the browser without OpenAL Soft. Use
**Emscripten’s OpenAL 1.1 → Web Audio** (`-lopenal`) and a slim codec set.

### Asset formats in-tree (what we actually need)

| Path | Formats | Decoder |
|------|---------|---------|
| `data/sounds/*.wav` | PCM WAV | in-tree `WavSoundFile` (no extra dep) |
| `data/music/*.it`, one `.s3m` | Impulse Tracker / Scream Tracker | **libmodplug** |

**Not required for Pingus data:** mpg123, libvorbis, opus. Keep those optional
for desktop wstsound; **do not** pull them into the wasm closure unless a
future asset needs them.

### Approach

1. **Codecs as separate flake outputs** (quick `nix build .#libmodplug-wasm`
   without rebuilding the game):
   - `libmodplug-wasm` — static libmodplug for `wasm32-emscripten`
   - Later: optional `libogg-wasm` / `libvorbis-wasm` only if needed
2. Sources: **fetch from the web** first (`fetchurl`). Vendor under
   `external/` only if packaging becomes painful or upstream disappears.
3. **wstsound wasm build**:
   - Link Emscripten OpenAL (`-lopenal`), not OpenAL Soft
   - CMake options to disable unused codecs (`WSTSOUND_WITH_MPG123=OFF`, etc.)
   - Stub or `#ifdef __EMSCRIPTEN__` **EFX** (`alGenEffects` / effect slots) —
     not available in Emscripten’s AL
   - Avoid requiring pthreads
4. **Pingus**: stop forcing `PINGUS_ENABLE_SOUND=OFF` on Emscripten once
   wstsound-wasm links; keep autoplay / first-gesture behaviour in mind
   → done: CMake respects `-DPINGUS_ENABLE_SOUND`; flake sets `enableSound=true`

### Checklist

- [x] `libmodplug-wasm` flake package (static, emconfigure/emmake or cmake)
- [x] wstsound CMake: `WSTSOUND_WITH_{MODPLUG,VORBIS,OPUS,MPG123,EFX}` options;
      default wasm profile = modplug + wav only; Soft loopback excluded
- [x] wstsound builds under emscripten against `-lopenal` (EFX stubbed)
- [x] `wstsound-wasm` flake output for isolated testing
- [x] Wire `.#pingus-wasm` with `enableSound=true` + preload music/sounds
- [x] Chromium starts Web Audio after a click. Observed non-silent music and
      menu effect buffers with the sound backend enabled.
- [x] Detect `.s3m` magic in `SoundFile::from_stream` (SCRM) so
      `gd-giirm.s3m` routes to ModPlug

### Non-goals (for this track)

- Porting **OpenAL Soft** itself to wasm
- Shipping mpg123/vorbis/opus on wasm “just in case”
- SDL2_mixer as the primary path (keep as a possible alternative only)

### Android (`.#pingus-android`)

Runtime status (device / Fire tablet): menu, levels, levelsets, Options,
translations, and editor groundpieces work after asset-index + empty-datadir
fixes. The SDL3 APK now builds with sound for armeabi-v7a and arm64-v8a.
Audio and graphics still need a device check with this APK.

- [x] Stage `external/*/include` into the NDK tree
- [x] GLES context attributes in OpenGLFramebuffer when `PINGUS_USE_GLES`
- [x] Writable userdir via `SDL_GetAndroidInternalStoragePath`
- [x] Asset I/O: `System::read_file` / `exist` via `SDL_IOFromFile`
- [x] Load prio documents via `System::read_file` (`load_document`)
- [x] Legacy `/images/...` sprite paths stripped for AssetManager
- [x] GLES viewport synced to drawable size (1024×528 vs requested 1024×768)
- [x] Pingus launcher icons (`mipmap-*/ic_launcher.png`)
- [x] Translations: Android `FileSystem` for tinygettext + non-throwing `po/` scan
- [x] `android-asset-index.txt` so `opendir` lists levelsets / prefabs / images
- [x] Empty-datadir `opendir_recursive` path fix (editor groundpieces)
- [x] Validate APK install on a device (Fire tablet / austin)
- [ ] Build/link remaining `external/` static libs for each ABI where needed
- [~] **wstsound + OpenAL Soft + libmodplug** for real audio (wiring in; see below)
- [ ] Pause/resume audio on Activity lifecycle

#### Android audio (wstsound) — in progress

Parity with wasm: **wstsound → OpenAL**, codecs **modplug + wav**.

- [x] Asset-aware open: `SoundManager` `OpenFunc` → `System::read_file` in
      `sound_real.cpp` (`#ifdef ANDROID`)
- [x] `mk/android/scripts/build-audio-libs.sh` — NDK CMake for OpenAL Soft
      (static) + libmodplug per ABI
- [x] `nix/android.nix` `audioAndroidLibs` + `AUDIO_ANDROID_LIBS` into APK build
- [x] Stage wstsound (wav+modplug only) + prebuilt `.a` in `build-apk.sh`
- [x] `Android.mk`: when `ENABLE_ANDROID_SOUND=1`, link openal+modplug,
      compile `sound_real.cpp` + wstsound, `-lOpenSLES`; else keep dummy
- [x] Build `nix build .#pingus-android` with audio libraries for both ABIs
- [ ] Device test: menu music (`.it`) + SFX; pause on Activity lifecycle

Non-goals for this track: SDL2_mixer as primary path; full codec set;
OpenAL EFX on mobile.

### R36S / ArkOS (`.#pingus-r36s`)

- [x] Configure against `arkos-sysroot` with SDL3, GLESv2 and EGL
- [x] Build `external/` and package the AArch64 executable and shared
      libraries with `nix build .#pingus-r36s-portmaster-zip`
- [ ] Binary runs under PortMaster with `SDL_GAMECONTROLLERCONFIG`
- [ ] Real screenshot/cover assets for PortMaster metadata

### Shared engine work (unblocks WASM + Android + ES devices)

- [x] Request ES 2.0 context via SDL when `PINGUS_USE_GLES` / Emscripten
- [x] Compile-time `PINGUS_DEFAULT_DATADIR` from CMake `DATA_PREFIX` (wasm preload at `/data`)
- [x] **Shader-based OpenGL path** shared by **OpenGL 3.3 Core** (desktop default)
      and **OpenGL ES 2.0** (`PINGUS_USE_GLES` / Emscripten): `opengl_program.*`,
      VBO draws, no fixed-function / no legacy GL emulation
- [x] Desktop GL 3.3 Core and GLES 2.0 under Xvfb (Mesa, `tools/test-window.sh`)
- [x] Keep the X11 desktop mode with old fullscreen settings under Xephyr
      (`tools/test-window.sh build/pingus opengl --legacy-config`, also tested with SDL)
- [x] WASM GLES2 startup, input, editor and fullscreen in Chromium WebGL 1
- [ ] Runtime verification on Android GLES2
- [ ] Runtime verification of data path (`DATA_PREFIX` / preload) on each port

### Flake / packaging polish

- [ ] Run `nix flake lock` after input changes; prune unused lock nodes
- [ ] CI: `nix build .#pingus` + optional port smoke jobs
- [ ] Consider vendoring Win32 SDL under `external/` later (optional)

## ECS refactor (`ecs-refactor` branch)

Goal: data-driven Entity Component System for world objects and pingus,
with game logic separated from presentation. All work stays on the
`ecs-refactor` branch until it is in good shape; `master` is left alone.
Demo replay compatibility is not a constraint (the demos were never fully
reliable).

Regression check: `extra/pingus-headless` runs demos and levels without a
display; diff its output before/after a change:

```sh
find data -name '*.pingus-demo' -o -path 'data/levels/*.pingus' | sort \
  | xargs -d '\n' build/extra/pingus-headless > results.txt
```

Architecture and how-tos: `doc/ecs.md`. Renderings can be compared as
well (`pingus-headless -s DIR -T TICKS`).

1. Separate game logic from sprites
   - [x] `AnimationClock`: animation timing from `.sprite` metadata
   - [x] Actions use clocks instead of `Sprite` frame state
   - [x] World objects use clocks instead of `Sprite` frame state
   - [x] Seeded `Random` in `World` (`game_random`, `fx_random`) replaces
         global `rand()` in world code
   - [x] Pingu actions hold no sprites, they describe their look
         (`get_look()`) as animations of the player's animation set
6. Data-driven visuals
   - [x] Animation sets (`data/animsets/`), `AnimatedSprite` component;
         traps, teleporters and pingus use them
   - [x] Game timing is explicit in the actions and traps, the art is
         mapped onto it proportionally; visual-only animations take their
         timing from the animation sets
   - [x] Declarative effects (sound, particles, overlay at a step) in
         the animation sets; bomber, exiter, splashed, guillotine and
         smasher use them
   - [x] Ice blocks, switch doors and conveyor belts use animation sets
   - [x] Pingu sprites defined inline in the player animation sets, the
         action button icons in gui/action-buttons; 147 .sprite files
         removed
   - [ ] Liquid width in the collision map depends on the width of the
         level's surface sprite (game data from art)
2. Headless smoke test
   - [x] `extra/pingus-headless` (demos + levels with armageddon,
         offscreen screenshots)
   - [x] Hook into ctest (`test_pingus_headless`, tutorial levels)
   - [x] Replay winning and perfect demos twice in CI. Reject timeouts,
         action mismatches, missed targets and differing state hashes.
   - [ ] CI job
3. Shared object schema
   - [x] `ObjectSchema` / `ObjectData` describe all level object types
   - [x] Editor reads, writes and derives its `HAS_*` flags from it
   - [x] Editor property panel generated from the schema, `HAS_*` flags
         removed
   - [ ] `WorldObjRenderer` (`pingus-level2png`) still has its own
         per-type code
   - [ ] (Maybe) move the type definitions into a data file
4. World objects as entities + systems
   - [x] `ecs::Registry`, components, systems for all 22 object types
   - [x] `TriggerZone`, `Owner`, `ObjectId`, `SmallmapSymbol` shared
         components
   - [x] `WorldObj` level object classes and `WorldObjFactory` removed
   - [x] Global `WorldObj::world` replaced by explicit references
   - [x] Ground map and particles are plain services, `WorldObj` removed
   - [x] Editor accesses properties by name, typed `LevelObj` accessors
         removed
   - [x] Fixed system order (spawners, pingus, objects) instead of the
         old z-based update order
5. Pingus as entities
   - [x] `Transform`, `PinguState`, `PinguBehavior`, `ActivePingu`
         components, `Pingu` as interface component, `PinguHolder` no
         longer a `WorldObj`, systems in `pingus/ecs/pingus.cpp`
   - [ ] (Maybe) actions as data + systems instead of classes

Found along the way:

- [x] 44 levels failed to load because of syntax errors (multi-string
      descriptions, malformed numbers/bools, unescaped quotes); fixed
- [x] Editor dropped old `(color ...)` values and snow `intensity` on
      save; fixed by the schema
- [ ] 87 demos reference levels that no longer exist
- [ ] The (unused) smashed action shows `pingus/playerN/bomber`, which is
      the whole bomber sprite sheet as one image
- [x] Fake exit smashed forever after the first trigger (looping
      sprite); fixed
- [x] Build: an `LD_LIBRARY_PATH` pointing at system libraries built
      against a newer glibc breaks linking in `nix develop`; the
      develop shellHook clears system `/usr/lib`/`/lib` entries

### Asset viewer

- [x] `SpriteViewerScreen` for `.sprite` and `.animset` files via
      `pingus path/to/file.{sprite,animset}` (dispatch in `application.cpp`)
- [x] `pingus --sprite-view` opens the viewer without a file; optional FILE
- [x] Catalog browse: `[`/`]` or PageUp/PageDown cycle all datadir sprites/animsets
- [x] Animset: up/down select animation, left/right direction, space pause,
      `.`/`n` step when paused, R reload, Esc quit
- [x] HUD: name, frame, timing, loop; crosshair at draw anchor; effect-step
      markers; effects fire (sound, overlay, simple particles)
- [x] Removed obsolete `extra/sprite-view` (resource-name OpenGL smoke loop)
- [x] HUD panels for contrast; `O` toggles offset crosshair

## Deterministic game logic

Goal: the same level + input gives bit-identical results on every build
and platform (x86-64, win32-x86, aarch64, WASM), so demos replay
everywhere. Floats stay where they don't feed back into game logic
(rendering, sound, `fx_random` particles).

1. Measure
   - [x] State hash in `src/pingus/state_hash.*`; `pingus-headless`
         prints it per file, `--trace DIR` per tick (`--trace-pingus`
         adds every pingu), `--repeat N` checks runs in one process
   - [x] All demos and levels give the same hash on repeated runs
   - [ ] Compare traces across builds: -O0/-O2, FMA (x86-64-v3),
         win32 under wine, aarch64, WASM
   - [ ] Re-record reference demos; most current demos no longer replay
         (19 of 72 loadable ones save any pingus)
2. Compiler flags for game logic
   - [ ] `-ffp-contract=off`, SSE2 math on win32-x86, no fast-math
   - [x] Locale independent float parsing/writing that round-trips
         exactly: sexpcpp detects float `std::from_chars`/`to_chars` at
         configure time (falls back to classic-locale iostreams, e.g.
         R36S), priocpp writes up to 9 digits instead of 6
   - [ ] No libm transcendentals in game logic (`std::sin` in `angel.cpp`)
3. Fixed point for gameplay state
   - [ ] Pingu position/velocity, gravity, deadly/terminal velocity,
         collider, boarder/slider/angel/superman
   - [ ] Demo events store integer positions instead of raw float bits

## Out of scope (for now)

- GP2X / Wiz / Open2x (explicitly excluded)
- Archive write, remote VFS, or other non-port features
- Pixel-perfect SuperTux Milestone 1 feature parity (different game)

## Quick commands

```sh
# Packages
nix build .#pingus
nix build .#pingus-win64
nix build .#wasm-sdl3 .#wasm-sdl3-image  # SDL stack only
nix build .#pingus-wasm            # full wasm app (WIP)
nix build .#arkos-sysroot
nix build .#pingus-r36s            # WIP
nix build .#pingus-android         # WIP

# Out-of-tree Debug develop loop (nix develop)
nix develop
pingus-configure && pingus-build && pingus-run
# or: nix develop -c pingus-run
#      nix develop -c pingus-run-gdb
```

## Reference

- SuperTux Milestone 1 ports (source of packaging patterns):
  https://github.com/SuperTux-Origins/supertux-milestone1
- Pingus repo: https://github.com/Pingus/pingus
