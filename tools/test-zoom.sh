#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

# Compare the same level before and after a zoom cycle. Keep generated
# screenshots local to the test so it works across different GL drivers.
set -euo pipefail

if [[ ${1:-} != --inside-xvfb ]]; then
  exec timeout 75s xvfb-run -a -s '-screen 0 1600x1200x24' \
    bash "$0" --inside-xvfb "$@"
fi
shift
binary=${1:?Usage: tools/test-zoom.sh /path/to/pingus [renderer]}
renderer=${2:-opengl}
profile=$(mktemp -d)
export HOME="$profile" XDG_RUNTIME_DIR="$profile" SDL_VIDEO_DRIVER=x11
export LIBGL_ALWAYS_SOFTWARE=1 ALSOFT_DRIVERS=null MAGICK_THREAD_LIMIT=1
cleanup() {
  if [[ $? != 0 && -f "$profile/run.log" ]]; then cat "$profile/run.log" >&2; fi
  for pid in $(jobs -pr); do kill "$pid" 2>/dev/null || true; done
  rm -rf -- "$profile"
}
trap cleanup EXIT

# Extract exact pixel signatures for the canvas and a stationary UI region.
signature() {
  magick "$profile/$1.png" -crop "$2" +repage -format '%#' info:
}
capture() {
  sleep .6
  magick import -window "$window" "$profile/$1.png"
  if [[ $1 != original ]]; then
    if [[ $(signature original "$ui") != "$(signature "$1" "$ui")" ]]; then
      echo "$mode $scale%: zoom changed the UI at $1" >&2
      exit 1
    fi
    if [[ $(signature original "$canvas") == "$(signature "$1" "$canvas")" ]]; then
      if [[ $1 != reset ]]; then
        echo "$mode $scale%: no change at $1" >&2
        exit 1
      fi
    elif [[ $1 == reset ]]; then
      echo "$mode $scale%: zoom did not restore the canvas" >&2
      exit 1
    fi
  fi
}

for scale in 100 200; do
  k=$((scale / 100))
  for mode in play edit; do
    args=()
    if [[ $mode == edit ]]; then args+=(-e); fi
    "$binary" --datadir "$PWD/data" -w -g "$((800*k))x$((600*k))" -s -m \
      -r "$renderer" -u "$profile" -l en --no-cfg-file --ui-scale "$scale" \
      "${args[@]}" data/levels/tutorial/basher-tutorial-grumbel.pingus >"$profile/run.log" 2>&1 &
    app=$!
    window=$(xdotool search --sync --onlyvisible --name '^Pingus ' | head -1)
    xdotool windowfocus "$window"
    sleep 1
    if [[ $mode == play ]]; then
      xdotool key space
      sleep 1
      xdotool key p
      x=$((400*k))
      y=$((300*k))
      # Avoid the animated action icon, water and moving cursor.
      canvas='260x180+300+310'
      ui="$((310*k))x$((18*k))+$((245*k))+$((2*k))"
    else
      x=$((278*k))
      y=$((319*k))
      canvas="$((510*k))x$((400*k))+$((20*k))+$((100*k))"
      ui="$((530*k))x$((36*k))+0+0"
    fi
    xdotool mousemove --window "$window" 90 200
    sleep .2
    xdotool mousemove --window "$window" "$x" "$y"
    capture original
    xdotool click --repeat 3 4
    capture zoom
    if [[ $mode == play ]]; then
      xdotool key z
      capture reset
      xdotool key shift+z
      capture fit
    else
      xdotool key z
      capture native
      xdotool key shift+z
      capture reset
    fi
    echo "$mode $scale%: zoom, HUD and reset passed"
    kill "$app"
    wait "$app" || true
  done
done
