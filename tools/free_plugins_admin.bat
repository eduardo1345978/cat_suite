@echo off
setlocal EnableDelayedExpansion
title Free plug-ins - safe installer (administrator)
rem ======================================================================================
rem  FREE PLUG-INS, ADMINISTRATOR VERSION: installs for everyone, into
rem  C:\Program Files\Common Files\VST3 (the standard VST3 folder).
rem  Safe the same way as free_plugins.bat:
rem   - WINGET downloads each installer from the developer's official address and checks
rem     its fingerprint (SHA-256 hash) before running it;
rem   - plug-ins that are not in winget: only their OFFICIAL page opens (this script never
rem     downloads anything from anywhere else).
rem  It asks Windows for administrator rights once, at the start (you click Yes yourself).
rem ======================================================================================

rem ---- administrator? if not: start again as administrator (Windows shows its own Yes / No window)
net session >nul 2>&1
if not "%errorlevel%"=="0" (
    echo   Asking Windows for administrator rights...
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
    exit /b 0
)

echo.
echo   FREE PLUG-INS - safe installer (administrator)
echo   ----------------------------------------------
where winget >nul 2>&1 || (
    echo   winget is missing. Install "App Installer" from the Microsoft Store, then run this again.
    start "" "ms-windows-store://pdp/?productid=9NBLGGH4NNS1"
    pause & exit /b 1
)

echo.
echo   A = install ALL of part 1 and open ALL pages of part 2
echo   S = ask me about each one
choice /c AS /n /m "   A / S: "
set "ALL=0"
if errorlevel 2 (set "ALL=0") else (set "ALL=1")

echo.
echo   PART 1 - installed through winget (checked by its fingerprint)
echo.
call :inst "SurgeSynth.SurgeXT" "Surge XT  - huge free synth (wavetable, FM, 3 osc, 100s of presets)"
call :inst "DISTRHO.Cardinal"   "Cardinal  - a whole modular synth (VCV Rack) as a plug-in"
call :inst "OwlPlug.OwlPlug"    "OwlPlug   - plug-in manager: 100s more free open-source plug-ins"

echo.
echo   PART 2 - official pages (download there yourself; some need a free account)
echo.
call :page "Vital              - wavetable synth (free 'Basic' version)"        "https://vital.audio/"
call :page "Valhalla Supermassive - gigantic reverb / delay"                    "https://valhalladsp.com/shop/reverb/valhalla-supermassive/"
call :page "TAL-NoiseMaker     - classic analog-style synth"                    "https://tal-software.com/products/tal-noisemaker"
call :page "Dexed              - Yamaha DX7 FM synth"                           "https://asb2m10.github.io/dexed/"
call :page "Odin 2             - fat 3-osc synth"                               "https://thewavewarden.com/odin2"
call :page "Kilohearts Essentials - 30+ effects (chorus, delay, distortion...)" "https://kilohearts.com/products/kilohearts_essentials"
call :page "Spitfire LABS      - free sampled instruments (pianos, strings...)" "https://labs.spitfireaudio.com/"

echo.
echo   Done. In Cubase: Studio ^> VST Plug-in Manager ^> rescan, and the new ones are there.
echo.
pause
exit /b 0

rem ---- install one through winget, for everyone (machine scope)
:inst
if "%ALL%"=="0" (
    choice /c YN /n /m "   Install %~2 ?  [Y/N] "
    if errorlevel 2 (echo      skipped & goto :eof)
) else (echo   %~2)
winget install --exact --id %~1 --source winget --scope machine
rem winget's error codes are NEGATIVE numbers - compare with 0
if "%errorlevel%"=="0" (echo      OK) else (echo      not installed - see winget's message above ^(maybe it is already installed^))
goto :eof

rem ---- open an official page (nothing is downloaded by this script)
:page
if "%ALL%"=="0" (
    choice /c YN /n /m "   Open the page of %~1 ?  [Y/N] "
    if errorlevel 2 (echo      skipped & goto :eof)
) else (echo   %~1)
start "" "%~2"
goto :eof
