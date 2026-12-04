# ARDESY61 Master FX — Consola Maestra DJ (VST3 / C++ JUCE)

Plugin VST3 + App Standalone diseñada en C++ / JUCE 8 con estética **ARDESY61**, optimizada para usarse en vivo sobre **Virtual DJ** (incluyendo Virtual DJ corriendo en **Bottles / Wine** en Linux) y totalmente compatible con los efectos nativos y descargados de Virtual DJ.

---

## Compatibilidad Total con Efectos de Virtual DJ
- **Modo `SEND VDJ` vs `INSERT`**:
  - **`SEND VDJ` (Paralelo / Cadena segura)**: deja pasar intacta la señal y todos los efectos activos o descargados de Virtual DJ, sumando únicamente las colas/efectos de ARDESY61, Sampler, Piano y Mic encima.
  - **`INSERT`**: procesa la señal completa en línea (EQ Isolator + Color Filter + Rack FX).
- **True Bypass nativo VST3 (`BYPASS`)**: sincronizado con el botón On/Off de Virtual DJ; además el **EQ Isolator** y **Color Filter** hacen bypass real sin coloración ni cambio de fase cuando están en `0 dB` / centro.
- **Limitador transparente**: ganancia exacta `1.0` (0 dB) por debajo de `-0.7 dBFS` — no aplasta ni baja el volumen de tus canciones ni de los efectos de Virtual DJ.
- **Barra Compacta `MINI` (`940×196`)**: alterna con un clic entre la consola completa (`940×540`) y una barra flotante compacta para no tapar los decks ni los efectos de Virtual DJ.
- **Teclado seguro (`KB` OFF por defecto en VST3)**: no secuestra los atajos de Virtual DJ a menos que actives el botón `KB`.
- **5 Presets integrados**: `VDJ Chain Clean`, `Club Dub & Space`, `Build-Up & Drop`, `Lo-Fi Jet Deck`, `Broadcast Vocal`.

---

## Módulos Incluidos

### 1. Mezclador Maestro & Cadena VDJ (siempre visible a la derecha)
- Selector **`INSERT` / `SEND VDJ`**.
- **EQ Isolator de 3 bandas** (`HIGH`, `MID`, `LOW`) con doble clic para reset a `0.0 dB` + botones **KILL** (`K-HI`, `K-MD`, `K-LO`) compatibles con modo **HOLD** o **LATCH**.
- **Master Color Filter** bipolar (LPF cian a la izquierda, HPF dorado a la derecha) + **RESO**.
- Faders verticales **FX MIX** y **MASTER** + **Limiter Safe** + **VU Meter estéreo LED**.
- **BPM Host Sync** automático desde Virtual DJ + **TAP TEMPO** + botón **STOP / PANIC**.

### 2. Live FX — 18 Efectos Completos estilo Virtual DJ en 3 Bancos + Touch XY Pad (Pestaña `LIVE FX`)
- **Touch FX XY Pad**: controla en vivo con el mouse `FILTER`, `ECHO`, `REVERB`, `FLANGER` o `BITCRUSH` en modo **HOLD** (suelta = vuelve a neutro) o **LOCK**.
- **Modo `LATCH` o `HOLD`** en los 18 efectos (**clic derecho = HOLD instantáneo siempre**):
  - **BANK A — CLUB CORE (6 FX)**: `ECHO / DUB`, `CLUB REVERB`, `FLANGER / JET`, `BEAT ROLL (1/16..1/1)`, `VINYL BRAKE`, `BITCRUSH LO-FI`.
  - **BANK B — VDJ COLOR FX (6 FX)**: `CUT / TRANCE GATE`, `DISTORTION / DRIVE`, `NOISE SWEEP`, `SPIRAL DELAY`, `PITCH SHIFT (±12 st)`, `STEREO PHASER`.
  - **BANK C — VDJ BEAT & TURNTABLIST (6 FX)**: `BACKSPIN`, `REVERSE / FLIPPIN`, `BEATGRID SLICER`, `AUTO-WAH LFO`, `AUTO-PAN / TREMOLO`, `ROBOT / RING MOD`.

### 3. Sampler Deck & Live Loop (Pestaña `SAMPLER`)
- **8 Pads grandes estilo MPC** (`Q W E R` / `A S D F` o MIDI notas `36–43`):
  - 7 one-shots integrados + pad **`LIVE LOOP`** con selector de duración (`1/2 BAR`, `1 BAR`, `2 BARS`).
  - Arrastra `.wav`, `.mp3`, `.flac`, `.ogg` o `.aiff` sobre cualquier pad, o haz clic derecho para cargar, activar Loop o restaurar el sonido integrado.

### 4. Piano, Sintetizador y Pedalera (Pestaña `PIANO`)
- Selector directo de 5 instrumentos (`PIANO`, `E-PNO`, `SAW`, `808`, `ORGAN`) + octava + 5 controles de síntesis.
- **Pedalera en vivo**: `SUSTAIN` (`CC64`), `OVERDRIVE`, `CHORUS`, `OCTAVER` y `WAH PEDAL` (`CC1`/`CC11`).
- **Teclado interactivo de 2 octavas** sensible a velocidad vertical, con glissando y soporte MIDI externo.

### 5. Cabina de Micrófono & Auto-Talkover (Pestaña `MIC`)
- `ON AIR · MIC`, **`AUTO TALKOVER`** con detección real de voz y hold suave (o ducking manual en Master FX sin bus auxiliar), `MODO: SLOT MIC FX`, indicador de estado `DUCK`, 5 modos vocales en pills directos (`CLEAN`, `RADIO`, `CLUB ECHO`, `STADIUM VERB`, `ROBOT RING`), compresor, noise gate, EQ vocal y VU dedicado.

---

## Compilar e Instalar en Virtual DJ (Bottles en Linux)

1. Sube los cambios a GitHub → pestaña **Actions** → **Build ARDESY61 Master FX**.
2. Descarga el artifact **`ARDESY61-Master-FX-Windows-x64-VST3`**.
3. Instálalo en tu botella de Virtual DJ:
   ```bash
   chmod +x scripts/install-bottles-vst3.sh
   ./scripts/install-bottles-vst3.sh ~/Downloads/"ARDESY61 Master FX.vst3" NombreDeTuBotella
   ```
4. En Virtual DJ → **Efectos** → selecciona **`ARDESY61 Master FX`**.

---

## Modo Studio & Editor en Audacity (Stems por Instrumento Sin Límite + Micro + FX)

Puedes convertir **Audacity** en tu estudio local gratuito (sin límites ni suscripciones):

1. **Instala `ARDESY61 Master FX` nativo en Linux para Audacity (`~/.vst3`)**:
   ```bash
   ./scripts/install-linux-vst3.sh
   ```
   En Audacity: **Efectos → Administrador de plugins → Volver a explorar → Activar `ARDESY61 Master FX`**.
2. **Separa cualquier canción por instrumento sin límite y ábrela directo en Audacity**:
   ```bash
   ./scripts/ardesy-studio-stems.sh
   ```
   - Elige tu canción (o un `.vdjstems` de Virtual DJ) y el modo: **6 Instrumentos** (`Voz`, `Batería`, `Bajo`, `Guitarra`, `Piano`, `Otros`), **4 Stems HD** o **2 Stems Karaoke**.
   - Se abre automáticamente en Audacity con todas las pistas sincronizadas.
3. **Graba tu voz/micrófono y aplica efectos por pista en tiempo real**:
   - Crea una pista nueva para tu micrófono, haz clic en **Efectos → Añadir efecto → `ARDESY61 Master FX`**, abre la pestaña **`MIC`** y activa **`ON AIR - MIC` + `MODO: SLOT MIC FX`** (Compresor, Gate, EQ vocal, Radio, Club Echo, Stadium Verb, Robot).
   - Aplica instancias independientes de `ARDESY61 Master FX` a cada instrumento separado (ej. Echo solo en la voz o Filter/Bitcrush solo en la batería).

