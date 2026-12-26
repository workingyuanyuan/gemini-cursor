#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
tools/win.sh render
cd "${GEMINI_STAGE:-/mnt/c/tmp/GeminiCursor-build}/build"
./render.exe front.png 0 .13 -9 4 880 768
./render.exe sheet.png -1 .12 -8 4 320 247
./render.exe desktop.png -1 .2 -12 4 192 128 1 1
