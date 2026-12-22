Pingus
======

Introduction
------------

Pingus is a free Lemmings™ clone for GNU/Linux, Win32 and other
operating systems supported by SDL3. It is licensed under the GPLv3+.

Information about the game, new versions and additional documentation
can be found at the Pingus webpage:

* https://pingus.github.io/


Building
--------

Pingus uses [Nix package manager](https://nixos.org/download/), to
automatically download, compile and run it in Linux:

    nix run github:Pingus/pingus

Windows cross builds are produced from a Linux host (packages live under
the *host* system, not under `packages.*-windows`):

    nix build github:Pingus/pingus#pingus-win64   # mingwW64 → x86_64 PE
    nix build github:Pingus/pingus#pingus-win32   # mingw32  → i686 PE

Zipped redistributables:

    nix build github:Pingus/pingus#pingus-win64-zip
    nix build github:Pingus/pingus#pingus-win32-zip

For a distribution build using the bundled libraries, use CMake 3.21 or
newer and a C++23 compiler.
Install pkg-config, Ninja, SDL3 and SDL3_image (3.2 or newer, with CMake
package configs), OpenGL, glm, jsoncpp and the stb headers
`stb_truetype.h` and `stb_rect_pack.h`. Sound requires OpenAL Soft,
libogg, libvorbis, libopus, opusfile, mpg123 and libmodplug. CMake
builds the small helper libraries under `external/` when available.

    cmake -S . -B build -G Ninja -DCMAKE_INSTALL_PREFIX="$HOME/.local"
    cmake --build build
    cmake --install build

Choose the final prefix at configure time so the executable can find
its data. For a staged package use `DESTDIR` at install time. CMake
installs the desktop file, icons, AppStream metadata, game data and
manual along with the executable.

For tests, install GoogleTest and desktop-file-utils. CMake also registers
an offline metadata check when `appstreamcli` is available.

    cmake -S . -B build -DBUILD_TESTS=ON -DBUILD_EXTRA=ON
    cmake --build build
    ctest --test-dir build --output-on-failure

To check levels from the source directory without a display or audio
device, run

    build/extra/pingus-level-resource-check data/levels/tutorial/*.pingus

The checker loads each world and decodes the first block of its music.
With `PINGUS_ENABLE_SOUND=OFF` it only checks for the music file. It
continues after errors and exits unsuccessfully if a level fails to load
or its music check fails.

User files
----------

On Linux desktops Pingus uses a `pingus-0.8/` directory under each XDG
base directory.

| Variable | Default base | Contents |
| --- | --- | --- |
| `XDG_CONFIG_HOME` | `~/.config` | Settings in `config` |
| `XDG_DATA_HOME` | `~/.local/share` | Progress, levels, demos, screenshots, images and themes |
| `XDG_STATE_HOME` | `~/.local/state` | Current game in `resume.dat`, editor playtests and recovery copies in `backup/` |
| `XDG_CACHE_HOME` | `~/.cache` | Disposable cache |

On upgrade, Pingus copies each missing data or state subdirectory from
the old 0.8 configuration directory. It leaves the originals in place,
skips existing destination directories and ignores the old cache.
Use `--userdir DIR` to keep everything under one directory instead,
including `DIR/cache/`. This bypasses XDG lookup and import.

Level editor
------------

Toolbar buttons stay pressed while their windows are open. Click a
pressed button to close its window. The object selector starts on
**Entrance** and keeps the selected category highlighted. Click outside
**Help** or press **Escape** to dismiss it.

**Save As** asks before replacing a level or prefab.
Press **Escape** to cancel the replacement and return to the file dialog.
If opening or saving fails, dismiss the error to retry. **Save** keeps
using the last successfully opened or saved file.
Missing or recursive prefabs prevent the new document from opening.
Fix the reference and retry to keep the level intact.

The editor checks for unsaved changes every 15 seconds and when leaving
a document. Choose **Open → Recovery** to find timestamped copies under
`backup/recovery/` in the state directory. Each copy is a complete level,
including when you were editing a prefab. It opens without a save target.
Use **Save** and choose a new filename (ending in `.prefab` for a prefab).
Saving the original session removes its temporary copy. Copies left by
previous sessions stay available until you remove them.


Browsing levelsets
------------------

In **Levelsets**, use the mouse wheel or the arrows to scroll one row
at a time. Drag the scrollbar thumb to move through a longer list, or
click above or below it to move a page. The same controls work inside
a levelset. **Back** returns to your place in the levelset list.


Window and fullscreen
---------------------

New profiles use OpenGL 3.3 Core by default, or OpenGL ES 2.0 on GLES
builds. Pingus falls back to SDL if OpenGL fails to start. Existing
renderer preferences still apply. For troubleshooting, use `-r opengl`
or `-r sdl` to override the renderer for one run.

Press **F11** or **Alt+Enter** to toggle fullscreen, or use `-f` to start
fullscreen. Pingus keeps the current desktop resolution. Use
`-g WIDTHxHEIGHT` to set the window size (default 1024×768).


Community levels
----------------

Community in the main menu browses public [Nostr groups](doc/community-levels.md),
previews and installs levels for offline play, manages signing identities
and publishes levels saved in the editor. Public reads use a disposable
identity if the relay requests authentication. CMake builds need
`-DWITH_COMMUNITY=ON` and Python 3 with coincurve, websockets and Pillow.
The same functions are available as `nix run .#pingus-community -- --help`.
No relay or account is required to run Pingus.


Personal records
----------------

The result screen shows your highest rescue count and, once you have won,
your fastest winning time for the level. These can come from different
attempts. Replaying a level keeps both records and any progress you unlocked.


Resuming a level
----------------

Close the game window during a level to save it. Start Pingus normally
to return to the same tick, camera position, zoom and selected action.
The level opens paused. Press **P** to continue or **S** to advance one
tick. Finishing the resumed level or pressing **Esc** clears its save.

Each profile has one resume slot. Closing another level replaces it.
Opening a file directly or starting the editor bypasses automatic resume.
Editor playtests leave the slot alone. Keep the original level available
and unchanged. If it is missing, changed or the save is unreadable, Pingus
opens the menu and leaves the file in place. The browser build has no
persistent resume slot.


Undo and rewind
---------------

During play or an editor playtest, use **Ctrl+Z** (or **Command+Z**) to
return to just before the last accepted action or armageddon. Press
**Backspace** to rewind five seconds, or **Shift+Backspace** to step
back one tick. Each command pauses play, keeps your view and discards
later inputs. Use **S** to step forward or **P** to continue.

Use keypad **+** and **−** to change playback speed in games and demos.
Keypad **Enter** resets it. The `--speed` option sets milliseconds per tick
from 1 to 1000, with 20 as the default. Zero selects the fastest setting.
The game clock and personal records always use 50 ticks per second.

History starts when you enter or resume a level and lasts up to about a
minute at normal speed. Large terrain changes can shorten it. History
is disabled in developer mode because its terrain edits and Pingu spawns
are outside the recorded controls. Switching back with Ctrl+M starts a
fresh history. Automatic demo recording ends on the first rewind, close
or switch to developer mode. A resumed or rewound session can still save
progress and personal records.


Level zoom
----------

Roll the mouse wheel over the level to zoom in or out around the pointer.
A two-finger pinch on a touchscreen or trackpad zooms the same way, and
moving those fingers pans the level. Press **Z** for the original size
or **Shift+Z** to fit the whole level.
The editor opens levels fitted to its canvas. Click the canvas to give it
keyboard focus after editing a text field. The minimap shows the visible
area at every zoom level.


Interface language
------------------

Choose **Options → Language** to switch languages immediately. Press
**F5** to open Options during play, in a story or in the editor. Closing
Options saves the language and returns you to the same screen. Text
without a translation stays in its original language.


Interface size
--------------

Choose **Options → UI Scale** to enlarge the menus, editor and in-game
controls. Try **200%** on a 4K display. Changes take effect immediately
and are saved when you close Options. The game keeps your level zoom
when you change the interface size.

You can also start Pingus with `pingus --ui-scale 200`. The default is
100%, with steps of 25% up to 300%. Pingus temporarily limits the scale
to fit the original 800×600 layout. Smaller windows use 100%.
Enlarging the window restores your preferred scale.


Fonts
-----

The game uses [Pingus Flipper Regular 1.0](data/fonts/OFL.txt). The
level editor and sprite viewer use [Source Sans 3 Medium](data/fonts/SourceSans3-LICENSE.md)
for small text. Both TrueType fonts ship in `data/fonts/` under the
SIL Open Font License 1.1. Bitmap glyphs supplement their character
coverage. No system font installation is needed.
See the [font resource format](data/images/fonts/README) for details.


Mailing Lists
-------------

* pingus-devel - https://lists.nongnu.org/mailman/listinfo/pingus-devel
  A list for discussing development issues, like level
  creation or code changes, but might as well be used for user issues
  like how to solve levels and such


Chat
----

* IRC: irc://irc.libera.chat:6667/#pingus

* Matrix: https://matrix.to/#/#pingus:matrix.org


Bug Reports
-----------

Bug reports, new levels and feature requests can be submitted to the
issue tracker at:

* https://github.com/pingus/pingus/issues

Ports (experimental)
--------------------

Scaffolding adapted from SuperTux Milestone 1. These packages live under the
*host* system (e.g. `packages.x86_64-linux.…`):

    nix build .#pingus-r36s              # R36S / ArkOS aarch64 (sysroot)
    nix build .#pingus-r36s-portmaster   # PortMaster tree for /roms/ports
    nix build .#pingus-android           # APK (SDL layer + NDK)
    nix build .#pingus-wasm              # emscripten + preloaded data/

The WASM package runs on WebGL 1 with the GLES2 shaders and preloads
the game data. Click inside the game to start music and sound effects.
The canvas follows the page and fullscreen layout. Below 800×600 the
browser scales the game down so the menus and editor remain usable.

See `mk/r36s/CROSSCOMPILE.md`, `mk/android/README.md`, `mk/wasm/README.md`.
