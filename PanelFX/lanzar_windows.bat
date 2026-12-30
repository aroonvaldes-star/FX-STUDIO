@echo off
setlocal enabledelayedexpansion
title FX MASTER — Consola DJ para VirtualDJ y Mixxx (Windows)

set "SCRIPT_DIR=%~dp0"
set "VDJ_DIR=%LOCALAPPDATA%\VirtualDJ"
if not exist "%VDJ_DIR%" set "VDJ_DIR=%USERPROFILE%\Documents\VirtualDJ"

echo ========================================================================
echo   FX MASTER — Instalador y Lanzador para Windows (VirtualDJ + Mixxx)
echo ========================================================================

if exist "%VDJ_DIR%" (
  echo [1/2] Instalando PanelFXBridge.dll en "%VDJ_DIR%"...
  if not exist "%VDJ_DIR%\Plugins64\AutoStart" mkdir "%VDJ_DIR%\Plugins64\AutoStart"
  if not exist "%VDJ_DIR%\Plugins64\SoundEffect" mkdir "%VDJ_DIR%\Plugins64\SoundEffect"
  if not exist "%VDJ_DIR%\Plugins\AutoStart" mkdir "%VDJ_DIR%\Plugins\AutoStart"
  if not exist "%VDJ_DIR%\Plugins\SoundEffect" mkdir "%VDJ_DIR%\Plugins\SoundEffect"

  if exist "%SCRIPT_DIR%PanelFXBridge64.dll" (
    copy /Y "%SCRIPT_DIR%PanelFXBridge64.dll" "%VDJ_DIR%\Plugins64\AutoStart\PanelFXBridge.dll" >nul
    copy /Y "%SCRIPT_DIR%PanelFXBridge64.dll" "%VDJ_DIR%\Plugins64\SoundEffect\PanelFXBridge.dll" >nul
  )
  if exist "%SCRIPT_DIR%PanelFXBridge32.dll" (
    copy /Y "%SCRIPT_DIR%PanelFXBridge32.dll" "%VDJ_DIR%\Plugins\AutoStart\PanelFXBridge.dll" >nul
    copy /Y "%SCRIPT_DIR%PanelFXBridge32.dll" "%VDJ_DIR%\Plugins\SoundEffect\PanelFXBridge.dll" >nul
  )
  echo     OK: PanelFXBridge instalado en VirtualDJ.
) else (
  echo [!] No se detecto carpeta de VirtualDJ. Puedes usar FX MASTER con Mixxx via MIDI.
)

echo [2/2] Iniciando FX MASTER...
if exist "%SCRIPT_DIR%FXStudio.exe" (
  start "" "%SCRIPT_DIR%FXStudio.exe"
  endlocal
  exit /b 0
)

where python >nul 2>&1
if errorlevel 1 (
  echo [ERROR] Python 3 no esta instalado. Descargalo desde https://www.python.org/downloads/
  pause
  exit /b 1
)

python -c "import PySide6.QtWebEngineWidgets" >nul 2>&1
if not errorlevel 1 (
  start "" pythonw "%SCRIPT_DIR%fx_studio_desktop.py"
) else (
  python "%SCRIPT_DIR%iniciar_panel_vdj.py" --vdj-dir "%VDJ_DIR%"
)
endlocal
