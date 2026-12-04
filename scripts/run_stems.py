#!/usr/bin/env python3
"""
ARDESY61 Studio Stem Separator (soundfile + ffmpeg I/O — inmune a bugs de torchaudio/torchcodec/lameenc).
Separa cualquier archivo de audio/video en 6 instrumentos (htdemucs_6s), 4 stems (htdemucs_ft) o 2 stems.
"""
import os
import sys
import tempfile
import subprocess
from pathlib import Path

import numpy as np
import soundfile as sf
import torch
from demucs.pretrained import get_model
from demucs.apply import apply_model


def decode_to_wav(input_path: Path, tmp_wav: Path, target_sr: int = 44100) -> None:
    cmd = [
        "ffmpeg", "-y", "-v", "error",
        "-i", str(input_path),
        "-vn", "-ac", "2", "-ar", str(target_sr),
        "-c:a", "pcm_f32le",
        str(tmp_wav),
    ]
    subprocess.run(cmd, check=True)


def main() -> int:
    if len(sys.argv) < 4:
        print("Uso: run_stems.py <archivo_audio> <modelo: htdemucs_6s|htdemucs_ft|htdemucs> <carpeta_salida> [two_stems]")
        return 1

    input_path = Path(sys.argv[1]).expanduser().resolve()
    model_name = sys.argv[2]
    out_dir = Path(sys.argv[3]).expanduser().resolve()
    two_stems = len(sys.argv) > 4 and sys.argv[4] == "vocals"

    out_dir.mkdir(parents=True, exist_ok=True)
    device = "cuda" if torch.cuda.is_available() else "cpu"
    print(f"[ARDESY61 Studio] Cargando modelo '{model_name}' en {device.upper()}...")
    model = get_model(model_name)
    model.to(device)
    model.eval()
    sr = getattr(model, "samplerate", 44100)

    with tempfile.TemporaryDirectory() as tmpdir:
        tmp_wav = Path(tmpdir) / "input.wav"
        print(f"[ARDESY61 Studio] Decodificando '{input_path.name}' con FFmpeg...")
        decode_to_wav(input_path, tmp_wav, sr)
        audio_np, file_sr = sf.read(str(tmp_wav), dtype="float32", always_2d=True)

    # Shape: (1, channels=2, samples)
    wav = torch.from_numpy(audio_np.T).unsqueeze(0)
    ref = wav.mean(dim=1)
    mean = ref.mean(dim=-1, keepdim=True)
    std = ref.std(dim=-1, keepdim=True).clamp_min(1e-8)
    wav_norm = (wav - mean[:, None, :]) / std[:, None, :]

    print(f"[ARDESY61 Studio] Separando instrumentos ({', '.join(model.sources)})...")
    with torch.no_grad():
        sources = apply_model(
            model,
            wav_norm.to(device),
            shifts=1,
            split=True,
            overlap=0.25,
            progress=True,
            device=device,
        )[0].cpu()

    sources = sources * std[0].view(1, 1, 1) + mean[0].view(1, 1, 1)
    source_names = list(model.sources)

    if two_stems and "vocals" in source_names:
        v_idx = source_names.index("vocals")
        vocals = sources[v_idx].numpy().T
        no_vocals = sum(sources[i] for i in range(len(source_names)) if i != v_idx).numpy().T
        sf.write(str(out_dir / "01_vocals.wav"), np.clip(vocals, -1.0, 1.0), file_sr, subtype="PCM_24")
        sf.write(str(out_dir / "02_instrumental.wav"), np.clip(no_vocals, -1.0, 1.0), file_sr, subtype="PCM_24")
        print(f"[ARDESY61 Studio] Guardado: 01_vocals.wav, 02_instrumental.wav en {out_dir}")
    else:
        for idx, name in enumerate(source_names, start=1):
            stem = np.clip(sources[idx - 1].numpy().T, -1.0, 1.0)
            fname = f"{idx:02d}_{name}.wav"
            sf.write(str(out_dir / fname), stem, file_sr, subtype="PCM_24")
            print(f"  -> {fname}")

    print(f"[ARDESY61 Studio] Listo! Pistas en: {out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
