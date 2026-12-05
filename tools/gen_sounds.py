#!/usr/bin/env python3
"""Procedurally synthesises every sound effect in Cheet's Demise (all original, no samples).
Output: app/src/main/assets/sfx/<name>.wav, 16-bit mono 48 kHz."""
import os, wave
import numpy as np

SR = 48000
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "app/src/main/assets/sfx")
rng = np.random.default_rng(1234)

def t(d): return np.arange(int(d * SR)) / SR
def env(n, a, d):  # attack, exponential decay (seconds)
    x = np.arange(n) / SR
    e = np.exp(-x / max(d, 1e-4))
    if a > 0: e *= np.clip(x / a, 0, 1)
    return e
def noise(n): return rng.standard_normal(n)
def lp(x, fc):  # one-pole low-pass
    a = np.exp(-2 * np.pi * fc / SR); y = np.empty_like(x); s = 0.0
    for i in range(len(x)): s = (1 - a) * x[i] + a * s; y[i] = s
    return y
def lp_fast(x, fc):
    a = np.exp(-2 * np.pi * fc / SR)
    from scipy.signal import lfilter  # optional speedup
    return lfilter([1 - a], [1, -a], x)
try:
    import scipy  # noqa
    lowpass = lp_fast
    from scipy.signal import lfilter, butter
    def bandpass(x, lo, hi):
        b, a = butter(2, [lo / (SR / 2), hi / (SR / 2)], "band"); return lfilter(b, a, x)
    def highpass(x, fc):
        b, a = butter(2, fc / (SR / 2), "high"); return lfilter(b, a, x)
except ImportError:
    lowpass = lp
    def bandpass(x, lo, hi): return lp(x - lp(x, lo), hi)
    def highpass(x, fc): return x - lp(x, fc)

def modes(d, freqs, decays, amps, n_amt=0.0):
    tt = t(d); y = np.zeros_like(tt)
    for f, dc, a in zip(freqs, decays, amps):
        y += a * np.sin(2 * np.pi * f * tt + rng.uniform(0, 6.28)) * np.exp(-tt / dc)
    if n_amt: y += n_amt * noise(len(tt)) * np.exp(-tt / 0.01)
    return y

def save(name, x, peak=0.85, loop=False):
    x = np.asarray(x, np.float64)
    if loop:  # crossfade tail into head for seamless loops
        f = int(0.25 * SR); x[:f] = x[:f] * np.linspace(0, 1, f) + x[-f:] * np.linspace(1, 0, f); x = x[:-f]
    else:
        f = min(64, len(x) // 4); x[-f:] *= np.linspace(1, 0, f)
    m = np.max(np.abs(x)) + 1e-9; x = x / m * peak
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype(np.int16).tobytes())

def drops(d, rate, f_lo, f_hi, decay, bed, bed_fc):
    n = int(d * SR); y = lowpass(noise(n), bed_fc) * bed
    for _ in range(int(d * rate)):
        p = rng.integers(0, n - 4000); f = rng.uniform(f_lo, f_hi); dc = decay * rng.uniform(0.5, 1.5)
        k = np.arange(3000) / SR
        y[p:p + 3000] += rng.uniform(0.2, 1.0) * np.sin(2 * np.pi * f * k * (1 + 0.6 * k)) * np.exp(-k / dc)
    return y

def main():
    os.makedirs(OUT, exist_ok=True)
    # --- ambience loops ---
    save("rain_glass", drops(8, 140, 1800, 5200, 0.004, 0.25, 2500), 0.6, loop=True)
    save("rain_metal", drops(8, 220, 700, 2600, 0.03, 0.5, 4000) + 0.3 * bandpass(noise(8 * SR), 300, 1200), 0.7, loop=True)
    save("rain_outdoor", lowpass(noise(8 * SR), 6000) * 0.6 + drops(8, 260, 1200, 6000, 0.002, 0.0, 1000), 0.6, loop=True)
    tt = t(6)
    hum = sum(a * np.sin(2 * np.pi * f * tt) for f, a in [(60, 1), (120, .6), (180, .3), (240, .15)])
    save("vending_hum", hum + 0.15 * lowpass(noise(len(tt)), 800) * (1 + 0.3 * np.sin(2 * np.pi * 1.3 * tt)), 0.5, loop=True)
    buzz = np.sign(np.sin(2 * np.pi * 120 * tt)) * 0.3 + 0.2 * np.sin(2 * np.pi * 240 * tt)
    crackle = (rng.random(len(tt)) > 0.9993) * noise(len(tt)) * 3
    save("neon_buzz", lowpass(buzz, 1800) + lowpass(crackle, 3000), 0.4, loop=True)
    save("radio_static", bandpass(noise(6 * SR), 400, 3500) * (0.6 + 0.4 * np.sin(2 * np.pi * 0.37 * t(6))), 0.4, loop=True)
    # --- impacts (material specific) ---
    for i, base in enumerate([420, 510]):
        save(f"impact_metal_{i}", modes(1.2, [base, base * 2.76, base * 5.4, base * 8.9], [.5, .3, .15, .07], [1, .6, .4, .2], 0.6))
    save("dent_metal", modes(0.8, [180, 470, 1290], [.25, .12, .06], [1, .7, .4], 1.2) + 0.5 * lowpass(noise(int(.15 * SR)), 2500).tolist() + [0] * 0 if False else
         np.concatenate([modes(0.8, [180, 470, 1290], [.25, .12, .06], [1, .7, .4], 1.2)]))
    save("impact_wood", modes(0.35, [210, 560, 1150], [.06, .03, .015], [1, .5, .3], 0.8))
    save("impact_ceramic", modes(0.45, [1850, 3900, 6100], [.12, .06, .03], [1, .5, .3], 0.3))
    save("impact_soft", lowpass(noise(int(.25 * SR)), 400) * env(int(.25 * SR), 0.004, 0.05))
    save("impact_concrete", lowpass(noise(int(.3 * SR)), 1500) * env(int(.3 * SR), 0, 0.03) + modes(.3, [95], [.05], [.6]))
    save("impact_plastic", modes(0.25, [780, 1630], [.03, .015], [1, .5], 0.9))
    save("impact_glass", modes(0.6, [2400, 4700, 7200], [.2, .1, .05], [1, .6, .4], 0.4))
    save("plate_ding", modes(1.5, [880, 2420, 4510], [.7, .35, .15], [1, .5, .3], 0.2))
    n = int(.5 * SR); crack = np.zeros(n)
    for k in range(9):
        p = rng.integers(0, n - 6000); crack[p:p + 6000] += modes(.125, [rng.uniform(200, 900)], [.02], [1], 1.5)[:6000]
    save("break_wood", crack + lowpass(noise(n), 900) * env(n, 0, 0.12))
    # --- camera & ui ---
    save("rec_start", np.concatenate([np.sin(2 * np.pi * 1320 * t(.06)), np.zeros(1200), np.sin(2 * np.pi * 1760 * t(.08))]) * 0.5)
    save("rec_stop", np.concatenate([np.sin(2 * np.pi * 1760 * t(.06)), np.zeros(1200), np.sin(2 * np.pi * 1100 * t(.09))]) * 0.5)
    save("photo_shutter", np.concatenate([modes(.03, [3000], [.004], [1], 2), np.zeros(1800), modes(.05, [2200], [.006], [1], 2)]))
    save("fov_click", modes(.06, [2600, 5200], [.006, .003], [1, .5], 1.0))
    save("ui_click", modes(.05, [1800], [.01], [1], .5))
    save("ui_hover", np.sin(2 * np.pi * 2400 * t(.03)) * env(int(.03 * SR), .002, .01))
    save("dock_latch", np.concatenate([modes(.04, [3400, 6100], [.005, .003], [1, .4], 1.5), np.zeros(2600), modes(.08, [1900, 4200], [.012, .006], [1, .5], 1.0)]))
    save("grab_cloth", lowpass(noise(int(.12 * SR)), 2200) * env(int(.12 * SR), .01, .03))
    save("saved_chime", np.concatenate([np.sin(2 * np.pi * f * t(.09)) * env(int(.09 * SR), .005, .05) for f in (880, 1320)]) * .5)
    save("error_buzz", np.sign(np.sin(2 * np.pi * 150 * t(.3))) * .3)
    # --- shutter / bay ---
    save("shutter_clunk", modes(.9, [62, 140, 330], [.35, .2, .08], [1, .6, .3], 2.0))
    tt = t(4); motor = np.sin(2 * np.pi * 95 * tt) + .4 * np.sin(2 * np.pi * 190 * tt)
    rattle = bandpass(noise(len(tt)), 300, 2500) * (0.5 + 0.5 * (np.sin(2 * np.pi * 14 * tt) > 0.6))
    save("shutter_motor", motor * .5 + rattle, loop=True)
    save("shutter_stop", modes(.7, [80, 210, 620], [.25, .12, .05], [1, .6, .4], 1.2))
    save("door_creak", np.sin(2 * np.pi * np.cumsum(300 + 120 * np.sin(2 * np.pi * 3 * t(.8))) / SR) * env(int(.8 * SR), .1, .4) * 0.5 + 0.1 * bandpass(noise(int(.8 * SR)), 800, 2000))
    save("sign_creak", np.sin(2 * np.pi * np.cumsum(520 + 90 * np.sin(2 * np.pi * 1.5 * t(.6))) / SR) * env(int(.6 * SR), .15, .3) * .4)
    # --- weapons & tools (fictional) ---
    n = int(.5 * SR)
    save("sidearm_shot", lowpass(noise(n), 5000) * env(n, 0, .035) + modes(.5, [120, 2600], [.08, .02], [1, .3]) * .7)
    n = int(.9 * SR)
    save("launcher_thump", lowpass(noise(n), 900) * env(n, .003, .09) + modes(.9, [55, 110], [.25, .12], [1.2, .5]))
    save("slug_burst", lowpass(noise(int(.8 * SR)), 2500) * env(int(.8 * SR), 0, .15) + modes(.8, [70], [.2], [1]))
    save("empty_click", modes(.05, [3800], [.004], [1], 1.5))
    save("reload", np.concatenate([modes(.06, [2100], [.008], [1], 1.2), np.zeros(5000), modes(.08, [1500, 3100], [.01, .006], [1, .5], 1.4)]))
    save("flashlight_click", modes(.04, [4200], [.003], [1], 1.2))
    n = int(.35 * SR); w = bandpass(noise(n), 300, 1800) * np.sin(np.linspace(0, np.pi, n)) ** 2
    save("baton_whoosh", w)
    # --- robot internals ---
    save("pump_beat", lowpass(noise(int(.25 * SR)), 250) * env(int(.25 * SR), .01, .05) + modes(.25, [48], [.06], [1.5]))
    tt = t(3); br = (np.sin(2 * np.pi * tt / 3 - np.pi / 2) * .5 + .5)
    save("bellows_breath", lowpass(noise(len(tt)), 700) * br ** 1.5, loop=True)
    wh = bandpass(noise(len(tt)), 1200, 3200) * br ** 3 * (1 + .8 * np.sin(2 * np.pi * 23 * tt))
    save("bellows_wheeze", lowpass(noise(len(tt)), 700) * br ** 1.5 + wh * .8, loop=True)
    save("servo", np.sin(2 * np.pi * np.cumsum(np.linspace(600, 900, int(.4 * SR))) / SR) * env(int(.4 * SR), .03, .2) * .4)
    save("status_beep", np.sin(2 * np.pi * 2093 * t(.07)) * .4)
    save("panel_pop", modes(.15, [900, 2100], [.02, .01], [1, .5], 1.3))
    # --- footsteps ---
    for i in range(2):
        n = int(.18 * SR)
        save(f"step_tile_{i}", highpass(noise(n), 900) * env(n, .002, .02) + modes(.18, [160 + 40 * i], [.02], [.6]))
        save(f"step_wet_{i}", bandpass(noise(n), 600, 5000) * env(n, .004, .04) + .5 * drops(.18, 40, 2000, 5000, .003, 0, 100))
    print("sfx written to", OUT)

if __name__ == "__main__":
    main()
