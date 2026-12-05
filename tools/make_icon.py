"""Draws the launcher icon (red handheld camera under a half-lit neon bar) into app/src/main/res."""
import os
from PIL import Image, ImageDraw
ROOT = os.path.join(os.path.dirname(__file__), "..", "app", "src", "main", "res")
def icon(s):
    im = Image.new("RGBA", (s, s), (18, 20, 28, 255)); d = ImageDraw.Draw(im)
    k = s / 192
    d.rounded_rectangle([30*k, 20*k, 96*k, 36*k], 6*k, fill=(255, 70, 120, 255))        # lit neon half
    d.rounded_rectangle([100*k, 20*k, 162*k, 36*k], 6*k, fill=(70, 30, 45, 255))        # dead half
    d.rounded_rectangle([40*k, 70*k, 140*k, 150*k], 14*k, fill=(178, 38, 46, 255))      # body
    d.rectangle([140*k, 88*k, 170*k, 132*k], fill=(40, 42, 46, 255))                     # lens
    d.ellipse([150*k, 96*k, 178*k, 124*k], fill=(20, 30, 36, 255), outline=(190, 195, 200, 255), width=max(1, int(3*k)))
    d.ellipse([52*k, 80*k, 64*k, 92*k], fill=(255, 50, 40, 255))                         # rec light
    d.rounded_rectangle([60*k, 104*k, 118*k, 140*k], 4*k, fill=(16, 18, 20, 255))       # screen
    return im
for name, size in {"mdpi": 48, "hdpi": 72, "xhdpi": 96, "xxhdpi": 144, "xxxhdpi": 192}.items():
    p = os.path.join(ROOT, f"mipmap-{name}"); os.makedirs(p, exist_ok=True)
    icon(size).save(os.path.join(p, "ic_launcher.png"))
print("icons written")
