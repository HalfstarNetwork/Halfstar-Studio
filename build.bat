@echo off
rem Compile Halfstar Studio sous Windows (Visual Studio 2022 requis).
rem Le premier lancement télécharge Qt et les bibliothèques : compter quelques minutes.
setlocal
cd /d "%~dp0"

where cmake >nul 2>nul
if errorlevel 1 (
    rem CMake est fourni avec Visual Studio : on cherche celui-ci
    for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VSDIR=%%i
    if defined VSDIR set "PATH=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
)

cmake --preset windows-msvc || goto :erreur
cmake --build --preset windows-msvc || goto :erreur

echo.
echo  Termine ! L'application est ici :
echo    build\msvc\bin\Release\Halfstar Studio.exe
echo.
start "" "build\msvc\bin\Release"
exit /b 0

:erreur
echo.
echo  La compilation a echoue. Verifie que Visual Studio 2022 est installe
echo  avec la charge de travail "Developpement Desktop en C++".
pause
exit /b 1
