@echo off
setlocal
REM ============================================================================
REM Activar aceleracion GPU NVIDIA CUDA 12.1 para Demucs IA en FX Studio
REM Descarga e instala PyTorch + CUDA 12.1 (~2.4 GB) en .\stems-env (Python 3.12)
REM ============================================================================
cd /d "%~dp0"
if not exist "stems-env\Scripts\python.exe" (
    echo [FX STUDIO] Creando entorno virtual stems-env con Python 3.12...
    "%LOCALAPPDATA%\Python\pythoncore-3.12-64\python.exe" -m venv stems-env
)
echo [FX STUDIO] Instalando PyTorch con soporte CUDA 12.1 + Demucs...
"stems-env\Scripts\python.exe" -m pip install --upgrade pip
"stems-env\Scripts\python.exe" -m pip install torch torchaudio --index-url https://download.pytorch.org/whl/cu121
"stems-env\Scripts\python.exe" -m pip install demucs soundfile numpy pyyaml
echo.
echo [FX STUDIO] Verificando GPU CUDA:
"stems-env\Scripts\python.exe" -c "import torch, demucs; print('Torch:', torch.__version__, '| CUDA activo:', torch.cuda.is_available(), '| GPU:', torch.cuda.get_device_name(0) if torch.cuda.is_available() else 'CPU')"
echo.
echo Listo. Reinicia FXStudioWPF.exe para usar Demucs en GPU CUDA automaticamente.
pause
