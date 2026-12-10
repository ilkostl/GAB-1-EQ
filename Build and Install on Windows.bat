@echo off
rem GAB-1 COMP - one-click build and install for Windows.
rem Needs the free "Build Tools for Visual Studio" with "Desktop development with C++".

rem Ask for admin rights (needed to install into C:\Program Files\Common Files\VST3)
net session >nul 2>&1
if errorlevel 1 (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

cd /d "%~dp0"
echo ==================================================
echo   GAB-1 COMP - building for Windows
echo ==================================================
echo.

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSPATH="
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
)

if not defined VSPATH (
    echo Microsoft's free C++ build tools are needed first.
    echo Opening the download page: install "Build Tools for Visual Studio",
    echo tick "Desktop development with C++", then run this file again.
    start https://visualstudio.microsoft.com/visual-cpp-build-tools/
    pause
    exit /b 1
)

call "%VSPATH%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul

echo Building... the first time this downloads JUCE and takes 5-10 minutes.
echo.
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release || goto failed
cmake --build build --config Release --parallel || goto failed

set "DEST=%CommonProgramFiles%\VST3"
if not exist "%DEST%" mkdir "%DEST%"
if exist "%DEST%\GAB-1 COMP.vst3" rmdir /s /q "%DEST%\GAB-1 COMP.vst3"
xcopy /e /i /q /y "build\GAB1COMP_artefacts\Release\VST3\GAB-1 COMP.vst3" "%DEST%\GAB-1 COMP.vst3" >nul || goto failed

echo.
echo ==================================================
echo   Done! GAB-1 COMP is installed:
echo     %DEST%\GAB-1 COMP.vst3
echo   Standalone app to try right away:
echo     %CD%\build\GAB1COMP_artefacts\Release\Standalone\GAB-1 COMP.exe
echo   Restart your DAW (or rescan plugins) to see GAB-1 COMP.
echo ==================================================
pause
exit /b 0

:failed
echo.
echo Something went wrong - scroll up to see the error.
pause
exit /b 1
