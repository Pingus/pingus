#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

# Run from the project root. Always isolate window-manager and input events.
set -euo pipefail

if [[ ${1:-} != --inside-xvfb ]]; then
  exec timeout 60s xvfb-run -a -s '-screen 0 1280x900x24' \
    dbus-run-session -- bash "$0" --inside-xvfb "$@"
fi
shift
binary=${1:?Usage: tools/test-window.sh /path/to/pingus [renderer] [--legacy-config]}
renderer=${2:-opengl}
mode=${3:-desktop}

if [[ ! -x "$binary" || ! -f "$binary" ]]; then
  echo "Expected a Pingus executable at $binary" >&2
  exit 1
fi

profile=$(mktemp -d)
export HOME="$profile" XDG_RUNTIME_DIR="$profile" SDL_VIDEO_DRIVER=x11
export LIBGL_ALWAYS_SOFTWARE=1 ALSOFT_DRIVERS=null
export XDG_CONFIG_HOME="$profile/config-home" XDG_CACHE_HOME="$profile/cache-home"
export XDG_DATA_HOME="$profile/data-home" XDG_STATE_HOME="$profile/state-home"
export GIO_USE_VFS=local
unset SESSION_MANAGER
cleanup() {
  if [[ -f "$profile/run.log" ]]; then cat "$profile/run.log" >&2; fi
  for pid in $(jobs -pr); do kill "$pid" 2>/dev/null || true; done
  rm -rf -- "$profile"
}
trap cleanup EXIT

resolution=1280x900
options=(-w --no-cfg-file)
if [[ $mode == --legacy-config ]]; then
  # Xephyr offers multiple modes, so an old resolution setting would
  # visibly change the desktop if Pingus still applied it.
  Xephyr -screen 1280x900 -noreset -nolisten tcp -displayfd 3 3>"$profile/display" &
  for ((i=0; i<50; ++i)); do
    [[ -s "$profile/display" ]] && break
    sleep .1
  done
  read -r display_number <"$profile/display"
  export DISPLAY=":$display_number"
  echo '(pingus-config (fullscreen #t) (fullscreen-resolution 1024 768))' >"$profile/config"
  options=()
elif [[ $mode != desktop ]]; then
  echo "Unknown window test mode $mode" >&2
  exit 1
fi

xfwm4 --compositor=off >"$profile/wm.log" 2>&1 &
sleep 1
xterm -title companion &
sleep .5
xrandr --current | grep '\*' >"$profile/modes"
"$binary" --datadir "$PWD/data" -g 800x600 -s -m -r "$renderer" -u "$profile" \
  "${options[@]}" >"$profile/run.log" 2>&1 &
app=$!
window=$(xdotool search --sync --all --onlyvisible --name '^Pingus ' | head -1)
xdotool windowactivate --sync "$window"

expect_size() {
  for ((i=0; i<60; ++i)); do
    if xdotool getwindowgeometry "$window" | grep -q "Geometry: $1"; then return; fi
    sleep .1
  done
  echo "Expected $1" >&2
  xdotool getwindowgeometry "$window" >&2
  exit 1
}

if [[ $mode == --legacy-config ]]; then
  expect_size "$resolution"
  xrandr --current | grep '\*' | cmp "$profile/modes" -
  xdotool key F11
fi
expect_size 800x600
xdotool windowsize "$window" 920 660
expect_size 920x660
xdotool key F11
expect_size "$resolution"
xrandr --current | grep '\*' | cmp "$profile/modes" -
xdotool key alt+Tab
sleep .7
test "$(xdotool getactivewindow)" != "$window"
xdotool windowactivate --sync "$window"
expect_size "$resolution"
xdotool key alt+Return
expect_size 920x660
xrandr --current | grep '\*' | cmp "$profile/modes" -
xdotool key F11
expect_size "$resolution"
xrandr --current | grep '\*' | cmp "$profile/modes" -
wmctrl -ic "$window"
wait "$app"
grep -Eq "^renderer: +$renderer$" "$profile/run.log"
case "$renderer" in
  opengl) grep -q 'OpenGLFramebuffer: ready' "$profile/run.log" ;;
  sdl) grep -q 'SDLFramebuffer: renderer=' "$profile/run.log" ;;
esac
xrandr --current | grep '\*' | cmp "$profile/modes" -
echo "Passed resize, desktop fullscreen and focus switch ($renderer $mode)"
