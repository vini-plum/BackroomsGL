@echo off
REM Build script for the Backrooms OpenGL assignment (MSVC, no CMake needed).
REM Adjust VCVARS / SDK paths if your Visual Studio or Windows SDK is elsewhere.
setlocal
set PATH=C:\Windows\System32;C:\Windows;C:\Windows\System32\Wbem;%PATH%
set VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat
set SDKINC=C:\Program Files (x86)\Windows Kits\10\Include\10.0.22621.0
set SDKLIBC=C:\Program Files (x86)\Windows Kits\10\Lib\10.0.22621.0
if not exist "%VCVARS%" (
  echo [error] vcvars64.bat not found, edit build.bat to match your Visual Studio install
  exit /b 1
)
call "%VCVARS%" >nul
set INCLUDE=%INCLUDE%;%SDKINC%\ucrt;%SDKINC%\um;%SDKINC%\shared
set LIB=%LIB%;%SDKLIBC%\ucrt\x64;%SDKLIBC%\um\x64
pushd "%~dp0"
if not exist build mkdir build
cl /nologo /std:c++17 /O2 /EHsc /MD /W3 /utf-8 ^
   /I include /I third_party\include /I third_party\glad\include ^
   src\main.cpp src\Maze.cpp src\SceneBuilder.cpp src\Hud.cpp third_party\glad\src\glad.c ^
   /Fo:build\ /Fe:build\Backrooms.exe ^
   /link /LIBPATH:third_party\lib glfw3.lib opengl32.lib user32.lib gdi32.lib shell32.lib
popd
endlocal
