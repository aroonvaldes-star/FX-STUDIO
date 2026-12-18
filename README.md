# FX STUDIO — App Nativa 4 Decks para VirtualDJ, Mixxx y Android (Windows ≡ Linux)

**FX STUDIO** es una aplicación **100% nativa** (multiplataforma, con paridad total entre **Windows** y **Linux**) diseñada para operar de forma independiente en cada pestaña y como consola de ayuda y efectos en tiempo real para **VirtualDJ** (plugin nativo `PanelFXBridge64.dll` / `PanelFXBridge32.dll`, sin login) y **Mixxx** (mapeo MIDI oficial de 4 Decks), además de conexión con teléfono **Android por USB (ADB) o LAN Wi-Fi**.

---

## Muestra Visual Interactiva (HTML)

Para explorar y validar la interfaz sin tocar el código nativo principal, el repositorio incluye ejemplos visuales interactivos en HTML:

- **[`design/fxstudio_showcase.html`](design/fxstudio_showcase.html)** *(y en GitHub Pages: `docs/showcase.html`)*: muestra interactiva completa con las 5 pestañas independientes (**Mezclar 4 Decks**, **Sampler 8×8**, **Crear / Secuenciador**, **Biblioteca** y **Conexiones VDJ / Mixxx / Móvil**), perillas interactivas, temas `Neon` / `Grises` y audio de prueba en Sampler.
- [`design/fxstudio_complete.html`](design/fxstudio_complete.html) y [`design/fxstudio_mockup.html`](design/fxstudio_mockup.html): maquetas de referencia visual.

---

## Funciones Principales (Idénticas en Linux y Windows)

1. **Pestaña `Mezclar` (4 Decks Independientes + Bridge VDJ / Mixxx):**
   - Visor de 4 Waveforms (`Fija` / `Móvil`), BPM por deck (`-1`, `-.5`, `+.5`, `+1`, `SYNC`), `Play/Pausa`, `Rec Sample` (directo al Sampler) y `Rec Master` (WAV 24-bit).
   - **Stem FX** (`ALL | VOC | INST | BASS | BEAT`), **10 Color FX**, **5 Release FX**, **FX Seq / Slicer** y **9 Slots de FX por Deck** (catálogo de 37 efectos DSP + plugins DLL de VirtualDJ).
   - **EQ Isolator de 3 bandas** (`Bajos`, `Medios`, `Altos`) y faders/perillas de volumen sincronizados con VirtualDJ (`127.0.0.1:8088`) y Mixxx (MIDI Canales 1–4).
2. **Pestaña `Sampler 8×8`:**
   - 64 pads por banco (`A–D`), modos `One-Shot`, `Loop`, `Gate`, `Quantize 1/16`, `Stop All`, disparo por teclado y carga de samples locales.
3. **Pestaña `Crear`:**
   - Secuenciador de batería `8×16` (probabilidad 50%, ratchets `x2/x3/x4`, bloqueo de fila), Piano Roll Lead, 5 pistas con `Mute/Solo`, metrónomo y envío directo al Deck 1 / exportación `.wav`.
4. **Pestaña `Biblioteca`:**
   - Escaneo de carpetas locales, búsqueda por título/artista/BPM/tono y carga en 1 clic a cualquier Deck (`D1–D4`).
5. **Conexión con Teléfono Android (USB o LAN Wi-Fi):**
   - **Por USB (`ADB reverse`):** conexión directa por cable sin depender del router.
   - **Por LAN (Wi-Fi):** acceso en `http://<IP-LOCAL>:8089/phone` (`phone_live.html`) con piano táctil, pads beatbox, Stems y micrófono Audio-a-MIDI.

---

## Descarga, Instalador y Actualizador Automático (Windows & Linux)

- **Compilaciones automáticas (Windows x64 y Linux x64):** disponibles en la pestaña **[Actions](https://github.com/aroonvaldes-star/FX-STUDIO/actions)** (`Build FX STUDIO (Windows & Linux Native)`) y **[Releases](https://github.com/aroonvaldes-star/FX-STUDIO/releases)**.

### Instalación Rápida en Windows 10 / 11
1. Ejecuta **`PanelFX\instalar_windows.bat`**:
   - Instala `PanelFXBridge64.dll` y `PanelFXBridge32.dll` en VirtualDJ.
   - Configura el mapeo MIDI de Mixxx si está instalado (`loopMIDI` puerto `FX MASTER`).
   - Compila `FxStudioUpgrade.exe`, crea accesos directos en el Escritorio y activa el actualizador automático desde GitHub cada 30 minutos.
2. Para iniciar: **`PanelFX\lanzar_windows.bat`** o el acceso directo **`FX Studio`**.

### Instalación Rápida en Linux (Fedora / Ubuntu / Arch)
```bash
chmod +x PanelFX/instalar_linux.sh
./PanelFX/instalar_linux.sh
```
- Crea los comandos **`fx-studio`** y **`fx-studio-upgrade`**, el acceso en el menú de aplicaciones, instala el mapeo en Mixxx (`Midi Through Port-0`) y activa el timer automático `systemd --user` para actualizar desde GitHub.

### Actualización Manual en Cualquier Momento
```bash
python3 PanelFX/actualizar_fx_studio.py
```

---

## Compilación Nativa C++ / JUCE (`FXStudio/`)

```bash
cmake -S FXStudio -B FXStudio/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build FXStudio/build --target FXStudio --parallel
```
