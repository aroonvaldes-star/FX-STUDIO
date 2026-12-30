@echo off
setlocal enabledelayedexpansion
chcp 65001 >nul

set "SRC_DIR=%~dp0"
if "%SRC_DIR:~-1%"=="\" set "SRC_DIR=%SRC_DIR:~0,-1%"
set "VDJ_DIR=%LOCALAPPDATA%\VirtualDJ"
set "INSTALL_DIR=%VDJ_DIR%\PanelFX"

echo ============================================================
echo   FX STUDIO — Instalador Oficial para Windows 10 / 11
echo ============================================================
echo   Origen : %SRC_DIR%
echo   Destino: %INSTALL_DIR%
echo.

:: 1. Verificar Python 3
set "PY_CMD="
where python >nul 2>&1 && set "PY_CMD=python"
if "%PY_CMD%"=="" (
  where py >nul 2>&1 && set "PY_CMD=py -3"
)
if "%PY_CMD%"=="" (
  echo [ERROR] No se encontro Python 3 en el sistema.
  echo         Descargalo en https://www.python.org/downloads/ y marca "Add Python to PATH".
  pause
  exit /b 1
)

:: 2. Sincronizar archivos + DLLs de VirtualDJ usando fx_studio_upgrade.py
%PY_CMD% "%SRC_DIR%\fx_studio_upgrade.py" --source "%SRC_DIR%" --target "%INSTALL_DIR%" --build-manifest
if errorlevel 1 (
  echo [ERROR] Fallo la copia de archivos.
  pause
  exit /b 1
)

:: 3. Compilar FXStudio.exe (lanzador principal) y FxStudioUpgrade.exe nativos (sin Visual Studio)
set "CSC_EXE=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC_EXE%" set "CSC_EXE=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
set "ICON_ARG="
if exist "%SRC_DIR%\fx-studio.ico" set "ICON_ARG=/win32icon:%SRC_DIR%\fx-studio.ico"
if exist "%CSC_EXE%" (
  if exist "%SRC_DIR%\FXStudioLauncher.cs" (
    echo [INFO] Compilando FXStudio.exe nativo...
    "%CSC_EXE%" /nologo /optimize /target:winexe %ICON_ARG% /r:System.Windows.Forms.dll /r:System.Drawing.dll /out:"%INSTALL_DIR%\FXStudio.exe" "%SRC_DIR%\FXStudioLauncher.cs"
    if exist "%INSTALL_DIR%\FXStudio.exe" (
      echo   [OK] FXStudio.exe listo en %INSTALL_DIR%
    )
  )
  echo [INFO] Compilando FxStudioUpgrade.exe nativo...
  "%CSC_EXE%" /nologo /optimize %ICON_ARG% /out:"%INSTALL_DIR%\FxStudioUpgrade.exe" "%SRC_DIR%\FxStudioUpgrade.cs"
  if exist "%INSTALL_DIR%\FxStudioUpgrade.exe" (
    echo   [OK] FxStudioUpgrade.exe listo en %INSTALL_DIR%
  )
) else (
  echo [INFO] csc.exe no encontrado; se copiara FXStudio.exe precompilado si existe.
)

:: 4. Instalar mapeo de Mixxx si existe
if exist "%LOCALAPPDATA%\Mixxx" (
  if exist "%SRC_DIR%\mixxx\instalar_en_mixxx_windows.bat" (
    echo [INFO] Detectado Mixxx — instalando controlador MIDI FX MASTER...
    call "%SRC_DIR%\mixxx\instalar_en_mixxx_windows.bat"
  )
)

:: 4b. Activar actualizaciones automaticas cada 30 min desde GitHub
%PY_CMD% "%INSTALL_DIR%\actualizar_fx_studio.py" --install-auto --target "%INSTALL_DIR%"

:: 5. Crear accesos directos en el Escritorio (FX Studio + Actualizar FX Studio)
set "LAUNCH_TARGET=%INSTALL_DIR%\lanzar_windows.bat"
if exist "%INSTALL_DIR%\FXStudio.exe" set "LAUNCH_TARGET=%INSTALL_DIR%\FXStudio.exe"
set "DESKTOP=%USERPROFILE%\Desktop"
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ws = New-Object -ComObject WScript.Shell;" ^
  "$s1 = $ws.CreateShortcut('%DESKTOP%\FX Studio.lnk');" ^
  "$s1.TargetPath = '%LAUNCH_TARGET%';" ^
  "$s1.WorkingDirectory = '%INSTALL_DIR%';" ^
  "if (Test-Path '%INSTALL_DIR%\fx-studio.ico') { $s1.IconLocation = '%INSTALL_DIR%\fx-studio.ico' };" ^
  "$s1.Description = 'Consola DJ 6 Decks + VirtualDJ Bridge + MIDI + Stems';" ^
  "$s1.Save();" ^
  "$s2 = $ws.CreateShortcut('%DESKTOP%\Actualizar FX Studio.lnk');" ^
  "$s2.TargetPath = '%INSTALL_DIR%\actualizar_fx_studio.bat';" ^
  "$s2.WorkingDirectory = '%INSTALL_DIR%';" ^
  "$s2.Description = 'Actualizador automatico de FX Studio desde GitHub';" ^
  "$s2.Save();"

echo.
echo ============================================================
echo   [OK] FX STUDIO instalado correctamente en Windows
echo ============================================================
echo   * Acceso directo creado: Escritorio\FX Studio.lnk
echo   * Actualizador creado  : Escritorio\Actualizar FX Studio.lnk
echo   * Modo automatico live : FxStudioUpgrade.exe --source "%SRC_DIR%" --watch
echo.
pause
exit /b 0
