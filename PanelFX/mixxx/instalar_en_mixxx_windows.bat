@echo off
setlocal
set "SCRIPT_DIR=%~dp0"
set "MIXXX_CTRL_DIR=%LOCALAPPDATA%\Mixxx\controllers"
if not exist "%MIXXX_CTRL_DIR%" mkdir "%MIXXX_CTRL_DIR%"
copy /Y "%SCRIPT_DIR%FX_MASTER_Mixxx.midi.xml" "%MIXXX_CTRL_DIR%\" >nul
copy /Y "%SCRIPT_DIR%FX_MASTER_Mixxx.js" "%MIXXX_CTRL_DIR%\" >nul
echo ========================================================================
echo   OK: Mapeo FX MASTER instalado en %MIXXX_CTRL_DIR%
echo ========================================================================
echo   1. Instala loopMIDI (gratuito) y crea un puerto llamado "FX MASTER".
echo   2. Abre Mixxx -^> Preferencias -^> Controladores -^> FX MASTER.
echo   3. Marca "Activado" y selecciona "FX MASTER 4-Deck Console".
echo   4. En FX MASTER, cambia al modo "MIXXX (MIDI)".
pause
endlocal
