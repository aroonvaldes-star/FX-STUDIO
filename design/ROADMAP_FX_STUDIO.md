# FX STUDIO (Linux Standalone) — Roadmap

1. **Audio y Pre-escucha (Cue):** PipeWire / JACK / ALSA, selección de dispositivo, latencia y salida separada Master + Audífonos (Cue).
2. **DSP real y VST3 externos:** 27 efectos (incluidos `BFX-*`, `Slicer`, `FX Seq`) en C++/JUCE + escaneo y carga de VST3 externos.
3. **MIDI Learn y atajos:** Mapeo MIDI para controladoras DJ y atajos de teclado (incluyendo Sampler 8×8 y pad numérico).
4. **Grabación real:** `Rec Sample` directo a pad del Sampler 8×8 y `Rec Master` a WAV/FLAC.
5. **Biblioteca y Stems:** Escaneo de carpetas locales, detección de BPM/tono (Camelot) y separación de Stems en segundo plano.
6. **Presets (.json):** Guardar/cargar orden de los 9 efectos por deck (`Importar orden FX`) y bancos del Sampler.
