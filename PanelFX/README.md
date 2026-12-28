# FX MASTER / FX STUDIO — Consola DJ 4 Decks (VirtualDJ & Mixxx · Windows & Linux)

Consola de efectos y mezcla en vivo de 4 Decks diseñada para **VirtualDJ** (vía plugin nativo `PanelFXBridge64.dll` / `PanelFXBridge32.dll` sin login) y **Mixxx** (vía mapeo MIDI oficial incluido), compatible con **Windows 10/11** y **Linux**.

---

## Características Principales
- **Matriz FX 4 Decks (4 columnas × 3 o 4 efectos por Deck):** hasta 64 efectos en pantalla con 3 perillas rotativas reales, disparo `🔒 LOCK` / `⚡ HOLD`, `STEM FX` (`ALL | VOC | INST | BASS | BEAT`), `Sound Color FX` bipolar (12h) y palancas `RELEASE FX`.
- **Mixer Lateral 4×4 (`MIXER 4 DECKS`):** 4 cuadros (`BAJOS`, `MEDIOS`, `ALTOS`, `MASTER VOL`), cada uno con sus 4 perillas independientes (`D1`, `D2`, `D3`, `D4`) sincronizadas en tiempo real.
- **Selector Rápido de Efectos en 1 Clic:** pestañas por categoría (`Todos`, `Tus Plugins DLL`, `Eco / Delay`, `Rítmico / Hold`, `Transición`, `Filtro / Mod`), opción `En los 4 Decks` y **4 Bancos Rápidos** (`Club / House`, `Techno / Rave`, `Transiciones`, `Mis Plugins DLL`).
- **App de Escritorio Nativa (`fx_studio_desktop.py`):** ventana independiente en Qt6 / PySide6 WebEngine (o modo `--app` en Edge/Chrome).
- **Herramientas separadas incluidas:** `studio_tools.html` (Sample Pad 8×8 + Piano Roll Pro) y `phone_live.html` (`/phone` Wi-Fi Piano & Beatbox → MIDI).

---

## Instalación en Windows 10 / 11

### 1. Con VirtualDJ
1. Instala **Python 3** (si no lo tienes): https://www.python.org/downloads/ (marca *"Add Python to PATH"*).
2. *(Opcional, para ventana nativa)* `pip install PySide6`
3. Haz doble clic en **`lanzar_windows.bat`**:
   - Copia automáticamente `PanelFXBridge64.dll` y `PanelFXBridge32.dll` en `%LOCALAPPDATA%\VirtualDJ\Plugins64\AutoStart` y `SoundEffect`.
   - Inicia el servidor local y abre **FX MASTER**.
4. Abre **VirtualDJ** y pulsa **Conectar VirtualDJ** (puerto `127.0.0.1:8088`, sin login).

### 2. Con Mixxx en Windows
1. Instala **loopMIDI** (gratuito) y crea un puerto virtual llamado **`FX MASTER`**.
2. Ejecuta **`mixxx\instalar_en_mixxx_windows.bat`** (copia `FX_MASTER_Mixxx.midi.xml` y `FX_MASTER_Mixxx.js` en `%LOCALAPPDATA%\Mixxx\controllers`).
3. Abre **Mixxx** → *Preferencias → Controladores → FX MASTER* → marca **Activado** y elige **`FX MASTER 4-Deck Console`**.
4. En **FX MASTER**, pulsa **`MIXXX (MIDI)`** en la barra superior.

---

## Instalación en Linux (Fedora / Ubuntu / Arch)

### 1. Con VirtualDJ (Wine)
```bash
./lanzar_panel.sh
# O versión de escritorio nativa (requiere PySide6):
python3 fx_studio_desktop.py
```

### 2. Con Mixxx en Linux
```bash
./mixxx/instalar_en_mixxx_linux.sh
```
1. Abre **Mixxx** → *Preferencias → Controladores → `Midi Through Port-0`*.
2. Marca **Activado** y elige el preset **`FX MASTER 4-Deck Console`**.
3. En **FX MASTER**, pulsa **`MIXXX (MIDI)`** en la barra superior.

---

## Mapa MIDI para Mixxx (`Canales 1–4` = `Decks 1–4`)
| Control | Mensaje MIDI | Acción en Mixxx |
|---|---|---|
| **Master VOL** | `CC 7` | `[ChannelN] volume` |
| **Bajos / Medios / Altos** | `CC 10 / 11 / 12` | `[EqualizerRack1_[ChannelN]_Effect1] parameter1..3` |
| **Color FX (12h)** | `CC 13` | `[QuickEffectRack1_[ChannelN]] super1` |
| **Slots FX 1–16** | `Note 1–16` | `[EffectRack1_EffectUnit1..4]` + `Effect1..3 enabled` |
| **Perillas FX (1–3)** | `CC 20–67` | `[EffectRack1_EffectUnit1..4]` `meta` / `parameter2..3` / `mix` |
| **Play / Pause** | `Note 60` | `[ChannelN] play` |
| **FX OFF (Pánico)** | `Note 127` | Apaga los 4 EffectUnits del Deck y centra QuickEffect |
