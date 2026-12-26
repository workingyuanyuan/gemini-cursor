@echo off
setlocal
pushd "%~dp0" || exit /b 1
call :build
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%

:build
if not exist ".venv\Scripts\python.exe" (
  py -3 -m venv .venv || exit /b 1
)
set "PYTHON=.venv\Scripts\python.exe"
"%PYTHON%" -m pip install -r tools\requirements.txt || exit /b 1
set OPENBLAS_NUM_THREADS=1
set OMP_NUM_THREADS=2
"%PYTHON%" tools\bake.py || exit /b 1
call tools\compile.cmd app || exit /b 1
echo Built dist\GeminiCursor.exe
exit /b 0
