@echo off
setlocal
REM Installs Kiln.vst3 into the standard VST3 folder. Run as administrator.

net session >nul 2>nul
if errorlevel 1 (
    echo This needs administrator rights.
    echo Right-click install_vst3.bat and choose "Run as administrator".
    pause
    exit /b 1
)

set "SRC=%~dp0Kiln.vst3"
if not exist "%SRC%" set "SRC=%~dp0build\Kiln_artefacts\Release\VST3\Kiln.vst3"
if not exist "%SRC%" (
    echo Could not find Kiln.vst3 next to this script.
    pause
    exit /b 1
)

set "DEST=%CommonProgramFiles%\VST3"
if not exist "%DEST%" mkdir "%DEST%"
if exist "%DEST%\Kiln.vst3" rmdir /s /q "%DEST%\Kiln.vst3"
xcopy /E /I /Y "%SRC%" "%DEST%\Kiln.vst3" >nul
if errorlevel 1 (
    echo Copy failed. Close Sonar and try again.
    pause
    exit /b 1
)

echo Installed to %DEST%\Kiln.vst3
echo Now open Sonar and rescan plugins.
pause
