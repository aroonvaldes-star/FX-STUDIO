#!/usr/bin/env python3
"""
Genera una biblioteca real de samples acústicos WAV (44.1 kHz / 16-bit estéreo)
usando FluidSynth + FluidR3_GM.sf2 (0% metálico / 0% robotizado).
"""
import json
import struct
import subprocess
import tempfile
from pathlib import Path

SF2_CANDIDATES = [
    "/usr/share/soundfonts/FluidR3_GM.sf2",
    "/usr/share/sounds/sf2/default.sf2",
    "/usr/share/soundfonts/default.sf2",
]

# (archivo, nombre visible, GM program 0..127, midi_note, dur_ticks)
INSTRUMENTS = [
    ("marimba",            "Marimba",         12, 60, 960),
    ("piano_clasico",      "Piano Clásico",    0, 60, 1200),
    ("piano_ep",           "Piano EP",         4, 60, 1200),
    ("xilofono",           "Xilófono",        13, 60, 720),
    ("campana",            "Campana",         14, 60, 1440),
    ("organo",             "Órgano",          19, 60, 1200),
    ("acordeon",           "Acordeón",        21, 60, 1080),
    ("guitarra_acustica",  "Guitarra Acúst",  24, 60, 1200),
    ("guitarra_electrica", "Guitarra Eléc",   27, 60, 1200),
    ("bajo_acustico",      "Bajo Acústico",   32, 36, 1080),
    ("sub_bass",           "Sub Bass",        38, 36, 1080),
    ("violin",             "Violín",          40, 60, 1200),
    ("violonchelo",        "Violonchelo",     42, 48, 1200),
    ("arpa",               "Arpa",            46, 60, 1440),
    ("strings",            "Strings",         48, 60, 1440),
    ("trompeta",           "Trompeta",        56, 60, 1080),
    ("brass",              "Brass",           61, 60, 1080),
    ("saxofon",            "Saxofón",         65, 60, 1080),
    ("flauta",             "Flauta",          73, 60, 1080),
    ("lead",               "Lead Saw",        81, 60, 960),
    ("pad",                "Synth Pad",       89, 60, 1440),
    ("kalimba",            "Kalimba",        108, 60, 960),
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
    # Tempo 120 BPM (500000 us/quarter)
    events = bytearray()
    events += b"\x00\xFF\x51\x03" + struct.pack(">I", 500000)[1:]
    events += b"\x00" + bytes([0xC0, program & 0x7F])  # Program Change CH 1
    events += b"\x00" + bytes([0x90, note & 0x7F, 110])  # Note ON
    events += vlq(dur_ticks) + bytes([0x80, note & 0x7F, 0])  # Note OFF
    events += vlq(480) + b"\xFF\x2F\x00"  # End of track

    header = b"MThd" + struct.pack(">IHHH", 6, 0, 1, tpq)
    track = b"MTrk" + struct.pack(">I", len(events)) + bytes(events)
    path.write_bytes(header + track)


def main() -> int:
    sf2 = next((p for p in SF2_CANDIDATES if Path(p).is_file()), None)
    if not sf2:
        print("ERROR: No se encontró un SoundFont (.sf2).")
        return 1

    out_dir = Path(__file__).resolve().parent.parent / "samples"
    out_dir.mkdir(parents=True, exist_ok=True)
    manifest = []

    print(f"Usando SoundFont real: {sf2}")
    print(f"Carpeta de salida: {out_dir}")

    with tempfile.TemporaryDirectory() as tmp:
        tmp_path = Path(tmp)
        for slug, label, prog, note, dur in INSTRUMENTS:
            mid_file = tmp_path / f"{slug}.mid"
            wav_file = out_dir / f"{slug}.wav"
            write_single_note_midi(mid_file, prog, note, dur)
            cmd = [
                "fluidsynth", "-ni", "-q",
                "-r", "44100",
                "-g", "1.0",
                "-F", str(wav_file),
                sf2,
                str(mid_file),
            ]
            subprocess.run(cmd, check=True)
            size_kb = wav_file.stat().st_size // 1024
            print(f"  OK  {wav_file.name:<24} {label:<16} ({size_kb} KB)")
            manifest.append({
                "id": slug,
                "name": label,
                "file": f"samples/{slug}.wav",
                "program": prog,
                "baseMidi": note,
            })

    (out_dir / "manifest.json").write_text(
        json.dumps({"soundfont": sf2, "count": len(manifest), "instruments": manifest}, indent=2, ensure_ascii=False),
        encoding="utf-8",
    )
    print(f"\nBiblioteca lista: {len(manifest)} archivos WAV reales + manifest.json")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
