# Pingus development roadmap

These milestones describe a proposed order of work. The [port and build
checklist](../TODO.md) tracks platform details. Issue links identify reports
to check against the current tree. Many predate SDL3 and the
[existing ECS](ecs.md).

## 1. Protect player and editor data

- [x] Separate configuration, durable user data, session state and disposable
  cache on XDG desktops. Preserve 0.8 profiles and portable `--userdir`
  installations. Clearing the cache must never lose a level or progress.
  [#175](https://github.com/Pingus/pingus/issues/175)
- [x] Replace files atomically, report write and close failures, and retain
  the original on failure.
- [x] Cross-build the Windows writer and test replacement and failure
  handling under Wine.
- [x] Confirm replacements in Save As, keep the old filename on failure and
  let the author retry.
  [#72](https://github.com/Pingus/pingus/issues/72),
  [#168](https://github.com/Pingus/pingus/issues/168)
- [x] Add recovery copies for unsaved edits.
- [x] Report missing prefabs and invalid level references without leaving
  the editor or losing the current document.
  [#104](https://github.com/Pingus/pingus/issues/104)

## 2. Graphics and camera

- [x] Separate SDL3 window management, input and lifecycle from rendering.
  Test fullscreen toggling, window size restoration, resizing and Alt-Tab
  under X11 with both backends. Repeat on Windows and real devices before
  retiring the fallback.
  The [window test](../tools/test-window.sh) uses Xvfb. Pass
  `--legacy-config` after the renderer to verify under Xephyr that an old
  1024×768 fullscreen setting leaves the 1280×900 desktop unchanged.
  [#106](https://github.com/Pingus/pingus/issues/106),
  [#215](https://github.com/Pingus/pingus/issues/215)
- [x] Keep GL resources and shader details behind the engine's drawing API.
  Support batched sprites, transforms, clipping and offscreen composition.
  Exercise layer blending with `test/frame_layer_test.cpp` on desktop GL,
  GLES2 and the SDL fallback.
- [ ] Verify GL 3.3 Core and GLES2 across Linux, Windows, Android, WASM and
  R36S before retiring SDL_Renderer. Keep headless rendering available.
  Linux passed on Mesa. The Windows x86 and x64 packages ran under Wine with
  tutorial zoom and fullscreen switching. Chromium ran the WebGL 1 build.
  The dual-ABI Android APK and R36S PortMaster ZIP cross-built and passed
  archive integrity checks. Native Windows and device checks remain open.
- [x] Share a 2D camera between playfield and editor. Anchor wheel zoom at the
  pointer, support reset and fit, and keep HUD scaling independent. Check
  picking, dragging, camera limits and minimap alignment at different
  zoom levels and UI scales. Run [screenshot comparisons](../tools/test-zoom.sh)
  at 100% and 200% UI scale.
  [#208](https://github.com/Pingus/pingus/issues/208)

## 3. Screens and input

- [x] Separate the frame loop, screen stack and transition effects. Advance
  transitions once per frame on the shared native and web update path.
  Crossfade when pushing and popping screens. Use a chalkboard wipe for
  replacements on GL and GLES.
- [x] Give input and simulation ticks only to the top screen. While a
  transition is active, pause both simulations and discard gameplay input.
  Keep polling window events, updating audio and drawing the pointer.
  Resume the top screen after the last transition frame.
- [x] Test keyboard focus in editor fields, including UTF-8 text, hidden
  panels and conflicts with mapped game actions. Cancel drags on suspension.
- [x] Measure idle CPU usage. Over five seconds in an 800×600 Xvfb window
  with Mesa llvmpipe, the native debug build went from 47% to 16% of one
  core on the main menu and from 41% to 6% during paused play. These are
  local measurements, not performance targets.
- [x] Test the browser build. Chromium loaded the preloaded data, played
  audio after a gesture and entered the editor. Checked the GL viewport
  at startup, on resize, below 800×600 and across fullscreen changes.
- [x] Test translated text. Checked German, Turkish and Lithuanian tutorial
  introductions at 800×600. Exercise UTF-8 wrapping and title fitting at
  200% UI scale in the font tests.

[#52](https://github.com/Pingus/pingus/issues/52),
[#82](https://github.com/Pingus/pingus/issues/82),
[#109](https://github.com/Pingus/pingus/issues/109),
[#143](https://github.com/Pingus/pingus/issues/143)

## 4. Gameplay and regression levels

- [x] Record [winning demos](../tests/demos/) and run them twice with
  `pingus-headless` in CI. Check the rescue goal for wins and require every
  Pingu for perfect runs. The first recordings cover nine tutorials and
  Halloween 2007 levels 1, 2 and 4. Level 2 requires one rescue. Its demo
  meets that target and leaves the all-15 question open.
  [#114](https://github.com/Pingus/pingus/issues/114),
  [#164](https://github.com/Pingus/pingus/issues/164)
- [x] Reproduce miner mask discrepancies on leaving a wall in both
  directions and compare the visible terrain against the collision map.
  [#118](https://github.com/Pingus/pingus/issues/118)
- [x] Reproduce blocker tunneling in a small level. A walker approaching
  from the right could pass a blocker at the top of a five-pixel step.
  [#28](https://github.com/Pingus/pingus/issues/28)
- [x] Reproduce jumper reversals on uneven ground. Check both directions
  across a range of landing positions and retain the high-wall bounce.
  [#123](https://github.com/Pingus/pingus/issues/123)
- [x] Track fastest win and most rescued independently. Replaying a level
  should never erase a better record.
  [#190](https://github.com/Pingus/pingus/issues/190)

## 5. Resume, undo and rewind

- [x] Version simulation snapshots and verify the level name and checksum.
  Save ECS and action state, random generators, terrain, goals, timers,
  particles and action inventory. See [simulation snapshots](ecs.md#simulation-snapshots).
- [x] Save mid-level, advance 500 ticks, then reload and replay the same
  inputs. Compare gameplay and terrain hashes and the entire snapshot.
  Test damaged and truncated snapshots and level mismatches.
- [x] Save on close and suspension. Restore camera, zoom and selection and
  resume paused. Exercise a synthetic SDL background event, short writes
  and [window close and editor playtests](../tools/test-resume.sh).
  Mobile OS suspension still needs a device test.
- [x] Reuse snapshots in a bounded history with timestamped inputs for
  undo, five-second rewind and single-tick stepping in either direction.
  Store up to 30 snapshots at 100-tick intervals with a 32 MiB limit on
  snapshot data. Undo preserves earlier inputs on the same tick.
- [x] Apply keypad speed controls to live play and demos. Keep level time
  and records at 50 ticks per second across speed changes.
  [#99](https://github.com/Pingus/pingus/issues/99)

## 6. Community levels over Nostr

Support independent [NIP-29 groups](https://github.com/nostr-protocol/nips/blob/master/29.md).
A relay enforces each group's rules. Identify a source by relay and group ID,
allow multiple sources and handle migrations and forks explicitly. No
Pingus-operated service should be required.

See [community levels](community-levels.md) for usage, protocol and limits.

- [x] Evaluate Xanatoo reuse. Keep the prototype in a separate optional
  tool with asynchronous public browsing and explicit relay selection.
  Track each relay and group separately and show signed migration hints.
- [x] Check signatures, payload sizes, version, dimensions, object counts
  and bundled resources before loading. Generate local terrain thumbnails.
  Keep installed levels and signed events independent of the cache.
- [x] Prototype publishing an editor file to one selected public group.
  Check signed metadata, membership, supported kinds and relay limits.
  Test NIP-42, timeline references, rejection and forks with two local
  TLS relays. Round-trip all 21 tutorials and play an installed level
  with the relay shut down.
- [x] Add a Community screen to the main menu for identities, browsing,
  installing, joining and publishing. Networking and signing stay in the
  helper process.
- [x] Consider curated lists, ratings, comments and solution demos.
  Keep them separate until the basic format has interoperability data.
- [ ] Verify interoperability with independent public relay implementations
  before treating the format as stable. [Public discovery](community-levels.md#public-discovery-checks)
  passed on two versions of Pyramid. Publishing tests used local relays.

## 7. Release and experiments

- [x] Check CMake instructions with the vendored libraries and a staged
  install. Validate desktop and AppStream metadata offline. Keep the
  original component ID for software centers.
- [x] Validate both Windows ZIPs at `dbd4188fb`. Checked CRCs and PE
  architectures, ran the extracted executables under Wine, switched
  fullscreen and compared resume files across restarts. The old 0.7.6
  installer report concerns a different artifact.
- [ ] Verify native Windows and device builds on hardware.
- [x] [Review the Ubuntu Touch contribution](ubuntu-touch.md) against the current tree.
- [x] [Recheck priority reports](issue-review.md) against current binaries.
  Leave reports open where the original platform or claim still needs testing.
- [ ] Tag a tested release after the remaining checks.
[#197](https://github.com/Pingus/pingus/issues/197),
[#198](https://github.com/Pingus/pingus/issues/198),
[#210](https://github.com/Pingus/pingus/issues/210),
[#216](https://github.com/Pingus/pingus/issues/216)

Later experiments include lighting and particles, custom community asset
packages and an OpenXR tabletop view that uses the same 2D simulation.
