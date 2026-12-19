@echo off
rem Builds LadderDrive (VST3 + AAX + Standalone app) for 64-bit Windows.
rem The AAX is built unsigned (loads in Pro Tools Developer). If %USERPROFILE%\.jowsie\sign_aax.ps1 exists
rem (a private signing hook, not part of this repo), it is run with the AAX path.
rem Needs: Visual Studio 2022 or newer, or its free "Build Tools", with the
rem "Desktop development with C++" workload, and Git for Windows.
rem Usage: double-click this file, or run it from a Command Prompt.

setlocal
cd /d "%~dp0"
echo.
echo === LadderDrive Windows build ===
echo.

rem --- 1. Find Visual Studio (or the Build Tools) ------------------------------
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :novs
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto :novs
if not exist "%VSDIR%\Common7\Tools\VsDevCmd.bat" goto :novs
echo Using Visual Studio in: %VSDIR%
call "%VSDIR%\Common7\Tools\VsDevCmd.bat" -arch=x64 -no_logo

rem --- 2. Check the tools ----------------------------------------------------------
where cl >nul 2>nul
if errorlevel 1 goto :novs
where cmake >nul 2>nul
if errorlevel 1 goto :nocmake
where ninja >nul 2>nul
if errorlevel 1 goto :nocmake
where git >nul 2>nul
if errorlevel 1 goto :nogit

rem --- 3. Configure and build (the first run downloads JUCE: 5-15 minutes) ---------
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 goto :failed
cmake --build build-win --config Release
if errorlevel 1 goto :failed

set "ART=%CD%\build-win\LadderDrive_artefacts\Release"
set "PLUG=%ART%\VST3\LadderDrive.vst3"
if not exist "%PLUG%" goto :failed

rem --- 4. Make a zip to share, next to this script ---------------------------------
if exist "LadderDrive_VST3_Windows.zip" del "LadderDrive_VST3_Windows.zip"
powershell -NoProfile -Command "Compress-Archive -LiteralPath '%PLUG%' -DestinationPath '%CD%\LadderDrive_VST3_Windows.zip'"

rem --- 4b. AAX for Pro Tools: sign with PACE (if set up) and install --------------
set "AAX=%ART%\AAX\LadderDrive.aaxplugin"
if not exist "%AAX%" goto :noaax
if exist "%USERPROFILE%\.jowsie\sign_aax.ps1" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%USERPROFILE%\.jowsie\sign_aax.ps1" -Aax "%AAX%"
) else (
  echo.
  echo AAX built but not signed: %AAX%
  echo It loads in Pro Tools Developer, Avid's free developer build.
)
:noaax

rem --- 5. Install for this PC (needs administrator rights) -------------------------
set "DEST=%CommonProgramFiles%\VST3"
echo.
echo Installing to %DEST% ...
if not exist "%DEST%" mkdir "%DEST%" 2>nul
robocopy "%PLUG%" "%DEST%\LadderDrive.vst3" /E /R:0 /W:0 /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 goto :noadmin

echo.
echo Done.
echo   VST3 installed:   %DEST%\LadderDrive.vst3
echo   VST3 zip:  %CD%\LadderDrive_VST3_Windows.zip
echo   Standalone app:   %ART%\Standalone\LadderDrive.exe
echo Restart your DAW and rescan plugins.
goto :end

:noadmin
echo.
echo The build worked, but installing needs administrator rights.
echo Either right-click build_windows.bat and choose "Run as administrator",
echo or copy this folder by hand into %DEST%:
echo   %PLUG%
echo VST3 zip: %CD%\LadderDrive_VST3_Windows.zip
goto :end

:novs
echo Visual Studio with C++ was not found.
echo Install the free "Build Tools for Visual Studio" from
echo   https://visualstudio.microsoft.com/downloads/  (under "Tools for Visual Studio")
echo and tick the workload "Desktop development with C++". Then run this again.
goto :end

:nocmake
echo CMake or Ninja was not found in your Visual Studio install.
echo Open the Visual Studio Installer, click Modify, and under
echo "Desktop development with C++" tick "C++ CMake tools for Windows". Then run this again.
goto :end

:nogit
echo Git was not found. Install Git for Windows from https://git-scm.com/download/win
echo (the default options are fine), then open a new window and run this again.
goto :end

:failed
echo.
echo The build failed. Please send the last 30 lines shown above.

:end
echo.
pause
endlocal
