@echo off
setlocal
REM Portable w64devkit (Plan A) — default: %%USERPROFILE%%\Downloads\w64devkit
set "W64DEVKIT=%USERPROFILE%\Downloads\w64devkit"
if not "%~1"=="" set "W64DEVKIT=%~1"

if not exist "%W64DEVKIT%\bin\g++.exe" (
  echo [ERROR] g++.exe not found: %W64DEVKIT%\bin
  echo Download/extract w64devkit into Downloads, or pass path:
  echo   build_mingw.bat C:\path\to\w64devkit
  exit /b 1
)

set "PATH=%W64DEVKIT%\bin;%PATH%"
cd /d "%~dp0"

echo Using: %W64DEVKIT%
g++ --version | findstr /i "g++"
cmake --version | findstr /i "version"

if not exist build_mingw mkdir build_mingw
cmake -S . -B build_mingw -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1

cmake --build build_mingw -j %NUMBER_OF_PROCESSORS%
if errorlevel 1 exit /b 1

echo.
echo OK: build_mingw\MeshSelectEdit.exe
endlocal
