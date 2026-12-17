#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

set -euo pipefail

if [[ ${1:-} != --inside-xvfb ]]; then
  exec timeout 90s xvfb-run -a -s '-screen 0 1600x1200x24' \
    bash "$0" --inside-xvfb "$@"
fi
shift
binary=${1:?Usage: tools/test-editor-buttons.sh /path/to/pingus [renderer]}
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

click() {
  xdotool mousemove --window "$window" "$(($1*k))" "$((${2:-19}*k))" sleep .08 click "${3:-1}"
}

# Sample the border away from each icon, using New as the idle reference.
check_buttons() {
  local name=$1 button x y samples='' color
  shift
  local -A edges=([new]=2,19 [open]=36,19 [save_as]=104,19 [actions]=196,19
                  [level]=230,19 [object]=264,19 [selector]=298,19 [map]=332,19 [help]=606,19)
  local -A active=() colors=()
  for button in "$@"; do active[$button]=1; done
  if [[ -v active[selector] && ! -v active[open] && ! -v active[save_as] ]]; then
    edges[entrance]=558,55
    edges[ground]=588,55
    edges[exit]=558,85
  fi
  for button in "${!edges[@]}"; do
    IFS=, read -r x y <<< "${edges[$button]}"
    samples+="$button %[pixel:p{$((x*k)),$((y*k))}]\n"
  done

  # Move off the buttons so neither hover nor a tooltip can pass for selection.
  xdotool mousemove --window "$window" "$((770*k))" "$((20*k))"
  sleep .3
  magick import -window "$window" "$profile/$name.png"
  while read -r button color; do
    colors[$button]=$color
  done <<< "$(magick "$profile/$name.png" -format "$samples" info:)"
  for button in "${!edges[@]}"; do
    if [[ -v active[$button] && ${colors[$button]} == "${colors[new]}" ]] ||
       [[ ! -v active[$button] && ${colors[$button]} != "${colors[new]}" ]]; then
      echo "$name at $scale%: wrong state for $button" >&2
      exit 1
    fi
  done
}

help_signature() {
  magick "$profile/$1.png" -crop "$((500*k))x$((300*k))+$((150*k))+$((150*k))" +repage -format '%#' info:
}

for k in 1 2; do
  scale=$((100*k))
  "$binary" --datadir "$PWD/data" -e -w -g "$((800*k))x$((600*k))" -s -m \
    -r "$renderer" -u "$profile" -l en --no-cfg-file --ui-scale "$scale" >"$profile/run.log" 2>&1 &
  app=$!
  window=$(xdotool search --sync --onlyvisible --name '^Pingus ' | head -1)
  xdotool windowfocus "$window"
  sleep 1.5

  check_buttons initial object selector map entrance
  click 573 85
  check_buttons second_row object selector map exit
  click 603 55
  click 603 55
  click 213
  check_buttons actions actions object selector map ground
  click 623
  check_buttons help actions object selector map help ground
  click 400 300
  check_buttons inside actions object selector map help ground
  click 247
  check_buttons level level object selector map ground
  if [[ $(help_signature help) == "$(help_signature actions)" ||
        $(help_signature help) != "$(help_signature inside)" ||
        $(help_signature help) == "$(help_signature level)" ]]; then
    echo "Help did not stay open until the outside click" >&2
    exit 1
  fi
  click 247
  click 281
  click 349
  check_buttons hidden selector ground
  click 315
  check_buttons canvas
  click 315
  check_buttons restored selector ground
  click 623
  click 623
  check_buttons closed selector ground
  click 623
  xdotool key Escape
  check_buttons escape selector ground
  click 623
  click 30 330 3
  check_buttons outside selector ground
  click 53
  check_buttons open open selector
  click 121
  check_buttons save save_as selector
  xdotool key Escape
  check_buttons cancelled selector ground
  echo "Editor buttons at $scale% passed"
  kill "$app"
  wait "$app" || true
done
