@echo off
setlocal EnableDelayedExpansion
rem Removes the Pro versions of the Cats ("... Pro.vst3") from the VST3 folders. The normal Cats stay.
rem It shows the list first and deletes only after you type Y. Close your DAW first.

set "USERVST=%LOCALAPPDATA%\Programs\Common\VST3"
set "SYSVST=%CommonProgramFiles%\VST3"
set COUNT=0

echo.
echo  Pro versions found:
echo.
for %%D in ("%USERVST%" "%SYSVST%") do (
    if exist "%%~D" (
        for /d %%P in ("%%~D\*Cat Pro.vst3" "%%~D\Molten Pro.vst3" "%%~D\Swarm Pro.vst3" "%%~D\Negative Pro.vst3" "%%~D\Vortex Pro.vst3" "%%~D\Crypt Pro.vst3" "%%~D\Crypt-FX Pro.vst3" "%%~D\Poly-Board Pro.vst3") do (
            echo    %%P
            set /a COUNT+=1
        )
    )
)
if %COUNT%==0 (
    echo    none - nothing to remove.
    echo.
    pause
    exit /b 0
)
echo.
echo  %COUNT% Pro plug-in^(s^). The normal versions are NOT touched.
echo  Close Cubase / your DAW first.
echo.
choice /c YN /m "Delete them"
if errorlevel 2 (
    echo  Nothing deleted.
    pause
    exit /b 0
)
set FAILED=0
for %%D in ("%USERVST%" "%SYSVST%") do (
    if exist "%%~D" (
        for /d %%P in ("%%~D\*Cat Pro.vst3" "%%~D\Molten Pro.vst3" "%%~D\Swarm Pro.vst3" "%%~D\Negative Pro.vst3" "%%~D\Vortex Pro.vst3" "%%~D\Crypt Pro.vst3" "%%~D\Crypt-FX Pro.vst3" "%%~D\Poly-Board Pro.vst3") do (
            rd /s /q "%%P" 2>nul
            if exist "%%P" (
                echo    could not delete: %%P
                set FAILED=1
            ) else (
                echo    deleted: %%~nxP
            )
        )
    )
)
echo.
if %FAILED%==1 (
    echo  Some could not be deleted: is your DAW still open? Ones in "%SYSVST%" need this script
    echo  run as administrator ^(right-click - Run as administrator^).
) else (
    echo  Done. In Cubase: Studio - VST Plug-in Manager - Rescan.
)
echo  Tip: so they are not built again, answer N to "Build the Pro versions too?" in build_and_install.bat.
echo.
pause
