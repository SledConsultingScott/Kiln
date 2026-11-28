@echo off
setlocal
REM Builds Kiln.vst3 on your own PC.
REM Needs: Visual Studio 2022 Community (with "Desktop development with C++") and Git.

cd /d "%~dp0"

where git >nul 2>nul
if errorlevel 1 (
    echo Git was not found. Install Git for Windows from https://git-scm.com and run this again.
    pause
    exit /b 1
)

set "CMAKE=cmake"
where cmake >nul 2>nul
if errorlevel 1 (
    set "CMAKE=%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
)
if not exist "%CMAKE%" if /i not "%CMAKE%"=="cmake" (
    echo CMake was not found. Install Visual Studio 2022 with the C++ workload and run this again.
    pause
    exit /b 1
)

echo Configuring (the first run downloads JUCE, this can take a few minutes)...
"%CMAKE%" -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 goto :fail

echo Building (about 10 to 15 minutes the first time)...
"%CMAKE%" --build build --config Release --target Kiln_VST3 --parallel
if errorlevel 1 goto :fail

if exist dist rmdir /s /q dist
mkdir dist
xcopy /E /I /Y "build\Kiln_artefacts\Release\VST3\Kiln.vst3" "dist\Kiln.vst3" >nul
copy /Y install_vst3.bat dist\ >nul

echo.
echo Done. Your plugin is in the "dist" folder.
echo Right-click dist\install_vst3.bat and choose "Run as administrator" to install it.
pause
exit /b 0

:fail
echo.
echo The build failed. Copy the error text above and send it to Claude.
pause
exit /b 1
