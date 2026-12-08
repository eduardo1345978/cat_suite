@echo off
setlocal EnableDelayedExpansion
rem UPRAC CUBASE: odlozi z VST3 priecinka vsetko, co tam robi bordel:
rem   - Pro verzie Catov ("... Pro.vst3")
rem   - vyradene Caty (Hum, Meow, Halo, Hero, Muse, Pinball, Poly-Board)
rem Nic nemaze: presunie ich do Dokumenty\Cat Suite - odlozene pluginy (da sa to vratit spat).
rem Najprv zavri Cubase.

set "USERVST=%LOCALAPPDATA%\Programs\Common\VST3"
set "SYSVST=%CommonProgramFiles%\VST3"
set "AWAY=%USERPROFILE%\Documents\Cat Suite - odlozene pluginy"
set COUNT=0

echo.
echo  Tieto pluginy odlozim (presuniem, nezmazem):
echo.
for %%D in ("%USERVST%" "%SYSVST%") do if exist "%%~D" (
    for /d %%P in ("%%~D\*Cat Pro.vst3" "%%~D\Molten Pro.vst3" "%%~D\Swarm Pro.vst3" "%%~D\Negative Pro.vst3" "%%~D\Vortex Pro.vst3" "%%~D\Crypt Pro.vst3" "%%~D\Crypt-FX Pro.vst3" "%%~D\Poly-Board Pro.vst3" "%%~D\Hum-Cat.vst3" "%%~D\Meow-Cat.vst3" "%%~D\Halo-Cat.vst3" "%%~D\Hero-Cat.vst3" "%%~D\Muse-Cat.vst3" "%%~D\Pinball-Cat.vst3" "%%~D\Poly-Board.vst3") do (
        echo    %%~nxP
        set /a COUNT+=1
    )
)
if %COUNT%==0 (echo    nic - uz je upratane. & echo. & pause & exit /b 0)
echo.
echo  Spolu %COUNT%. Normalne Caty ostanu. Zavri Cubase.
echo.
choice /c AN /m "Odlozit ich (A = ano, N = nie)"
if errorlevel 2 (echo  Nic som nepresunul. & pause & exit /b 0)
if not exist "%AWAY%" mkdir "%AWAY%"
set FAILED=0
for %%D in ("%USERVST%" "%SYSVST%") do if exist "%%~D" (
    for /d %%P in ("%%~D\*Cat Pro.vst3" "%%~D\Molten Pro.vst3" "%%~D\Swarm Pro.vst3" "%%~D\Negative Pro.vst3" "%%~D\Vortex Pro.vst3" "%%~D\Crypt Pro.vst3" "%%~D\Crypt-FX Pro.vst3" "%%~D\Poly-Board Pro.vst3" "%%~D\Hum-Cat.vst3" "%%~D\Meow-Cat.vst3" "%%~D\Halo-Cat.vst3" "%%~D\Hero-Cat.vst3" "%%~D\Muse-Cat.vst3" "%%~D\Pinball-Cat.vst3" "%%~D\Poly-Board.vst3") do (
        if exist "%AWAY%\%%~nxP" rd /s /q "%AWAY%\%%~nxP"
        move "%%~P" "%AWAY%\" >nul 2>&1 && (echo    odlozene: %%~nxP) || (echo    NEDA SA: %%~nxP  ^(bezi Cubase? je to v Program Files - spusti ako spravca^) & set FAILED=1)
    )
)
echo.
if %FAILED%==0 (echo  Hotovo. Otvor Cubase - pri starte si pluginy znova nacita.) else (echo  Nieco sa nepodarilo - pozri riadky NEDA SA.)
echo  Odlozene su v: %AWAY%
echo.
pause
