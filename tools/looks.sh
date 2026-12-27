#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
root="$PWD"
out="$root/build/looks"
mkdir -p "$out"
tools/win.sh render
cd "${GEMINI_STAGE:-/mnt/c/tmp/GeminiCursor-build}/build"
for n in 0 1 2 3; do
  ./render.exe "$n-hero.png" 0 .125 -8 4 744 646 1 0 "$n"
  ./render.exe "$n-turn.png" 8 .43 24 4 456 376 1 0 "$n"
  ./render.exe "$n-small.png" 0 .125 -8 4 174 128 1 1 "$n"
  ./render.exe "$n-mini.png" 0 .125 -8 4 104 80 1 1 "$n"
  ./render.exe "$n-run.png" 2 .30 -32 4 170 128 1 1 "$n"
  ./render.exe "$n-wink.png" 8 .48 -15 4 170 128 1 1 "$n"
  cp "$n-"{hero,turn,small,mini,run,wink}.png "$out/"
done
