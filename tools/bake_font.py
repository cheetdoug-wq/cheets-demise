#!/usr/bin/env python3
"""Bakes a signed-distance-field font atlas (DejaVu Sans Bold, Bitstream Vera licence) for crisp VR text.
Output: app/src/main/assets/font/sdf.png (L8) + sdf.txt (codepoint x y w h xoff yoff advance) in atlas pixels."""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import distance_transform_edt

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "app/src/main/assets/font")
TTF = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
HI, SCALE, SPREAD, ATLAS = 256, 8, 6, 1024   # glyph rendered at 256px, SDF at 32px, 6px spread
chars = [chr(c) for c in range(32, 127)] + ["’", "°", "•", "▶", "■", "←", "→"]

def main():
    os.makedirs(OUT, exist_ok=True)
    font = ImageFont.truetype(TTF, HI)
    asc, desc = font.getmetrics()
    atlas = np.zeros((ATLAS, ATLAS), np.uint8); x = y = 0; rowh = 0; lines = []
    pad = SPREAD * SCALE
    for ch in chars:
        bbox = font.getbbox(ch); adv = font.getlength(ch)
        w = max(1, bbox[2] - bbox[0]); h = max(1, bbox[3] - bbox[1])
        img = Image.new("L", (w + 2 * pad, h + 2 * pad), 0)
        ImageDraw.Draw(img).text((pad - bbox[0], pad - bbox[1]), ch, font=font, fill=255)
        a = np.array(img) > 127
        d = distance_transform_edt(~a) - distance_transform_edt(a)
        sdf = np.clip(0.5 - d / (2 * pad), 0, 1)
        sw, sh = (w + 2 * pad) // SCALE + 1, (h + 2 * pad) // SCALE + 1
        small = np.array(Image.fromarray((sdf * 255).astype(np.uint8)).resize((sw, sh), Image.BILINEAR))
        if x + sw > ATLAS: x = 0; y += rowh + 1; rowh = 0
        atlas[y:y + sh, x:x + sw] = small
        # offsets in "em/HI" units scaled to atlas pixels: xoff,yoff from pen position (baseline) to glyph top-left
        lines.append(f"{ord(ch)} {x} {y} {sw} {sh} {(bbox[0]-pad)/SCALE:.3f} {(bbox[1]-pad-asc)/SCALE:.3f} {adv/SCALE:.3f}")
        x += sw + 1; rowh = max(rowh, sh)
    Image.fromarray(atlas).save(os.path.join(OUT, "sdf.png"))
    with open(os.path.join(OUT, "sdf.txt"), "w") as f:
        f.write(f"{HI/SCALE:.3f} {asc/SCALE:.3f} {desc/SCALE:.3f}\n" + "\n".join(lines) + "\n")
    print("font atlas used rows to", y + rowh)

if __name__ == "__main__":
    main()
