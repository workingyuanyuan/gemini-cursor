#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
root="$PWD"
out="$root/build/looks"
mkdir -p "$out"
tools/win.sh render
cd "${GEMINI_STAGE:-/mnt/c/tmp/GeminiCursor-build}/build"
for n in 0 1 2 3 4 5 6 7; do
  yaw=-8
  pitch=4
  alternate=turn
  alternate_clip=8
  alternate_phase=.43
  alternate_yaw=24
  run_yaw=-32
  wink_yaw=-15
  wink=.48
  case "$n" in
    4|7)
      if [[ $n == 7 ]]; then yaw=-28; else yaw=-39; fi
      alternate_phase=.133333
      wink=$alternate_phase
      ;;
    5|6)
      yaw=0
      pitch=0
      alternate=cheer
      alternate_clip=13
      alternate_phase=.45
      alternate_yaw=0
      run_yaw=0
      wink_yaw=0
      ;;
  esac
  ./render.exe "$n-hero.png" 0 .125 "$yaw" "$pitch" 744 646 1 0 "$n"
  ./render.exe "$n-$alternate.png" "$alternate_clip" "$alternate_phase" "$alternate_yaw" "$pitch" 456 376 1 0 "$n"
  ./render.exe "$n-small.png" 0 .125 "$yaw" "$pitch" 218 128 1 1 "$n"
  ./render.exe "$n-mini.png" 0 .125 "$yaw" "$pitch" 136 80 1 1 "$n"
  ./render.exe "$n-run.png" 2 .30 "$run_yaw" "$pitch" 218 128 1 1 "$n"
  ./render.exe "$n-wink.png" 8 "$wink" "$wink_yaw" "$pitch" 218 128 1 1 "$n"
  cp "$n-"{hero,"$alternate",small,mini,run,wink}.png "$out/"
done
