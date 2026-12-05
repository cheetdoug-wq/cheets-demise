#!/usr/bin/env python3
"""Checks saved Cheet's Demise clips outside the game.

For each .mp4: it must open in ffprobe, contain an H.264 video stream and an AAC audio stream, last > 0.5 s,
have audible sound (not digital silence), and its filename lens tag (_45deg/_70deg/_95deg) must be one of the
game's horizontal-FOV presets. Works on desktop-harness output or on clips pulled from the Quest with
  adb pull "/sdcard/Movies/Cheets Demise" ./quest_clips
Usage: verify_clip.py <file-or-folder> [...]
"""
import json, re, subprocess, sys, pathlib

PRESETS = {45, 70, 95}

def probe(p):
    out = subprocess.run(["ffprobe", "-v", "error", "-show_streams", "-show_format", "-of", "json", str(p)], capture_output=True, text=True)
    if out.returncode != 0: return None
    return json.loads(out.stdout)

def loudness(p):
    out = subprocess.run(["ffmpeg", "-hide_banner", "-i", str(p), "-vn", "-af", "volumedetect", "-f", "null", "-"], capture_output=True, text=True)
    m = re.search(r"max_volume: (-?[\d.]+|-inf) dB", out.stderr)
    return float(m.group(1)) if m and m.group(1) != "-inf" else -999.0

def check(p):
    fails = []
    info = probe(p)
    if not info: return [f"does not open"]
    v = [s for s in info["streams"] if s["codec_type"] == "video"]; a = [s for s in info["streams"] if s["codec_type"] == "audio"]
    if not v or v[0]["codec_name"] != "h264": fails.append("no H.264 video stream")
    if not a or a[0]["codec_name"] != "aac": fails.append("no AAC audio stream")
    dur = float(info["format"].get("duration", 0))
    if dur < 0.5: fails.append(f"too short ({dur:.2f}s)")
    peak = loudness(p) if a else -999
    if peak < -50: fails.append(f"silent audio (peak {peak} dB)")
    m = re.search(r"_(\d+)deg", p.name)
    if not m or int(m.group(1)) not in PRESETS: fails.append("filename has no valid lens tag")
    if v: print(f"  {p.name}: {v[0]['width']}x{v[0]['height']} {v[0].get('r_frame_rate')} fps, {dur:.1f}s, audio peak {peak} dB, lens {m.group(1) if m else '?'} deg HFOV")
    return fails

def main():
    files = []
    for arg in sys.argv[1:]:
        q = pathlib.Path(arg); files += sorted(q.glob("*.mp4")) if q.is_dir() else [q]
    if not files: print("no clips found"); return 2
    bad = 0
    for f in files:
        fl = check(f)
        if fl: bad += 1; print(f"FAIL {f.name}: " + "; ".join(fl))
        else: print(f"PASS {f.name}")
    print(f"{len(files) - bad}/{len(files)} clips OK"); return 1 if bad else 0

if __name__ == "__main__": sys.exit(main())
