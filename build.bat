@echo off
rem Builds Halfstar Studio on Windows (requires Visual Studio 2022).
rem The first run downloads Qt and the libraries: allow a few minutes.
setlocal
cd /d "%~dp0"

where cmake >nul 2>nul
if errorlevel 1 (
    rem CMake ships with Visual Studio: look it up
    for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VSDIR=%%i
    if defined VSDIR set "PATH=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
)

cmake --preset windows-msvc || goto :error
cmake --build --preset windows-msvc || goto :error

echo.
echo  Done! The application is here:
echo    build\msvc\bin\Release\Halfstar Studio.exe
echo.
start "" "build\msvc\bin\Release"
exit /b 0

:error
echo.
echo  The build failed. Make sure Visual Studio 2022 is installed
echo  with the "Desktop development with C++" workload.
pause
exit /b 1
