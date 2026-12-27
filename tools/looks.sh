#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
root="$PWD"
out="$root/build/looks"
mkdir -p "$out"
tools/win.sh render
cd "${GEMINI_STAGE:-/mnt/c/tmp/GeminiCursor-build}/build"
for n in 0 1 2 3 4; do
  yaw=-8
  turn=.43
  wink=.48
  if (( n == 4 )); then
    yaw=-39
    turn=.133333
    wink=$turn
  fi
  ./render.exe "$n-hero.png" 0 .125 "$yaw" 4 744 646 1 0 "$n"
  ./render.exe "$n-turn.png" 8 "$turn" 24 4 456 376 1 0 "$n"
  ./render.exe "$n-small.png" 0 .125 "$yaw" 4 174 128 1 1 "$n"
  ./render.exe "$n-mini.png" 0 .125 "$yaw" 4 104 80 1 1 "$n"
  ./render.exe "$n-run.png" 2 .30 -32 4 170 128 1 1 "$n"
  ./render.exe "$n-wink.png" 8 "$wink" -15 4 170 128 1 1 "$n"
  cp "$n-"{hero,turn,small,mini,run,wink}.png "$out/"
done
