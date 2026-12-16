# Pingus issue review, 2026-12-16

The [open tracker](https://github.com/Pingus/pingus/issues) contained
96 reports at review time. This follow-up covers the roadmap priorities
and related reports that could be checked against the SDL3 tree. No
tracker status was changed. Check the original platform and any remaining
cases in the last column before closing a report.

## What the tests established

| Reports | Evidence on the development tree | Remaining coverage |
| --- | --- | --- |
| [#175](https://github.com/Pingus/pingus/issues/175) | [Directory tests](../tests/user_directories_test.cpp) exercise XDG paths and portable profiles. Progress and recovery files survive cache removal. | The older [0.7 progress format](https://github.com/Pingus/pingus/issues/159) is a separate migration. |
| [#72](https://github.com/Pingus/pingus/issues/72), [#104](https://github.com/Pingus/pingus/issues/104), [#168](https://github.com/Pingus/pingus/issues/168) | Checked Save As confirmation, missing prefab handling and recovery after killing and reopening the editor. [File tests](../tests/write_file_test.cpp) cover failed writes. | Keep other editor exceptions reproducible with their own input files. |
| [#108](https://github.com/Pingus/pingus/issues/108), [#88](https://github.com/Pingus/pingus/issues/88), [#215](https://github.com/Pingus/pingus/issues/215) | Desktop fullscreen kept the original mode. Exclusive fullscreen switched modes and restored the desktop on toggle and exit. Alt-Tab returned to the game. | Xfwm4, Mesa and nested X11 displays. Repeat on the reporter's Linux Mint desktop. |
| [#106](https://github.com/Pingus/pingus/issues/106) | Both Windows ZIPs switched fullscreen and back under Wine, including zoom and resume. | Native Windows drivers and focus changes. |
| [#158](https://github.com/Pingus/pingus/issues/158) | The startup summary printed `opengl` normally and `sdl` for an existing SDL profile and a forced GL 2.1 fallback. | Check console output where the platform redirects it. |
| [#208](https://github.com/Pingus/pingus/issues/208) | [Zoom tests](../tools/test-zoom.sh) cover mouse anchoring, reset, fit and independent HUD scaling in play and editing. | Device wheel and touchpad behavior. |
| [#52](https://github.com/Pingus/pingus/issues/52), [#109](https://github.com/Pingus/pingus/issues/109) | [GUI tests](../tests/gui_focus_test.cpp) cover typed text, mapped actions and focus changes. | Separate configurable editor bindings are still a feature request. |
| [#82](https://github.com/Pingus/pingus/issues/82), [#143](https://github.com/Pingus/pingus/issues/143) | [Screen checks](roadmap.md#3-screens-and-input) cover translated introductions and idle CPU on the menu and during pause. | More translations, other screens and hardware power measurements. |
| [#28](https://github.com/Pingus/pingus/issues/28), [#118](https://github.com/Pingus/pingus/issues/118), [#123](https://github.com/Pingus/pingus/issues/123) | [World tests](../tests/world_test.cpp) check blockers at steps, miner masks and jumper landings in both directions. | The original blocker attachment was unavailable. The test uses a small reproduction. |
| [#114](https://github.com/Pingus/pingus/issues/114), [#164](https://github.com/Pingus/pingus/issues/164) | [Recorded solutions](../tests/demos/) reach the required rescue count on Halloween 2007 levels 1, 2 and 4. | Level 2 requires one rescue. No proof yet that all 15 can be saved. |
| [#99](https://github.com/Pingus/pingus/issues/99), [#190](https://github.com/Pingus/pingus/issues/190) | The keypad changes playback speed. [Resume tests](../tools/test-resume.sh) exercise speed zero, pause, stepping, rewind and undo. [Progress tests](../tests/savegame_test.cpp) keep independent records. | Check keypad layouts on other platforms. |
| [#207](https://github.com/Pingus/pingus/issues/207), [#198](https://github.com/Pingus/pingus/issues/198), [#163](https://github.com/Pingus/pingus/issues/163), [#136](https://github.com/Pingus/pingus/issues/136) | CMake built with the vendored libraries and a staged install passed desktop and AppStream validation. | The development shell supplied build tools. A downstream packaging build would exercise distribution versions. |
| [#201](https://github.com/Pingus/pingus/issues/201), [#216](https://github.com/Pingus/pingus/issues/216) | Android and R36S archives built at `a1551cb8b`. Checked CRCs, both Android ABIs and the R36S AArch64 executable. [Ubuntu Touch review](ubuntu-touch.md) covers the proposed package. | Device launch, audio, input, suspend and resume. |
| [#197](https://github.com/Pingus/pingus/issues/197), [#210](https://github.com/Pingus/pingus/issues/210) | The [Windows ZIP checks](roadmap.md#7-release-and-experiments) apply to the development archives. | The antivirus report concerned the 0.7.6 installer. Keep it separate from release testing. |

## Level music and resources

[#85](https://github.com/Pingus/pingus/issues/85) reproduced with the
old checker. At `49b72af6d` the checker processed all 523 level files
and reported 20 levels with missing music. Run from the repository root
with `BUILD_EXTRA=ON` and sound enabled. Expect a nonzero exit while
these files are absent.

```sh
find data/levels -name '*.pingus' -print0 |
  xargs -0 build/extra/pingus-level-resource-check
```

| Under `data/levels/` | Affected levels | Missing music |
| --- | ---: | --- |
| `alien/` | 11 | Ogg tracks listed in [the music credits](../data/music/README) |
| `incoming/irbis/` | 5 | IT modules |
| `space-adventure/` | 4 | MIDI files |

The bundled `gd-giirm.s3m` now decodes in *The Ice Tower* and *Hall of
Illusion*. The checker reads the first block of audio. Listening quality
and loop volume ([#122](https://github.com/Pingus/pingus/issues/122),
[#84](https://github.com/Pingus/pingus/issues/84)) require playback tests.

Seven other levels logged missing sprites, surfaces or target IDs in
`adventure/`, `around-the-world-yoram/`, `crowdus/`, `space-adventure/`
and `xskat/new/`. The engine can keep loading with substitute graphics
or inactive objects. Those diagnostics are separate from music errors
and load exceptions in the exit status. Check the intended assets and
object links before changing level files, as edits affect demo checksums.
