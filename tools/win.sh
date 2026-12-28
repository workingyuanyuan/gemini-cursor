#!/usr/bin/env bash
# Compile on the local Windows host. Keep MSVC's intermediate files off the WSL share.
set -euo pipefail
cd "$(dirname "$0")/.."
stage=${GEMINI_STAGE:-/mnt/c/tmp/GeminiCursor-build}
target=${1:-app}

bake_if_stale() {
  local name=$1 model=$2 source python
  shift 2
  for source in tools/{bake,lighting,sculpt,glb}.py "$@"; do
    if [[ ! -s "build/$name.bin" || ! -s "models/$model.glb" ||
          "$source" -nt "build/$name.bin" || "$source" -nt "models/$model.glb" ]]; then
      python=${PYTHON:-.venv/bin/python}
      if ! command -v "$python" >/dev/null; then
        echo 'Set up .venv from tools/requirements.txt or point PYTHON at the model environment.' >&2
        exit 2
      fi
      OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=2 "$python" tools/bake.py "$name"
      return
    fi
  done
}

case "$target" in
  test|smoke) ;;
  render|studio|app|showcase|looks)
    bake_if_stale gemini Gemini tools/{character,choreography}.py
    bake_if_stale cat GeminiCat tools/{cat,choreography}.py
    bake_if_stale dragon WhiteDragon tools/{dragon,cat,choreography}.py ;;
  *) echo 'Expected app, test, smoke, render, studio, showcase or looks.' >&2; exit 2 ;;
esac
mkdir -p "$stage"/{src,tests,tools,build,art,dist} dist build
cp src/* "$stage/src/"
cp tests/*.cpp tests/*.h "$stage/tests/"
cp tools/compile.cmd tools/*.cpp tools/*.hlsl "$stage/tools/"
if [[ "$target" == smoke ]]; then cp dist/GeminiCursor.exe "$stage/dist/"; fi
if [[ "$target" != test && "$target" != smoke ]]; then
  cp build/{gemini,cat,dragon}.bin "$stage/build/"
  cp art/*.ico art/*.wav art/DeepSeek*.png "$stage/art/"
fi
(cd "$stage" && /mnt/c/Windows/System32/cmd.exe /d /c tools\\compile.cmd "$target")
if [[ "$target" == app ]]; then cp "$stage/dist/GeminiCursor.exe" dist/; fi
if [[ "$target" == looks ]]; then
  cp "$stage/build/looks.rgba" build/
  "${PYTHON:-.venv/bin/python}" tools/look_models.py
fi
