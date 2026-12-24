#!/usr/bin/env python3
"""Loading screens without their texts (needs Pillow, numpy, opencv-python).

    python3 scripts/make_loading_plates.py

The loading pictures (Build_Release/ASSETS/LEVEL<n>/SCREENS/LOADING.PCX) have
"LEVEL 4 / THE DARK WOODS / LOADING..." painted in. With Options > Graphics >
Font other than Classic the engine writes these texts itself
(OpenClaw/Engine/UserInterface/LoadingTexts.cpp), over:

  Build_Release/ASSETS/GAME/SCREENS/LOADING_PLATE.PCX     the middle of the
      parchment, 648x486, no texts and no characters (the 14 pictures share it:
      each spot is taken from the levels that have nothing painted there)
  Build_Release/ASSETS/GAME/SCREENS/LOADING_LEVEL<n>.PCX  the characters of
      the level on that parchment

and prints where the characters go (kCharacters in LoadingTexts.cpp).
"""
import os

import cv2
import numpy as np
from PIL import Image

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ASSETS = os.path.join(REPO, "Build_Release", "ASSETS")
OUT = os.path.join(ASSETS, "GAME", "SCREENS")
W, H = 648, 486             # the 640x480 screen in the 486 rows of the picture
# First row of the level's name (the characters are above it) and the words
# "THE" standing between the characters: x0, y0, x1, y1
NAME_TOP = {2: 235, 6: 181}
BETWEEN = {2: (260, 165, 404, 235), 12: (250, 150, 414, 235)}


def grown(mask, r):
    return cv2.dilate(mask.astype(np.uint8), np.ones((2 * r + 1, 2 * r + 1), np.uint8)) > 0


def main():
    pictures = [Image.open(os.path.join(ASSETS, f"LEVEL{n}", "SCREENS", "LOADING.PCX")) for n in range(1, 15)]
    palette = pictures[0]
    x0 = (pictures[0].width - W) // 2
    art = np.stack([np.array(p.convert("RGB"))[:, x0:x0 + W] for p in pictures]).astype(np.float32)

    # parchment colours: orange to dark red; not gold letters, shadows, characters
    r, g, b = art[..., 0], art[..., 1], art[..., 2]
    plain = (r > 62) & (r < 222) & (g < 0.60 * r) & (g > 0.18 * r) & (b < 0.34 * r)
    good = np.stack([~grown(cv2.morphologyEx((~p).astype(np.uint8), cv2.MORPH_OPEN, np.ones((2, 2), np.uint8)) > 0, 4)
                     for p in plain])
    # ("LEVEL 1" stands in the same place in all of them: its row filled whole)
    good[:, 18:52, 258:424] &= ~grown((~good).any(0), 2)[18:52, 258:424]
    masked = np.where(good[..., None], art, np.nan)
    with np.errstate(all="ignore"):
        import warnings
        warnings.simplefilter("ignore")
        median = np.nanmedian(masked, axis=0)
        # the real pixel nearest to the median (keeps the grain)
        dist = np.nan_to_num(np.abs(masked - median).sum(-1), nan=1e9)
    plate = np.take_along_axis(art, dist.argmin(0)[None, ..., None], 0)[0].astype(np.uint8)
    holes = good.sum(0) == 0
    plate = cv2.inpaint(plate, grown(holes, 1).astype(np.uint8) * 255, 4, cv2.INPAINT_TELEA)

    def save(rgb, name):
        os.makedirs(OUT, exist_ok=True)
        Image.fromarray(rgb).quantize(palette=palette, dither=Image.Dither.NONE).save(os.path.join(OUT, name))

    save(plate, "LOADING_PLATE.PCX")
    print("holes filled:", int(holes.sum()))
    for n in range(1, 15):
        a = art[n - 1]
        diff = np.abs(a - plate).max(-1) > 40
        diff = cv2.morphologyEx(diff.astype(np.uint8), cv2.MORPH_OPEN, np.ones((2, 2), np.uint8)) > 0
        diff[:52 if n != 5 else 48] = False
        diff[NAME_TOP.get(n, 230):] = False
        if n in BETWEEN:
            bx0, by0, bx1, by1 = BETWEEN[n]
            diff[by0:by1, bx0:bx1] = False
        count, labels, stats, _ = cv2.connectedComponentsWithStats(grown(diff, 3).astype(np.uint8))
        keep = np.zeros((H, W), bool)
        for i in range(1, count):
            if stats[i][4] > 700:
                keep |= labels == i
        # small holes inside the characters
        keep = cv2.morphologyEx(keep.astype(np.uint8), cv2.MORPH_CLOSE, np.ones((9, 9), np.uint8)) > 0
        keep[NAME_TOP.get(n, 230):] = False
        if n in BETWEEN:
            keep[by0:by1, bx0:bx1] = False
        ys, xs = np.where(keep)
        x, y, x1, y1 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1
        out = np.where(keep[..., None], a, plate)[y:y1, x:x1].astype(np.uint8)
        save(out, f"LOADING_LEVEL{n}.PCX")
        print(f"        {{ {x}, {y}, {x1 - x}, {y1 - y} }},   // {n}")


if __name__ == "__main__":
    main()
