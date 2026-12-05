#!/usr/bin/env python3
"""Generate the offline NPC voice clips from app/src/main/assets/data/dialogue.txt.

Voices (both public domain, Piper / LibriVox-trained):
  mechanic -> en_US-kristin-medium   guard -> en_US-norman-medium
Run tools/fetch_voices.sh first. Output: app/src/main/assets/voice/<id>.wav (16-bit mono)."""
import os, sys, wave, subprocess, tempfile
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DLG = os.path.join(ROOT, "app/src/main/assets/data/dialogue.txt")
OUT = os.path.join(ROOT, "app/src/main/assets/voice")
VOICES = {
    "mechanic": ("en_US-kristin-medium.onnx", 1.06, 0.97),  # model, length scale (slower=dry), pitch factor
    "guard": ("en_US-norman-medium.onnx", 0.98, 1.0),
}

def synth(model, text, length_scale):
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as t:
        path = t.name
    subprocess.run([sys.executable, "-m", "piper", "-m", os.path.join(ROOT, "tools/voices", model),
                    "--length-scale", str(length_scale), "--sentence-silence", "0.15", "-f", path],
                   input=text.encode(), check=True, capture_output=True)
    with wave.open(path) as w:
        sr = w.getframerate(); data = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float32)
    os.unlink(path)
    return sr, data

def main():
    os.makedirs(OUT, exist_ok=True)
    only = set(sys.argv[1:])
    n = 0
    for line in open(DLG, encoding="utf-8"):
        line = line.strip()
        if not line or line.startswith("#"): continue
        cid, spk, intent, cond, act, text = [p.strip() for p in line.split("|", 5)]
        if only and cid not in only: continue
        dst = os.path.join(OUT, cid + ".wav")
        if os.path.exists(dst) and not only: continue
        model, ls, pitch = VOICES[spk]
        sr, x = synth(model, text, ls)
        if pitch != 1.0:  # gentle pitch shift by resampling (also changes speed slightly, compensated by ls)
            idx = np.arange(0, len(x), pitch); x = np.interp(idx, np.arange(len(x)), x)
        # trim silence, short fades, normalise to -3 dBFS peak
        nz = np.where(np.abs(x) > 200)[0]
        if len(nz): x = x[max(0, nz[0] - int(0.02 * sr)): nz[-1] + int(0.08 * sr)]
        f = int(0.01 * sr); x[:f] *= np.linspace(0, 1, f); x[-f:] *= np.linspace(1, 0, f)
        x = x / (np.max(np.abs(x)) + 1e-6) * 23000
        with wave.open(dst, "wb") as w:
            w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr); w.writeframes(x.astype(np.int16).tobytes())
        n += 1
    print("generated", n, "clips into", OUT)

if __name__ == "__main__":
    main()
