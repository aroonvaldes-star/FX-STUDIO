@echo off
REM ============================================================================
REM FX Studio Launcher (Batch wrapper for Launch-FXStudio.ps1)
REM Starts Python Bridge (:8770) + WPF App (WebView2 + MMF Sync)
REM ============================================================================

cd /d "%~dp0"

echo.
echo  +--------------------------------------------------------------+
echo  ^|                     FX STUDIO LAUNCHER                       ^|
echo  ^|          6 Decks / 4x4 FX / Demucs IA / VDJ Sync             ^|
echo  +--------------------------------------------------------------+
echo.

powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Launch-FXStudio.ps1" %*
exit /b %ERRORLEVEL%
