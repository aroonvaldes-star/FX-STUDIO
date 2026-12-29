#!/usr/bin/env python3
"""
FX STUDIO 6 DECKS — Aplicación de Escritorio Nativa (PySide6 + QtWebEngine / Chromium)
Lanza automáticamente el puente local (iniciar_panel_vdj.py en puerto 8770),
abre FX STUDIO 6 Decks y permite abrir TODAS las pestañas en ventanas nativas separadas
(Piano, MIDI, Micrófono, Demucs IA, Conectar, Barra Master, Configuración y Clásico VDJ)
con soporte nativo para Web Audio, Micrófono, Web MIDI y BroadcastChannel sincronizado.
"""

from __future__ import annotations

import os
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

from PySide6.QtCore import QUrl
from PySide6.QtGui import QColor, QIcon
from PySide6.QtWebEngineCore import QWebEnginePage, QWebEngineProfile, QWebEngineSettings
from PySide6.QtWebEngineWidgets import QWebEngineView
from PySide6.QtWidgets import QApplication, QMainWindow

SCRIPT_DIR = Path(__file__).resolve().parent
SERVER_SCRIPT = SCRIPT_DIR / "iniciar_panel_vdj.py"
ICON_FILE = SCRIPT_DIR / "panel-fx-vdj.svg"
PANEL_PORT = 8770
PANEL_URL = f"http://127.0.0.1:{PANEL_PORT}/studio"
PROFILE_DIR = Path.home() / ".local" / "share" / "fx-studio-desktop"
CHILD_WINDOWS: list[QMainWindow] = []


def _is_server_up(timeout: float = 0.4) -> bool:
    try:
        with urllib.request.urlopen(f"http://127.0.0.1:{PANEL_PORT}/api/info", timeout=timeout) as resp:
            return resp.status == 200
    except Exception:
        return False


def _ensure_server_running() -> subprocess.Popen | None:
    if _is_server_up():
        return None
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
        [sys.executable, str(SERVER_SCRIPT), "--port", str(PANEL_PORT), "--no-browser"],
        **popen_kwargs,
    )
    deadline = time.time() + 8.0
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

    def createWindow(self, windowType: QWebEnginePage.WebWindowType) -> QWebEnginePage:
        """Abre cada pestaña (Piano, MIDI, Micrófono, Demucs, Conectar, Config, Barra) en su propia ventana nativa."""
        child = FxChildWindow(self.profile())
        CHILD_WINDOWS.append(child)
        child.destroyed.connect(lambda: CHILD_WINDOWS.remove(child) if child in CHILD_WINDOWS else None)
        child.show()
        return child.page


class FxChildWindow(QMainWindow):
    def __init__(self, profile: QWebEngineProfile) -> None:
        super().__init__()
        self.setWindowTitle("FX Studio — Ventana Independiente")
        self.resize(1260, 820)
        self.setStyleSheet("background-color: #0b0f17;")
        if ICON_FILE.is_file():
            self.setWindowIcon(QIcon(str(ICON_FILE)))
        self.page = FxStudioPage(profile, self)
        self.page.setBackgroundColor(QColor("#0b0f17"))
        self.page.titleChanged.connect(self.setWindowTitle)
        self.view = QWebEngineView(self)
        self.view.setPage(self.page)
        self.setCentralWidget(self.view)

    def closeEvent(self, event) -> None:
        self.view.setPage(None)
        self.page.deleteLater()
        if self in CHILD_WINDOWS:
            CHILD_WINDOWS.remove(self)
        super().closeEvent(event)


class FxStudioWindow(QMainWindow):
    def __init__(self) -> None:
        super().__init__()
        self.setWindowTitle("FX STUDIO — 6 Decks · Demucs IA · Versión Final")
        self.resize(1460, 920)
        self.setMinimumSize(1024, 680)
        self.setStyleSheet("background-color: #0b0f17;")
        if ICON_FILE.is_file():
            self.setWindowIcon(QIcon(str(ICON_FILE)))

        PROFILE_DIR.mkdir(parents=True, exist_ok=True)
        self.profile = QWebEngineProfile("fx-studio-6decks", self)
        self.profile.setPersistentStoragePath(str(PROFILE_DIR / "storage"))
        self.profile.setHttpCacheType(QWebEngineProfile.HttpCacheType.MemoryHttpCache)
        self.profile.setHttpCacheMaximumSize(12 * 1024 * 1024)
        self.profile.downloadRequested.connect(self._on_download)

        settings = self.profile.settings()
        settings.setAttribute(QWebEngineSettings.WebAttribute.PlaybackRequiresUserGesture, False)
        settings.setAttribute(QWebEngineSettings.WebAttribute.LocalStorageEnabled, True)
        settings.setAttribute(QWebEngineSettings.WebAttribute.JavascriptCanAccessClipboard, True)
        settings.setAttribute(QWebEngineSettings.WebAttribute.JavascriptCanOpenWindows, True)

        self.page = FxStudioPage(self.profile, self)
        self.page.setBackgroundColor(QColor("#0b0f17"))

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
        for ch in list(CHILD_WINDOWS):
            try:
                ch.close()
            except Exception:
                pass
        self.view.setPage(None)
        self.page.deleteLater()
        super().closeEvent(event)


def main() -> int:
    flags = os.environ.get("QTWEBENGINE_CHROMIUM_FLAGS", "")
    extra = (
        "--autoplay-policy=no-user-gesture-required "
        "--enable-web-midi "
        "--disable-background-timer-throttling "
        "--disable-renderer-backgrounding "
        "--disable-dev-shm-usage"
    )
    if "--enable-web-midi" not in flags:
        os.environ["QTWEBENGINE_CHROMIUM_FLAGS"] = f"{flags} {extra}".strip()

    _ensure_server_running()

    app = QApplication(sys.argv)
    app.setApplicationName("FX STUDIO 6 DECKS")
    app.setDesktopFileName("fx-studio")
    if ICON_FILE.is_file():
        app.setWindowIcon(QIcon(str(ICON_FILE)))

    win = FxStudioWindow()
    win.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
