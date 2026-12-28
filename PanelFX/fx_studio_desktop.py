#!/usr/bin/env python3
"""
FX STUDIO — Aplicación de Escritorio Nativa (PySide6 + QtWebEngine / Chromium)
Lanza automáticamente el puente local (iniciar_panel_vdj.py) si no está activo
y abre FX STUDIO en una ventana de escritorio independiente con soporte nativo
para Web Audio, Micrófono/Audio en Vivo y Web MIDI.
"""

from __future__ import annotations

import os
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

from PySide6.QtCore import QUrl, Qt
from PySide6.QtGui import QColor, QIcon
from PySide6.QtWebEngineCore import QWebEnginePage, QWebEngineProfile, QWebEngineSettings
from PySide6.QtWebEngineWidgets import QWebEngineView
from PySide6.QtWidgets import QApplication, QMainWindow

SCRIPT_DIR = Path(__file__).resolve().parent
SERVER_SCRIPT = SCRIPT_DIR / "iniciar_panel_vdj.py"
ICON_FILE = SCRIPT_DIR / "panel-fx-vdj.svg"
PANEL_URL = "http://127.0.0.1:8765/"
PROFILE_DIR = Path.home() / ".local" / "share" / "fx-studio-desktop"


def _is_server_up(timeout: float = 0.4) -> bool:
    try:
        with urllib.request.urlopen(f"{PANEL_URL}api/info", timeout=timeout) as resp:
            return resp.status == 200
    except Exception:
        return False


def _ensure_server_running() -> subprocess.Popen | None:
    if _is_server_up():
        return None
    # Si había un proceso colgado ocupando el puerto 8765 sin responder, limpiarlo primero (Linux/macOS)
    if sys.platform != "win32":
        try:
            out = subprocess.check_output(["pgrep", "-f", "iniciar_panel_vdj.py"], text=True)
            for line in out.splitlines():
                pid = int(line.strip())
                if pid != os.getpid():
                    os.kill(pid, 9)
            time.sleep(0.2)
        except Exception:
            pass
    popen_kwargs = {
        "stdin": subprocess.DEVNULL,
        "stdout": subprocess.DEVNULL,
        "stderr": subprocess.DEVNULL,
    }
    if sys.platform == "win32":
        popen_kwargs["creationflags"] = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    else:
        popen_kwargs["start_new_session"] = True
    proc = subprocess.Popen(
        [sys.executable, str(SERVER_SCRIPT), "--no-browser"],
        **popen_kwargs,
    )
    deadline = time.time() + 6.0
    while time.time() < deadline:
        if _is_server_up(0.35):
            return proc
        time.sleep(0.15)
    return proc


class FxStudioPage(QWebEnginePage):
    def __init__(self, profile: QWebEngineProfile, parent=None):
        super().__init__(profile, parent)
        self.featurePermissionRequested.connect(self._on_permission_requested)

    def _on_permission_requested(self, security_origin: QUrl, feature: QWebEnginePage.Feature) -> None:
        # Conceder automáticamente micrófono / audio en vivo / portapapeles para 127.0.0.1
        if security_origin.host() in ("127.0.0.1", "localhost"):
            self.setFeaturePermission(
                security_origin,
                feature,
                QWebEnginePage.PermissionPolicy.PermissionGrantedByUser,
            )
        else:
            self.setFeaturePermission(
                security_origin,
                feature,
                QWebEnginePage.PermissionPolicy.PermissionDeniedByUser,
            )


class FxStudioWindow(QMainWindow):
    def __init__(self) -> None:
        super().__init__()
        self.setWindowTitle("FX MASTER — Panel FX 4 Decks Pro (VirtualDJ)")
        self.resize(1440, 900)
        self.setMinimumSize(1024, 680)
        self.setStyleSheet("background-color: #0b0e14;")
        if ICON_FILE.is_file():
            self.setWindowIcon(QIcon(str(ICON_FILE)))

        PROFILE_DIR.mkdir(parents=True, exist_ok=True)
        self.profile = QWebEngineProfile("fx-studio", self)
        self.profile.setPersistentStoragePath(str(PROFILE_DIR / "storage"))
        # Limitar caché HTTP a 8 MB en RAM para minimizar consumo junto a OBS Studio
        self.profile.setHttpCacheType(QWebEngineProfile.HttpCacheType.MemoryHttpCache)
        self.profile.setHttpCacheMaximumSize(8 * 1024 * 1024)
        self.profile.downloadRequested.connect(self._on_download)

        settings = self.profile.settings()
        settings.setAttribute(QWebEngineSettings.WebAttribute.PlaybackRequiresUserGesture, False)
        settings.setAttribute(QWebEngineSettings.WebAttribute.LocalStorageEnabled, True)
        settings.setAttribute(QWebEngineSettings.WebAttribute.JavascriptCanAccessClipboard, True)

        self.page = FxStudioPage(self.profile, self)
        self.page.setBackgroundColor(QColor("#0b0e14"))

        self.view = QWebEngineView(self)
        self.view.setPage(self.page)
        self.setCentralWidget(self.view)
        self.view.load(QUrl(PANEL_URL))

    def _on_download(self, download) -> None:
        dl_dir = Path.home() / "Descargas"
        if not dl_dir.is_dir():
            dl_dir = Path.home() / "Downloads"
        dl_dir.mkdir(parents=True, exist_ok=True)
        download.setDownloadDirectory(str(dl_dir))
        download.accept()

    def closeEvent(self, event) -> None:
        self.view.setPage(None)
        self.page.deleteLater()
        super().closeEvent(event)


def main() -> int:
    # Optimizado para bajo consumo de RAM/VRAM junto a OBS Studio + baja latencia Web MIDI/Audio
    flags = os.environ.get("QTWEBENGINE_CHROMIUM_FLAGS", "")
    extra = (
        "--autoplay-policy=no-user-gesture-required "
        "--enable-web-midi "
        "--disable-background-timer-throttling "
        "--disable-renderer-backgrounding "
        "--js-flags=--max-old-space-size=128 "
        "--renderer-process-limit=1 "
        "--disable-dev-shm-usage "
        "--disable-smooth-scrolling "
        "--disable-extensions "
        "--disable-background-networking "
        "--disable-sync "
        "--disable-gpu-vsync"
    )
    if "--renderer-process-limit=1" not in flags:
        os.environ["QTWEBENGINE_CHROMIUM_FLAGS"] = f"{flags} {extra}".strip()

    _ensure_server_running()

    app = QApplication(sys.argv)
    app.setApplicationName("FX STUDIO")
    app.setDesktopFileName("fx-studio")
    if ICON_FILE.is_file():
        app.setWindowIcon(QIcon(str(ICON_FILE)))

    win = FxStudioWindow()
    win.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
