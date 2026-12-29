#!/usr/bin/env python3
"""
Genera la biblioteca MULTI-SAMPLE HD de los 24 instrumentos de FX Studio
usando FluidSynth + MuseScore_General_HQ.sf2 (grabaciones acústicas de estudio sin compresión)
+ recorte preciso de silencio inicial (latencia 0 ms), normalización de estudio y codificación
estéreo MP3 192 kbps (44.1 kHz) en samples/hq/.
"""
from __future__ import annotations

import json
import struct
import subprocess
import tempfile
from pathlib import Path

SF2_CANDIDATES = [
    ("MuseScore General Full HQ (467 MB Lossless)", "/usr/share/sounds/sf2/MuseScore_General_Full.sf2"),
    ("MuseScore General HQ (Lossless)",             "/usr/share/sounds/sf2/MuseScore_General_HQ.sf2"),
    ("MuseScore General",                           "/usr/share/sounds/sf2/MuseScore_General.sf2"),
    ("MuseScore General SF3",                       "/usr/share/sounds/sf3/MuseScore_General.sf3"),
    ("FluidR3 GM",                                  "/usr/share/sounds/sf2/FluidR3_GM.sf2"),
    ("FluidR3 GM",                                  "/usr/share/soundfonts/FluidR3_GM.sf2"),
    ("TimGM6mb",                                    "/usr/share/sounds/sf2/TimGM6mb.sf2"),
]

# (id_ui, nombre, aliases, gm_program, zones_midi, dur_ticks, release_sec, is_perc, gain)
INSTRUMENTS = [
    ("marimba",  "Marimba",         ["marimba"],            12, [48, 60, 72, 84],     960, 0.26, True,  1.10),
    ("piano",    "Piano Clásico",   ["piano_clasico"],       0, [36, 48, 60, 72, 84], 1440, 0.40, True, 1.05),
    ("epiano",   "Piano EP",        ["piano_ep"],            4, [36, 48, 60, 72],     1440, 0.35, True, 1.05),
    ("pad",      "Synth Pad",       ["pad"],                89, [48, 60, 72],         1680, 0.55, False, 0.95),
    ("lead",     "Lead Saw",        ["lead"],               81, [48, 60, 72],         1200, 0.20, False, 0.95),
    ("pluck",    "Pluck EDM",       ["pluck"],              45, [48, 60, 72],          840, 0.22, True,  1.10),
    ("sub",      "Sub Bass",        ["sub_bass"],           38, [24, 36, 48],         1200, 0.22, False, 1.15),
    ("acid",     "Acid 303",        ["acid"],               39, [36, 48, 60],         1080, 0.18, False, 1.05),
    ("organ",    "Órgano",          ["organo"],             19, [36, 48, 60, 72],     1440, 0.25, False, 0.95),
    ("bell",     "Campana",         ["campana"],            14, [48, 60, 72],         1680, 0.55, True,  1.00),
    ("strings",  "Strings",         ["strings"],            48, [36, 48, 60, 72],     1680, 0.50, False, 0.95),
    ("brass",    "Brass",           ["brass"],              61, [36, 48, 60, 72],     1320, 0.25, False, 0.95),
    ("sax",      "Saxofón",         ["saxofon"],            65, [48, 60, 72],         1320, 0.24, False, 1.05),
    ("trumpet",  "Trompeta",        ["trompeta"],           56, [52, 64, 76],         1320, 0.22, False, 1.00),
    ("flute",    "Flauta",          ["flauta"],             73, [60, 72, 84],         1320, 0.26, False, 1.05),
    ("violin",   "Violín",          ["violin"],             40, [55, 67, 79],         1440, 0.34, False, 1.05),
    ("cello",    "Violonchelo",     ["violonchelo"],        42, [36, 48, 60],         1440, 0.36, False, 1.05),
    ("acoustic", "Guitarra Acúst",  ["guitarra_acustica"],  24, [40, 52, 64, 76],     1320, 0.32, True,  1.10),
    ("eguitar",  "Guitarra Eléc",   ["guitarra_electrica"], 27, [40, 52, 64, 76],     1320, 0.28, True,  1.05),
    ("harp",     "Arpa",            ["arpa"],               46, [36, 48, 60, 72],     1560, 0.45, True,  1.10),
    ("accord",   "Acordeón",        ["acordeon"],           21, [48, 60, 72],         1320, 0.22, False, 1.00),
    ("xylo",     "Xilófono",        ["xilofono"],           13, [60, 72, 84],          720, 0.18, True,  1.10),
    ("kalimba",  "Kalimba",         ["kalimba"],           108, [48, 60, 72],         1080, 0.32, True,  1.12),
    ("chip",     "Chiptune",        ["chip"],               80, [48, 60, 72],         1080, 0.14, False, 0.90),
    ("bajo_acustico", "Bajo Acústico", ["abass"],           32, [28, 40, 52],         1200, 0.28, True,  1.15),
]


def vlq(n: int) -> bytes:
    buf = [n & 0x7F]
    n >>= 7
    while n:
        buf.append((n & 0x7F) | 0x80)
        n >>= 7
    return bytes(reversed(buf))


def write_single_note_midi(path: Path, program: int, note: int, dur_ticks: int) -> None:
    tpq = 480
    events = bytearray()
    events += b"\x00\xFF\x51\x03" + struct.pack(">I", 500000)[1:]  # 120 BPM
    events += b"\x00" + bytes([0xC0, program & 0x7F])              # Program Change
    events += b"\x00" + bytes([0xB0, 7, 127])                      # Channel Vol max
    events += b"\x00" + bytes([0xB0, 91, 18])                      # Reverb sutil de sala natural
    events += b"\x00" + bytes([0x90, note & 0x7F, 112])            # Note ON expresivo
    events += vlq(dur_ticks) + bytes([0x80, note & 0x7F, 0])       # Note OFF
    events += vlq(600) + b"\xFF\x2F\x00"                           # Cola natural + End
    header = b"MThd" + struct.pack(">IHHH", 6, 0, 1, tpq)
    track = b"MTrk" + struct.pack(">I", len(events)) + bytes(events)
    path.write_bytes(header + track)


def main() -> int:
    chosen = next(((name, p) for name, p in SF2_CANDIDATES if Path(p).is_file()), None)
    if not chosen:
        print("ERROR: No se encontró ningún SoundFont (.sf2/.sf3).")
        return 1
    sf_name, sf_path = chosen

    out_root = Path(__file__).resolve().parent.parent / "samples"
    hq_dir = out_root / "hq"
    hq_dir.mkdir(parents=True, exist_ok=True)
    manifest = []

    print(f"SoundFont HD seleccionado: {sf_name} ({sf_path})")
    print(f"Generando multi-samples en: {hq_dir}")

    total_files = 0
    total_bytes = 0

    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        for inst_id, label, aliases, prog, zones_midi, dur_ticks, rel_sec, is_perc, gain in INSTRUMENTS:
            zone_entries = []
            for note in zones_midi:
                mid_file = tmp_path / f"{inst_id}_{note}.mid"
                raw_wav = tmp_path / f"{inst_id}_{note}.wav"
                mp3_file = hq_dir / f"{inst_id}_{note}.mp3"

                write_single_note_midi(mid_file, prog, note, dur_ticks)
                subprocess.run(
                    [
                        "fluidsynth", "-ni", "-q",
                        "-r", "44100",
                        "-g", "0.9",
                        "-o", "synth.reverb.active=1",
                        "-o", "synth.reverb.room-size=0.45",
                        "-o", "synth.reverb.level=0.25",
                        "-o", "synth.chorus.active=0",
                        "-F", str(raw_wav),
                        sf_path,
                        str(mid_file),
                    ],
                    check=True,
                )

                # Recortar silencio inicial exacto (latencia 0 ms), recortar cola silenciosa y normalizar picos
                subprocess.run(
                    [
                        "ffmpeg", "-y", "-loglevel", "error",
                        "-i", str(raw_wav),
                        "-af", (
                            "silenceremove=start_periods=1:start_silence=0.002:start_threshold=-55dB,"
                            "areverse,silenceremove=start_periods=1:start_silence=0.05:start_threshold=-58dB,areverse,"
                            "alimiter=limit=0.95"
                        ),
                        "-ac", "2", "-ar", "44100",
                        "-codec:a", "libmp3lame", "-b:a", "192k",
                        str(mp3_file),
                    ],
                    check=True,
                )
                sz = mp3_file.stat().st_size
                total_files += 1
                total_bytes += sz
                zone_entries.append({
                    "midi": note,
                    "file": f"samples/hq/{mp3_file.name}",
                })

            print(f"  ✓ {label:<16} ({inst_id:<14}) -> {len(zone_entries)} zonas HD ({zones_midi})")
            manifest.append({
                "id": inst_id,
                "name": label,
                "aliases": aliases,
                "program": prog,
                "release": rel_sec,
                "isPerc": is_perc,
                "gain": gain,
                "baseMidi": zones_midi[len(zones_midi) // 2],
                "file": zone_entries[len(zone_entries) // 2]["file"],
                "zones": zone_entries,
            })

    (out_root / "manifest.json").write_text(
        json.dumps(
            {
                "soundfont": sf_path,
                "soundfontName": sf_name,
                "multiSample": True,
                "count": len(manifest),
                "totalZones": total_files,
                "instruments": manifest,
            },
            indent=2,
            ensure_ascii=False,
        ) + "\n",
        encoding="utf-8",
    )
    print(f"\nBiblioteca HD lista: {len(manifest)} instrumentos, {total_files} zonas multi-sample ({total_bytes / (1024 * 1024):.2f} MB)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
