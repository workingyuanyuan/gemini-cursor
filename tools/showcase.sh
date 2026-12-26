#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
tools/win.sh showcase
cd "${GEMINI_STAGE:-/mnt/c/tmp/GeminiCursor-build}/build"
./showcase.exe 1 Gemini-looks.png
cp Gemini-looks.png "$root/dist/"
./showcase.exe | ffmpeg -loglevel warning -y -f rawvideo -pixel_format bgra \
   -video_size 1440x810 -framerate 60 -i - -an -c:v libx264 -preset fast -threads 3 \
   -crf 15 -pix_fmt yuv420p -movflags +faststart "$root/dist/Gemini-cursor.mp4"
ffprobe -v error -select_streams v:0 -show_entries stream=width,height,duration,nb_frames "$root/dist/Gemini-cursor.mp4"
