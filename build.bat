@echo off
setlocal
cd /d %~dp0

where cmake >nul 2>nul
if errorlevel 1 (
  echo cmake not in PATH. Install CMake or open "x64 Native Tools" then rerun.
  exit /b 1
)

cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 exit /b 1
cmake --build build --config Release
if errorlevel 1 exit /b 1
echo.
echo Run: build\Release\MeshSelectEdit.exe
echo Or:  build\Release\MeshSelectEdit.exe path\to\model.obj
endlocal
