@echo off
setlocal EnableDelayedExpansion
title Free plug-ins - safe installer
rem ======================================================================================
rem  FREE PLUG-INS, THE SAFE WAY
rem  1) through WINGET (Windows' own package manager): it downloads the installer from the
rem     developer's official address and checks its fingerprint (SHA-256 hash) before running it.
rem     If even one byte were different (a broken or tampered file), winget refuses to install.
rem  2) plug-ins that are not in winget (or need a free account): only their OFFICIAL page opens,
rem     you download them yourself there. This script never downloads anything from anywhere else.
rem  NO ADMINISTRATOR: winget is asked to install "for this user only" (--scope user). A plug-in whose
rem  installer can only install for everyone is NOT forced - it is skipped and you are told.
rem  Your own VST3 folder (no admin needed, Cubase scans it):  %LOCALAPPDATA%\Programs\Common\VST3
rem ======================================================================================

echo.
echo   FREE PLUG-INS - safe installer, no administrator
echo   -------------------------------------------------
set "MYVST3=%LOCALAPPDATA%\Programs\Common\VST3"
if not exist "%MYVST3%" mkdir "%MYVST3%"
where winget >nul 2>&1 || (
    echo   winget is missing. Install "App Installer" from the Microsoft Store, then run this again.
    start "" "ms-windows-store://pdp/?productid=9NBLGGH4NNS1"
    pause & exit /b 1
)

echo.
echo   PART 1 - installed through winget (checked by its fingerprint)
echo.
call :ask "SurgeSynth.SurgeXT" "Surge XT        - huge free synth (wavetable, FM, 3 osc, 100s of presets)" "https://surge-synthesizer.github.io/"
call :ask "DISTRHO.Cardinal"   "Cardinal        - a whole modular synth (VCV Rack) as a plug-in" "https://github.com/DISTRHO/Cardinal/releases"
call :ask "OwlPlug.OwlPlug"    "OwlPlug         - a plug-in manager: browse and install 100s of free open-source plug-ins" "https://owlplug.com/"

echo.
echo   PART 2 - official pages (download there yourself; some need a free account)
echo   No admin: on the page pick the ZIP / "portable" / "manual install" download if there is one,
echo   unzip it and put the .vst3 folder into YOUR VST3 folder (it opens at the end).
echo   An .exe / .msi installer usually asks for admin - then that one needs it.
echo.
call :page "Vital              - wavetable synth (free 'Basic' version)"        "https://vital.audio/"
call :page "Valhalla Supermassive - gigantic reverb / delay"                    "https://valhalladsp.com/shop/reverb/valhalla-supermassive/"
call :page "TAL-NoiseMaker     - classic analog-style synth"                    "https://tal-software.com/products/tal-noisemaker"
call :page "Dexed              - Yamaha DX7 FM synth"                           "https://asb2m10.github.io/dexed/"
call :page "Odin 2             - fat 3-osc synth"                               "https://thewavewarden.com/odin2"
call :page "Kilohearts Essentials - 30+ effects (chorus, delay, distortion...)" "https://kilohearts.com/products/kilohearts_essentials"
call :page "Spitfire LABS      - free sampled instruments (pianos, strings...)" "https://labs.spitfireaudio.com/"

echo.
echo   Your VST3 folder (opening it now): %MYVST3%
start "" explorer "%MYVST3%"
echo   Done. In Cubase: Studio ^> VST Plug-in Manager ^> rescan, and the new ones are there.
echo   (If Cubase does not find them: add the folder above in the VST Plug-in Manager's paths.)
echo.
pause
exit /b 0

rem ---- ask before each install (Y / N), then let winget do it from the official source
:ask
set "A="
choice /c YN /n /m "   Install %~2 ?  [Y/N] "
if errorlevel 2 (echo      skipped & goto :eof)
winget install --exact --id %~1 --source winget --scope user
rem winget's error codes are NEGATIVE numbers - "if errorlevel 1" does not see them, so compare with 0
if "%errorlevel%"=="0" (echo      OK & goto :eof)
echo      not installed: winget only has an "install for everyone" version (= admin), or it is already there.
echo      Opening its official page instead: pick the ZIP / portable / "plugins only" download there,
echo      unzip it and put the .vst3 folder into your VST3 folder (it opens at the end).
start "" "%~3"
goto :eof

rem ---- open an official page (nothing is downloaded by this script)
:page
choice /c YN /n /m "   Open the page of %~1 ?  [Y/N] "
if errorlevel 2 (echo      skipped & goto :eof)
start "" "%~2"
goto :eof
