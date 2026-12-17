@echo off
rem Installs everything that was built:
rem  - the VST3 plug-ins into the per-user VST3 folder that Cubase scans:
rem    %LOCALAPPDATA%\Programs\Common\VST3  (no administrator rights needed)
rem  - the apps (Cat Hub, Cat Ocean) into the "Cat Hub" folder next to this script,
rem    with a copy of the Cats in "Cat Hub\Hub Cats" for Cat Hub to load
setlocal
cd /d "%~dp0"
set "DEST=%LOCALAPPDATA%\Programs\Common\VST3"
set "APPS=%~dp0Cat Hub"
if not exist "%DEST%" mkdir "%DEST%"
if not exist "%APPS%\Hub Cats" mkdir "%APPS%\Hub Cats"
set "LOG=%~dp0install_log.txt"
echo Installing to %DEST% > "%LOG%"
rem every Cat that was built (the list is not written by hand any more, so a new Cat is never forgotten);
rem the Pro versions only when build_and_install.bat built them (PRO=yes)
for /d %%D in (build\*) do for /d %%A in ("%%D\*_artefacts") do for /d %%P in ("%%A\Release\VST3\*.vst3") do call :one "%%P" "%%~nxA"
echo. >> "%LOG%"
rem Factory presets as .vstpreset files, so Cubase lists them in its own preset browser (Documents\VST3 Presets\Cat Suite)
if exist "packaging\Cat-Suite-VST3-Presets.zip" (
  powershell -NoProfile -Command "Expand-Archive -Force -Path 'packaging\Cat-Suite-VST3-Presets.zip' -DestinationPath ([Environment]::GetFolderPath('MyDocuments') + '\VST3 Presets')" >> "%LOG%" 2>&1 && echo Presets for Cubase: Documents\VST3 Presets\Cat Suite >> "%LOG%" || echo PRESETS FAILED >> "%LOG%"
)
echo. >> "%LOG%"
echo Apps to %APPS% >> "%LOG%"
call :app CatHub Cat-Hub.exe
call :app CatOcean Cat-Ocean.exe
call :app Negative Standalone\Negative.exe
call :app CatLoop Cat-Loop.exe
copy /Y "packaging\Cat-Ocean-YouTube-Description.txt" "%APPS%\" >> "%LOG%" 2>&1
echo INSTALL FINISHED >> "%LOG%"
rem the Pro versions: only when build_and_install.bat was told to build them (PRO=yes); old Pro builds lying in build\ are ignored
exit /b 0

:one
rem %1 = the built .vst3 folder, %2 = its artefacts folder name (XxxPro_artefacts = a Pro version)
set "SRC=%~1"
set "NAME=%~nx1"
set "ART=%~2"
if /i not "%PRO%"=="yes" if /i "%ART:Pro_artefacts=%" neq "%ART%" exit /b 0
xcopy /E /I /Y "%SRC%" "%DEST%\%NAME%" >> "%LOG%" 2>&1 || echo COPY FAILED: %NAME% (is your DAW still running?) >> "%LOG%"
echo installed %NAME% >> "%LOG%"
rem Cat Hub gets a copy of the instruments (not the MIDI / tuning tools)
if /i "%NAME:-Cat=%" neq "%NAME%" if /i not "%NAME%"=="Muse-Cat.vst3" if /i not "%NAME%"=="Echo-Cat.vst3" if /i not "%NAME%"=="Micro-Cat.vst3" xcopy /E /I /Y "%SRC%" "%APPS%\Hub Cats\%NAME%" >> "%LOG%" 2>&1
exit /b 0


:plugin
set "SRC=build\%1Cat\%1Cat_artefacts\Release\VST3\%1-Cat.vst3"
if not exist "%SRC%" (echo NOT BUILT: %1-Cat >> "%LOG%" & exit /b 0)
xcopy /E /I /Y "%SRC%" "%DEST%\%1-Cat.vst3" >> "%LOG%" 2>&1 || echo COPY FAILED: %1-Cat (is your DAW still running?) >> "%LOG%"
if /I not "%1"=="Muse" if /I not "%1"=="Echo" if /I not "%1"=="Micro" xcopy /E /I /Y "%SRC%" "%APPS%\Hub Cats\%1-Cat.vst3" >> "%LOG%" 2>&1 || echo COPY FAILED: Hub Cats\%1-Cat (is Cat Hub still running?) >> "%LOG%"
exit /b 0

:fx
rem an effect without "-Cat" in its name (Molten): only into the VST3 folder
set "SRC=build\%1\%1_artefacts\Release\VST3\%1.vst3"
if not exist "%SRC%" (echo NOT BUILT: %1 >> "%LOG%" & exit /b 0)
xcopy /E /I /Y "%SRC%" "%DEST%\%1.vst3" >> "%LOG%" 2>&1 || echo COPY FAILED: %1 (is your DAW still running?) >> "%LOG%"
exit /b 0

:app
set "SRC=build\%1\%1_artefacts\Release\%2"
if not exist "%SRC%" (echo NOT BUILT: %2 >> "%LOG%" & exit /b 0)
copy /Y "%SRC%" "%APPS%\" >> "%LOG%" 2>&1 || echo COPY FAILED: %2 (is it still running?) >> "%LOG%"
exit /b 0
