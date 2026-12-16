#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

# Run from the repository root with the desktop test tools from test-window.sh.
set -euo pipefail

if [[ ${1:-} != --inside-xvfb ]]; then
  exec timeout 75s xvfb-run -a -s '-screen 0 1280x900x24' \
    dbus-run-session -- bash "$0" --inside-xvfb "$@"
fi
shift
binary=${1:?Usage: tools/test-resume.sh /path/to/pingus [renderer]}
renderer=${2:-opengl}
profile=$(mktemp -d)
export HOME="$profile" XDG_RUNTIME_DIR="$profile" SDL_VIDEO_DRIVER=x11
export LIBGL_ALWAYS_SOFTWARE=1 ALSOFT_DRIVERS=null GIO_USE_VFS=local
unset SESSION_MANAGER
cleanup() {
  if [[ $? != 0 && -f "$profile/run.log" ]]; then cat "$profile/run.log" >&2; fi
  for pid in $(jobs -pr); do kill "$pid" 2>/dev/null || true; done
  rm -rf -- "$profile"
}
trap cleanup EXIT

xfwm4 --compositor=off >"$profile/wm.log" 2>&1 &
sleep 1
launch() {
  "$binary" --datadir "$PWD/data" -w -g 800x600 -s -m -r "$renderer" \
    -v -u "$profile" --no-cfg-file "$@" >"$profile/run.log" 2>&1 &
  app=$!
  window=$(xdotool search --sync --onlyvisible --name '^Pingus ' | head -1)
  xdotool windowactivate --sync "$window"
  sleep 1
}

close_window() {
  wmctrl -ic "$window"
  wait "$app"
}

level=data/levels/tutorial/snow10-grumbel.pingus
# Zero used to leave the update loop spinning forever.
launch --speed 0 "$level"
xdotool key space
sleep 1
xdotool key KP_Enter
sleep .5
xdotool key p
xdotool mousemove --window "$window" 320 280
sleep .2
xdotool click --repeat 3 4
xdotool key 2
sleep .4
close_window
grep -Eq 'Saved .* at tick [1-9]' "$profile/run.log"
cp "$profile/resume.dat" "$profile/original"

# Closing the editor during a playtest must leave the real game intact.
launch -e "$level"
xdotool mousemove --window "$window" 158 18
sleep .2
xdotool click 1
sleep 1
test -s "$profile/backup/editortmpfile.pingus"
close_window
cmp "$profile/original" "$profile/resume.dat"

# No inputs. Identical bytes verify the paused tick, view and selection.
launch
close_window
grep -q 'Resumed tutorial/snow10-grumbel at tick ' "$profile/run.log"
cmp "$profile/original" "$profile/resume.dat"

# Take a step, rewind one tick, then undo armageddon on that tick.
launch
xdotool key s
sleep .5
xdotool key shift+BackSpace
sleep .5
xdotool key a
sleep .3
xdotool key ctrl+z
sleep .5
close_window
test "$(grep -c 'Rewound to tick ' "$profile/run.log")" = 2
cmp "$profile/original" "$profile/resume.dat"

# A seek beyond the start of this session stops at the loaded game.
launch
xdotool key p
sleep 1
xdotool key BackSpace
sleep .5
close_window
grep -q 'Rewound to tick ' "$profile/run.log"
cmp "$profile/original" "$profile/resume.dat"

# Developer edits cannot be replayed. Toggling back starts a new
# history at the current tick, even when the game is paused.
launch
xdotool key ctrl+m
sleep .3
xdotool key s
sleep .5
xdotool key shift+BackSpace
sleep .3
if grep -q 'Rewound to tick ' "$profile/run.log"; then
  echo 'Rewind was available during developer mode' >&2
  exit 1
fi
xdotool key ctrl+m
sleep .3
xdotool key s
sleep .5
xdotool key BackSpace
sleep .5
close_window
test "$(grep -c 'Rewound to tick ' "$profile/run.log")" = 1
if cmp -s "$profile/original" "$profile/resume.dat"; then
  echo 'Rewind crossed the developer mode boundary' >&2
  exit 1
fi

launch
xdotool key Escape
sleep .7
close_window
test ! -e "$profile/resume.dat"

printf 'truncated' >"$profile/resume.dat"
launch
close_window
grep -q 'Cannot resume game' "$profile/run.log"
test "$(cat "$profile/resume.dat")" = truncated
echo "Passed close, editor playtest, paused resume, rewind, undo, step, abort and bad save ($renderer)"
