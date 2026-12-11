@echo off
setlocal
set "DIR=%~dp0"
python "%DIR%actualizar_fx_studio.py" %*
pause
