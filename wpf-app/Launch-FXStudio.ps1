<#
.SYNOPSIS
    FX Studio Launcher - Starts Python Bridge + WPF App (WebView2 + MMF Sync)
.DESCRIPTION
    Launches the complete FX Studio stack:
    1. Python Bridge (PanelFX/iniciar_panel_vdj.py) - serves UI on :8770, bridges to VirtualDJ :8088
    2. WPF App (FXStudioWPF.exe) - WebView2 host with MemoryMappedFile multi-instance sync

    Handles prerequisites, optional admin elevation, clean shutdown when WPF closes, and logging.
#>

param(
    [switch]$NoPythonBridge,
    [switch]$NoWpfApp,
    [switch]$RunAsAdmin,
    [switch]$WaitForVdj,
    [int]$VdjPort = 8088,
    [int]$BridgePort = 8770
)

$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$logFile = Join-Path $scriptDir "fxstudio_launcher_$(Get-Date -Format 'yyyyMMdd_HHmmss').log"

function Write-Log {
    param([string]$Message, [string]$Level = "INFO")
    $entry = "[$(Get-Date -Format 'HH:mm:ss')] [$Level] $Message"
    Write-Host $entry
    Add-Content -Path $logFile -Value $entry
}

function Test-IsAdmin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    return ([Security.Principal.WindowsPrincipal]$id).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Check-Prerequisites {
    Write-Log "Checking prerequisites..."

    $webview2 = Get-ItemProperty "HKLM:\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" -ErrorAction SilentlyContinue
    if (-not $webview2) {
        Write-Log "WebView2 Runtime NOT found. Install from: https://developer.microsoft.com/en-us/microsoft-edge/webview2/" "WARN"
    } else {
        Write-Log "WebView2 Runtime: $($webview2.pv)"
    }

    $stemsEnv = Join-Path $scriptDir "stems-env\Scripts\python.exe"
    if (Test-Path $stemsEnv) {
        Write-Log "Demucs venv found: $stemsEnv"
    } else {
        Write-Log "Demucs venv NOT found. Run .\instalar_demucs_cuda.bat if GPU stems are needed" "WARN"
    }

    if ($WaitForVdj) {
        Write-Log "Waiting for VirtualDJ on port $VdjPort..."
        $timeout = 30
        $start = Get-Date
        $vdjOk = $false
        while (((Get-Date) - $start).TotalSeconds -lt $timeout) {
            try {
                $resp = Invoke-WebRequest -Uri "http://127.0.0.1:${VdjPort}/query?script=version" -TimeoutSec 2 -UseBasicParsing -ErrorAction Stop
                if ($resp.StatusCode -eq 200) {
                    Write-Log "VirtualDJ detected: $($resp.Content.Trim())"
                    $vdjOk = $true
                    break
                }
            } catch { }
            Start-Sleep -Seconds 1
        }
        if (-not $vdjOk) {
            Write-Log "VirtualDJ not responding on port $VdjPort after ${timeout}s" "WARN"
        }
    }
}

function Start-PythonBridge {
    Write-Log "Starting Python Bridge (PanelFX)..."
    $bridgeScript = Join-Path $scriptDir "PanelFX\iniciar_panel_vdj.py"
    if (-not (Test-Path $bridgeScript)) {
        Write-Log "Bridge script not found: $bridgeScript" "ERROR"
        return $null
    }

    $pythonExe = Join-Path $scriptDir "stems-env\Scripts\python.exe"
    if (-not (Test-Path $pythonExe)) {
        $pythonExe = "$env:LOCALAPPDATA\Python\pythoncore-3.12-64\python.exe"
    }
    if (-not (Test-Path $pythonExe)) {
        $pythonExe = "python"
    }

    $argList = @("`"$bridgeScript`"", "--port", "$BridgePort", "--no-browser", "--no-auto-stems")
    $proc = Start-Process -FilePath $pythonExe -ArgumentList $argList `
        -WorkingDirectory (Join-Path $scriptDir "PanelFX") `
        -PassThru -WindowStyle Hidden

    Write-Log "Python Bridge started (PID: $($proc.Id)) on port $BridgePort"
    return $proc
}

function Start-WpfApp {
    Write-Log "Starting WPF App (FXStudioWPF.exe)..."
    $exePath = Join-Path $scriptDir "FXStudioWPF.exe"
    if (-not (Test-Path $exePath)) {
        Write-Log "WPF executable not found: $exePath" "ERROR"
        return $null
    }

    $proc = Start-Process -FilePath $exePath -WorkingDirectory $scriptDir -PassThru
    Write-Log "WPF App started (PID: $($proc.Id))"
    return $proc
}

function Stop-Processes {
    param($procs)
    foreach ($p in $procs) {
        if ($p -and -not $p.HasExited) {
            Write-Log "Stopping PID $($p.Id) ($($p.ProcessName))..."
            try { $p.CloseMainWindow() | Out-Null } catch {}
            Start-Sleep -Milliseconds 500
            if (-not $p.HasExited) { try { $p.Kill() } catch {} }
        }
    }
}

# ─── MAIN ───
Write-Log "=== FX Studio Launcher Started ==="
Write-Log "Script dir: $scriptDir"
Write-Log "Log file: $logFile"

if ($RunAsAdmin -and -not (Test-IsAdmin)) {
    Write-Log "Re-launching as Administrator..."
    $forward = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "`"$($MyInvocation.MyCommand.Definition)`"")
    foreach ($kv in $PSBoundParameters.GetEnumerator()) {
        if ($kv.Key -eq "RunAsAdmin") { continue }
        if ($kv.Value -is [switch]) {
            if ($kv.Value.IsPresent) { $forward += "-$($kv.Key)" }
        } else {
            $forward += "-$($kv.Key)"
            $forward += "$($kv.Value)"
        }
    }
    Start-Process powershell.exe -ArgumentList $forward -Verb RunAs
    exit
}

Check-Prerequisites

$processes = @()
$pyProc = $null
$wpfProc = $null
$exitCode = 0

try {
    if (-not $NoPythonBridge) {
        $pyProc = Start-PythonBridge
        if ($pyProc) { $processes += $pyProc }
        Start-Sleep -Seconds 2
    }

    if (-not $NoWpfApp) {
        $wpfProc = Start-WpfApp
        if ($wpfProc) { $processes += $wpfProc }
    }

    if ($processes.Count -eq 0) {
        Write-Log "No processes started. Exiting." "ERROR"
        $exitCode = 1
    } else {
        Write-Log "All components running. Close FX Studio or press Ctrl+C to stop."
        Write-Log "Python Bridge UI: http://127.0.0.1:$BridgePort/studio"
        Write-Log "WPF App: FXStudioWPF.exe (WebView2 + MMF Sync)"
        Write-Log "VirtualDJ Network Control expected on: http://127.0.0.1:$VdjPort"

        if ($wpfProc) {
            # Cerrar también el puente Python oculto cuando el usuario cierre la ventana WPF
            while (-not $wpfProc.HasExited) {
                Start-Sleep -Milliseconds 500
            }
            Write-Log "WPF App closed."
        } else {
            while (@($processes | Where-Object { -not $_.HasExited }).Count -gt 0) {
                Start-Sleep -Seconds 1
            }
            Write-Log "All processes exited."
        }
    }
} catch {
    Write-Log "ERROR: $_" "ERROR"
    $exitCode = 1
} finally {
    Write-Log "Shutting down..."
    Stop-Processes $processes
    Write-Log "=== FX Studio Launcher Stopped ==="
}

exit $exitCode
