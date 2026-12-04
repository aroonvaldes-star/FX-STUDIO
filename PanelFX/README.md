# PADMASTER — Consola Pro VirtualDJ (Sampler 8×8 AKAI Force + FX 4 Decks)

Este paquete integra en una sola consola para **VirtualDJ (Linux / Wine)**:

1. **🎹 Sampler 8×8 estilo AKAI Professional Force (64 Pads RGB)**:
   - **Modo Dual Inteligente (`⚡ DUAL`)**: Los pads enlazados a bancos reales de VirtualDJ (`Recordings.bank`, `PADMASTER.bank`) se disparan directamente en el motor nativo de VirtualDJ (saliendo por el Master y Grabación de VDJ), mientras que los sample packs `.zip` (`my sample pack.zip`), carpetas extra y el sintetizador AKAI Studio integrado suenan en el **Motor WebAudio de 64 Pads** sincronizado al BPM en vivo de VirtualDJ (`get_bpm`).
   - **Modo `🎛 VDJ`**: Los 64 pads envían exclusivamente comandos VDJScript (`sampler_pad`, `sampler_bank`, `sampler_loop`, `sampler_play_stutter`) a VirtualDJ.
   - **Modo `🔊 64-PAD`**: Los 64 pads suenan en el motor polifónico local con **Filtro LPF/HPF + Resonancia**, **Beat Echo**, **Space Reverb**, **Crossfader A/B**, **Trim Start/End** y **Pitch**.
   - **Columna derecha `LAUNCH 1–8` + `STOP ALL`**: Dispara filas completas de escenas o detiene todos los samples al instante (clic derecho en `LAUNCH` detiene solo esa fila).
   - **Columna izquierda AKAI (`LAUNCH`, `SELECT`, `EDIT`, `COPY`, `DELETE`, `MUTE`, `SOLO`, `CLIP STOP`)** + **Clic derecho** sobre cualquier pad para abrir el editor de samples y colores RGB.
   - **Drag & Drop directo**: Arrastra cualquier archivo `.wav`, `.mp3`, `.ogg`, `.opus` o `.flac` sobre cualquier pad — se decodifica al instante y se guarda automáticamente en `VirtualDJ/Sampler/PADMASTER.bank/`.
2. **🎛 Panel FX 4 Decks Pro**:
   - Stem FX por canal (`VOC`, `INST`, `BASS`, `BEAT`), Sound Color FX (12h), palancas Release FX, Master FX X/Y, EQ/Stems y 16 FX por Deck.
3. **⚡ Vista Combinada (Split)**:
   - Muestra el **Sampler 8×8 AKAI Force** y los **4 Decks FX** en la misma vista.

## Cómo iniciarlo

```bash
cd /run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ/PanelFX
./lanzar_panel.sh
```

Se abrirá automáticamente en `http://127.0.0.1:8765` (100 % offline, sin cuenta ni login gracias a `PanelFXBridge.dll` en el puerto `8088`).

## Archivos de configuración guardados automáticamente

- Plantilla de Efectos 4 Decks: `/run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ/panel_fx_4decks.json`
- Plantilla de 64 Pads y Escenas: `/run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ/padmaster_sampler.json`
- Banco nativo de tus samples subidos: `/run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ/Sampler/PADMASTER.bank/`
