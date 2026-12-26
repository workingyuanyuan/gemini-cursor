#!/usr/bin/env bash
# Compile on the local Windows host. Keep MSVC's intermediate files off the WSL share.
set -euo pipefail
cd "$(dirname "$0")/.."
stage=${GEMINI_STAGE:-/mnt/c/tmp/GeminiCursor-build}
target=${1:-app}
case "$target" in
  test|smoke) ;;
  render|studio|app|showcase|looks)
    for source in tools/{bake,character,choreography,lighting,sculpt,glb}.py; do
      if [[ ! -s build/gemini.bin || "$source" -nt build/gemini.bin ]]; then
        python=${PYTHON:-.venv/bin/python}
        if ! command -v "$python" >/dev/null; then
          echo 'Set up .venv from tools/requirements.txt or point PYTHON at the model environment.' >&2
          exit 2
        fi
        OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=2 "$python" tools/bake.py
        break
      fi
    done ;;
  *) echo 'Expected app, test, smoke, render, studio, showcase or looks.' >&2; exit 2 ;;
esac
mkdir -p "$stage"/{src,tests,tools,build,art,dist} dist build
cp src/* "$stage/src/"
cp tests/*.cpp tests/*.h "$stage/tests/"
cp tools/compile.cmd tools/*.cpp tools/*.hlsl "$stage/tools/"
if [[ "$target" == smoke ]]; then cp dist/GeminiCursor.exe "$stage/dist/"; fi
if [[ "$target" != test && "$target" != smoke ]]; then
  cp build/gemini.bin "$stage/build/"
  cp art/*.ico art/*.wav "$stage/art/"
fi
(cd "$stage" && /mnt/c/Windows/System32/cmd.exe /d /c tools\\compile.cmd "$target")
if [[ "$target" == app ]]; then cp "$stage/dist/GeminiCursor.exe" dist/; fi
if [[ "$target" == looks ]]; then
  cp "$stage/build/looks.rgba" build/
  "${PYTHON:-.venv/bin/python}" tools/look_models.py
fi
