# FX STUDIO / FX MASTER — Consola DJ 4 Decks & Plugin VST3 (VirtualDJ · Mixxx · Windows & Linux)

Suite de efectos y mezcla en vivo de 4 Decks diseñada para **VirtualDJ** (plugin nativo `PanelFXBridge64.dll` / `PanelFXBridge32.dll` sin login) y **Mixxx** (mapeo MIDI oficial incluido), junto con el plugin **VST3 / C++ JUCE (`ARDESY61 Master FX`)**. Compatible con **Windows 10/11** y **Linux**.

---

## 1. FX MASTER — Consola de Escritorio 4 Decks (`PanelFX/`)

Aplicación de escritorio nativa (`fx_studio_desktop.py` en Qt6/PySide6 o modo `--app` en Chrome/Edge) conectada en tiempo real con **VirtualDJ** y **Mixxx**:

### Características Principales
- **Matriz de Efectos 4 Decks (4 columnas × 3 o 4 FX por Deck):** hasta 64 efectos simultáneos con 3 perillas rotativas reales (`effect_slider 1..3`), disparo **`🔒 LOCK` / `⚡ HOLD`**, **`STEM FX`** (`ALL | VOC | INST | BASS | BEAT`), **`Sound Color FX`** bipolar a las 12h (Filter, Dub Echo, Noise, Space, Crush, Sweep, Jet, Mobius) y palancas momentáneas **`RELEASE FX`** (`Echo Out`, `Backspin`, `Brake`, `Loop Out`).
- **Mixer Lateral 4×4 (`MIXER 4 DECKS`):**
  - **`BAJOS`**, **`MEDIOS`** y **`ALTOS`**: 4 perillas independientes por cuadro (`D1`, `D2`, `D3`, `D4`) con doble clic a `0.0 dB`.
  - **`MASTER VOL`**: 4 **faders verticales de canal** (`D1`, `D2`, `D3`, `D4`) sincronizados en vivo con `deck 1..4 level` en VirtualDJ y `CC 7` en Mixxx.
- **Selector Rápido de Efectos en 1 Clic:** pestañas por categoría (`Todos`, `Tus Plugins DLL`, `Eco / Delay`, `Rítmico / Hold`, `Transición`, `Filtro / Mod`), cuadrícula amplia de 4 columnas, opción **`⚡ Equipar en 1 clic`**, **`En los 4 Decks`** y **4 Bancos Rápidos** (`🔥 Club / House`, `⚡ Techno / Rave`, `🌊 Transiciones`, `🎛 Mis Plugins DLL`).
- **Telemetría en Vivo + Post-Fader:** lee Play, BPM, VU, EQ, Color FX y Volumen en tiempo real (4 Hz) y sincroniza `Post-Fader FX`.
- **Herramientas separadas incluidas en `PanelFX/`:**
  - `studio_tools.html`: Sample Pad 8×8 AKAI Force (`.vdjstems` nativos + grabador Master) y Piano Roll Pro (13 notas cromáticas × 16 pasos + extractor de melodía + entrada de audio en vivo → MIDI).
  - `phone_live.html` (`/phone`): compañero móvil por Wi-Fi/USB con piano táctil, pads beatbox y micrófono Audio-a-MIDI.

---

### Instalación Rápida en Windows 10 / 11

#### VirtualDJ (Windows)
1. Instala **Python 3** (marca *"Add Python to PATH"*). *(Opcional para ventana nativa: `pip install PySide6`)*
2. Haz doble clic en **`PanelFX\lanzar_windows.bat`**:
   - Instala automáticamente `PanelFXBridge64.dll` y `PanelFXBridge32.dll` en `%LOCALAPPDATA%\VirtualDJ\Plugins64\AutoStart` y `SoundEffect`.
   - Inicia el servidor y abre **FX MASTER**.
3. Abre **VirtualDJ** y pulsa **Conectar VirtualDJ** (`127.0.0.1:8088`, sin login).

#### Mixxx (Windows)
1. Instala **loopMIDI** (gratuito) y crea un puerto llamado **`FX MASTER`**.
2. Ejecuta **`PanelFX\mixxx\instalar_en_mixxx_windows.bat`**.
3. En **Mixxx** → *Preferencias → Controladores → FX MASTER* → activa **`FX MASTER 4-Deck Console`**.
4. En **FX MASTER**, pulsa **`MIXXX (MIDI)`** en la barra superior.

---

### Instalación Rápida en Linux (Fedora / Ubuntu / Arch)

#### VirtualDJ (Wine)
```bash
./PanelFX/lanzar_panel.sh
# O ventana de escritorio nativa (PySide6):
python3 PanelFX/fx_studio_desktop.py
```

#### Mixxx (Linux)
```bash
./PanelFX/mixxx/instalar_en_mixxx_linux.sh
```
1. En **Mixxx** → *Preferencias → Controladores → `Midi Through Port-0`* → activa **`FX MASTER 4-Deck Console`**.
2. En **FX MASTER**, pulsa **`MIXXX (MIDI)`** en la barra superior.

---

## 2. Plugin VST3 / C++ JUCE (`ARDESY61 Master FX`)

Plugin VST3 + App Standalone compilable en C++ / JUCE 8 con `SEND VDJ` / `INSERT`, True Bypass, EQ Isolator 3 bandas, 18 Live FX en 3 bancos + XY Pad, Sampler MPC de 8 pads, Piano/Synth y Cabina de Micrófono con Auto-Talkover.

### Compilar e Instalar VST3
- **GitHub Actions:** pestaña **Actions** → **Build ARDESY61 Master FX** → descarga `ARDESY61-Master-FX-Windows-x64-VST3`.
- **Linux (Audacity / DAW nativo):** `./scripts/install-linux-vst3.sh`
- **VirtualDJ en Bottles (Linux):** `./scripts/install-bottles-vst3.sh ~/Downloads/"ARDESY61 Master FX.vst3" NombreDeTuBotella`
