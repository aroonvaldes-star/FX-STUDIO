#!/usr/bin/env python3
"""
ARDESY61 Studio Stem Separator (soundfile + ffmpeg I/O — inmune a bugs de torchaudio/torchcodec/lameenc).
Separa cualquier archivo de audio/video en 5 stems DJ (VOZ, INST, BASS, KICK, HAT), 4 stems, 6 instrumentos o 2 stems.
"""
import os
import sys
import tempfile
import subprocess
from pathlib import Path

os.environ.setdefault("PYTORCH_CUDA_ALLOC_CONF", "expandable_segments:True")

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


def load_demucs_model_resilient(model_name: str):
    """Carga el modelo de Demucs incluso sin Internet si los pesos ya están en caché local (HuggingFace o Torch Hub)."""
    try:
        return get_model(model_name)
    except Exception as first_exc:
        prev_offline = os.environ.get("HF_HUB_OFFLINE")
        os.environ["HF_HUB_OFFLINE"] = "1"
        try:
            return get_model(model_name)
        except Exception:
            raise first_exc
        finally:
            if prev_offline is None:
                os.environ.pop("HF_HUB_OFFLINE", None)
            else:
                os.environ["HF_HUB_OFFLINE"] = prev_offline


def split_drums_kick_hat(drums: np.ndarray, sr: int, cutoff_hz: float = 200.0, width_hz: float = 40.0):
    """Separa el stem de batería en KICK (grave <= cutoff) y HAT (agudo/percusión > cutoff) con cruce suave en fase lineal."""
    n_samples, n_ch = drums.shape
    freqs = np.fft.rfftfreq(n_samples, d=1.0 / float(sr))
    low_edge = max(20.0, cutoff_hz - width_hz / 2.0)
    high_edge = cutoff_hz + width_hz / 2.0
    # Máscara coseno alzado: 1.0 en graves (KICK) -> 0.0 en agudos (HAT)
    t = np.clip((freqs - low_edge) / (high_edge - low_edge), 0.0, 1.0)
    lp_mask = 0.5 * (1.0 + np.cos(np.pi * t))
    hp_mask = 1.0 - lp_mask

    kick = np.empty_like(drums, dtype=np.float32)
    hat = np.empty_like(drums, dtype=np.float32)
    for ch in range(n_ch):
        spec = np.fft.rfft(drums[:, ch].astype(np.float64))
        kick[:, ch] = np.fft.irfft(spec * lp_mask, n=n_samples).astype(np.float32)
        hat[:, ch] = np.fft.irfft(spec * hp_mask, n=n_samples).astype(np.float32)
    return kick, hat


def main() -> int:
    if len(sys.argv) < 4:
        print("Uso: run_stems.py <archivo_audio> <modelo: htdemucs_6s|htdemucs_ft|htdemucs> <carpeta_salida> [vocals|4stems|5stems]")
        return 1

    input_path = Path(sys.argv[1]).expanduser().resolve()
    model_name = sys.argv[2]
    out_dir = Path(sys.argv[3]).expanduser().resolve()
    mode = sys.argv[4].lower() if len(sys.argv) > 4 else ""
    two_stems = mode in ("vocals", "2stems")
    four_stems = mode == "4stems"
    five_stems = mode in ("5stems", "kickhat", "panel5")

    out_dir.mkdir(parents=True, exist_ok=True)
    device = "cpu"
    segment = None
    shifts = 1
    overlap = 0.5
    if torch.cuda.is_available():
        try:
            free_bytes, total_bytes = torch.cuda.mem_get_info()
            free_mib = free_bytes // (1024 * 1024)
            total_mib = total_bytes // (1024 * 1024)
            print(f"[ARDESY61 Studio] VRAM libre: {free_mib} MiB / {total_mib} MiB")
            if free_mib >= 1500:
                device = "cuda"
                if free_mib < 3500:
                    segment = 7
                    shifts = 1
                else:
                    shifts = 2
            else:
                print("[ARDESY61 Studio] Poca VRAM libre (<1500 MiB); usando CPU para evitar OOM.")
        except Exception:
            device = "cuda"
            segment = 7

    print(f"[ARDESY61 Studio] Cargando modelo '{model_name}' en {device.upper()}...")
    model = load_demucs_model_resilient(model_name)
    model.to(device)
    model.eval()
    sr = getattr(model, "samplerate", 44100)

    with tempfile.TemporaryDirectory() as tmpdir:
        tmp_wav = Path(tmpdir) / "input.wav"
        print(f"[ARDESY61 Studio] Decodificando '{input_path.name}' con FFmpeg...")
        decode_to_wav(input_path, tmp_wav, sr)
        audio_np, file_sr = sf.read(str(tmp_wav), dtype="float32", always_2d=True)

    # Shape: (1, channels=2, samples) — se mantiene en CPU para no saturar VRAM
    wav = torch.from_numpy(audio_np.T).unsqueeze(0)
    ref = wav.mean(dim=1)
    mean = ref.mean(dim=-1, keepdim=True)
    std = ref.std(dim=-1, keepdim=True).clamp_min(1e-8)
    wav_norm = (wav - mean[:, None, :]) / std[:, None, :]

    print(f"[ARDESY61 Studio] Separando instrumentos ({', '.join(model.sources)}) [shifts={shifts}, overlap={overlap}, segment={segment or 'auto'}]...")

    def _run_apply(dev: str, seg, sh: int):
        kwargs = {
            "shifts": sh,
            "split": True,
            "overlap": overlap,
            "progress": True,
            "device": dev,
        }
        if seg is not None:
            kwargs["segment"] = seg
        with torch.no_grad():
            return apply_model(model, wav_norm, **kwargs)[0].cpu()

    try:
        sources = _run_apply(device, segment, shifts)
    except RuntimeError as exc:
        if device == "cuda" and "out of memory" in str(exc).lower():
            print("[ARDESY61 Studio] Sin VRAM suficiente en CUDA; reintentando en CPU...")
            torch.cuda.empty_cache()
            device = "cpu"
            model.to(device)
            sources = _run_apply("cpu", None, 1)
        else:
            raise
    finally:
        if torch.cuda.is_available():
            torch.cuda.empty_cache()

    sources = sources * std[0].view(1, 1, 1) + mean[0].view(1, 1, 1)
    source_names = list(model.sources)

    if two_stems and "vocals" in source_names:
        v_idx = source_names.index("vocals")
        vocals = sources[v_idx].numpy().T
        no_vocals = sum(sources[i] for i in range(len(source_names)) if i != v_idx).numpy().T
        peak = max(float(np.abs(vocals).max()), float(np.abs(no_vocals).max()))
        if peak > 0.99:
            scale = 0.99 / peak
            vocals = vocals * scale
            no_vocals = no_vocals * scale
            print(f"[ARDESY61 Studio] Normalizando pico ({peak:.3f} -> 0.99) para evitar distorsion.")
        sf.write(str(out_dir / "01_vocals.wav"), np.clip(vocals, -1.0, 1.0), file_sr, subtype="PCM_24")
        sf.write(str(out_dir / "02_instrumental.wav"), np.clip(no_vocals, -1.0, 1.0), file_sr, subtype="PCM_24")
        print(f"[ARDESY61 Studio] Guardado: 01_vocals.wav, 02_instrumental.wav en {out_dir}")
    elif (five_stems or four_stems) and "drums" in source_names:
        peak = float(sources.abs().max())
        if peak > 0.99:
            sources = sources * (0.99 / peak)
            print(f"[ARDESY61 Studio] Normalizando pico global ({peak:.3f} -> 0.99) para evitar distorsion.")

        def _get(name: str):
            return sources[source_names.index(name)].numpy().T if name in source_names else np.zeros((sources.shape[-1], sources.shape[1]), dtype=np.float32)

        vocals = _get("vocals")
        bass = _get("bass")
        drums = _get("drums")
        # INST = suma de cualquier pista melódica/no vocal distinta de drums y bass (soporta htdemucs_6s: guitar+piano+other)
        inst = np.zeros_like(vocals, dtype=np.float32)
        for idx, name in enumerate(source_names):
            if name not in ("vocals", "drums", "bass"):
                inst += sources[idx].numpy().T
        kick, hat = split_drums_kick_hat(drums, file_sr, cutoff_hz=200.0, width_hz=40.0)

        outputs = [
            ("01_voz.wav", vocals),
            ("02_inst.wav", inst),
            ("03_bass.wav", bass),
            ("04_kick.wav", kick),
            ("05_hat.wav", hat),
            ("06_beat.wav", drums),
        ]
        for fname, arr in outputs:
            sf.write(str(out_dir / fname), np.clip(arr, -1.0, 1.0), file_sr, subtype="PCM_24")
            print(f"  -> {fname}")
        print(f"[ARDESY61 Studio] Stems listos (VOZ, INST, BASS, KICK, HAT, BEAT) en: {out_dir}")
    else:
        peak = float(sources.abs().max())
        if peak > 0.99:
            sources = sources * (0.99 / peak)
            print(f"[ARDESY61 Studio] Normalizando pico global ({peak:.3f} -> 0.99) para evitar distorsion.")
        for idx, name in enumerate(source_names, start=1):
            stem = np.clip(sources[idx - 1].numpy().T, -1.0, 1.0)
            fname = f"{idx:02d}_{name}.wav"
            sf.write(str(out_dir / fname), stem, file_sr, subtype="PCM_24")
            print(f"  -> {fname}")

    print(f"[ARDESY61 Studio] Listo! Pistas en: {out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
