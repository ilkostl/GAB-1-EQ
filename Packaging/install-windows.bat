@echo off
rem Installs @NAME@ on this computer: the plugin for DAWs. The app needs no installing.

net session >nul 2>&1
if errorlevel 1 (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b
)
cd /d "%~dp0"
set "DEST=%CommonProgramFiles%\VST3"
if not exist "%DEST%" mkdir "%DEST%"
if exist "%DEST%\@NAME@.vst3" rmdir /s /q "%DEST%\@NAME@.vst3"
xcopy /e /i /q /y "@NAME@.vst3" "%DEST%\@NAME@.vst3" >nul || goto failed
echo @NAME@ is installed. Restart your DAW, or let it look for new plugins.
echo The app "@NAME@.exe" can be started from this folder.
pause
exit /b 0
:failed
echo The plugin could not be copied. Is the DAW still open? Close it and try again.
pause
exit /b 1
