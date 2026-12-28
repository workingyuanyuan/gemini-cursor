@echo off
setlocal
if not exist "%~dp0..\build" mkdir "%~dp0..\build"
pushd "%~dp0..\build" || exit /b 1
call :compile "%~1"
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%

:compile
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
  for /f "usebackq tokens=*" %%v in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%v"
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
  echo Launch from an x64 Native Tools Command Prompt.
  exit /b 1
)
if not exist ..\dist mkdir ..\dist
set "CFLAGS=/std:c++17 /O2 /MT /EHsc /W4 /WX /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /nologo /I..\src"
if "%~1"=="test" (
  cl %CFLAGS% ..\tests\follow_test.cpp ..\src\follow.cpp /Fe:follow-test.exe || exit /b 1
  follow-test.exe || exit /b 1
  exit /b 0
)
if "%~1"=="smoke" (
  cl %CFLAGS% ..\tests\windows_smoke.cpp /Fe:windows-smoke.exe || exit /b 1
  windows-smoke.exe ..\dist\GeminiCursor.exe || exit /b 1
  exit /b 0
)
if "%~1"=="looks" (
  fxc /nologo /WX /Ges /O3 /T cs_5_0 /E bake /Fh appearance_shader.h ..\tools\appearance.hlsl || exit /b 1
  cl %CFLAGS% /I. ..\tools\appearance.cpp /Fe:appearance.exe || exit /b 1
  appearance.exe || exit /b 1
  exit /b 0
)
for %%s in (skinVertex skinVertexCat canvasVertex) do fxc /nologo /WX /Ges /O3 /T vs_5_0 /E %%s /Fo %%s.cso ..\src\shading.hlsl || exit /b 1
for %%s in (pigment pigmentCat finishHuman finishCat finishWhale) do fxc /nologo /WX /Ges /O3 /T ps_5_0 /E %%s /Fo %%s.cso ..\src\shading.hlsl || exit /b 1
rc /nologo /I ..\src /fo gemini.res ..\src\gemini.rc || exit /b 1
set "RENDER=..\src\follow.cpp ..\src\renderer.cpp ..\src\flat.cpp ..\src\whale.cpp ..\src\dragon.cpp ..\src\export.cpp gemini.res"
if "%~1"=="showcase" (
  cl %CFLAGS% ..\tools\showcase.cpp ..\src\drawing.cpp %RENDER% /Fe:showcase.exe /link /incremental:no || exit /b 1
) else if "%~1"=="studio" (
  cl %CFLAGS% /DGEMINI_TEST ..\tests\capture.cpp ..\src\drawing.cpp ..\src\studio.cpp %RENDER% user32.lib /Fe:studio-test.exe /link /incremental:no || exit /b 1
) else if "%~1"=="render" (
  cl %CFLAGS% ..\tests\render.cpp %RENDER% /Fe:render.exe /link /incremental:no || exit /b 1
) else (
  cl %CFLAGS% ..\src\main.cpp ..\src\desktop.cpp ..\src\studio.cpp ..\src\drawing.cpp %RENDER% /Fe:..\dist\GeminiCursor.exe /link /machine:x64 /subsystem:windows /incremental:no delayimp.lib /DELAYLOAD:d2d1.dll /DELAYLOAD:DWrite.dll /DELAYLOAD:dwmapi.dll /DELAYLOAD:comdlg32.dll /DELAYLOAD:winmm.dll /DELAYLOAD:d3d11.dll || exit /b 1
)
exit /b 0
