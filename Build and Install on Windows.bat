@echo off
rem GAB-2 EQ - one-click build and install for Windows.
rem Needs the free "Build Tools for Visual Studio" with "Desktop development with C++".

rem Ask for admin rights (needed to install into C:\Program Files\Common Files\VST3)
net session >nul 2>&1
if errorlevel 1 (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)

cd /d "%~dp0"
echo ==================================================
echo   GAB-2 EQ - building for Windows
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
rem "GAB-2 EQ Beta" is the same plugin under its old name: remove it so the two don't clash
if exist "%DEST%\GAB-2 EQ Beta.vst3" rmdir /s /q "%DEST%\GAB-2 EQ Beta.vst3"
if exist "%DEST%\GAB-2 EQ.vst3" rmdir /s /q "%DEST%\GAB-2 EQ.vst3"
xcopy /e /i /q /y "build\GAB2EQ_artefacts\Release\VST3\GAB-2 EQ.vst3" "%DEST%\GAB-2 EQ.vst3" >nul || goto failed

echo.
echo ==================================================
echo   Done! GAB-2 EQ is installed:
echo     %DEST%\GAB-2 EQ.vst3
echo   Standalone app to try right away:
echo     %CD%\build\GAB2EQ_artefacts\Release\Standalone\GAB-2 EQ.exe
echo   Restart your DAW (or rescan plugins) to see GAB-2 EQ.
echo ==================================================
pause
exit /b 0

:failed
echo.
echo Something went wrong - scroll up to see the error.
pause
exit /b 1
