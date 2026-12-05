#!/usr/bin/env python3
"""
shrink.py - Python copy of the board's shrink step (DESIGN.md 7.3).

Takes a JPEG, keeps only the brightness (the Y channel, exactly what the
hardware JPEG decoder outputs), cuts a 4:3 centre crop and averages it down
to 160x120 with the same integer maths as the Cortex-M4:

    4:3 centre crop: if W*3 >= H*4: ch = H, cw = H*4/3, x0 = (W-cw)/2, y0 = 0
                     else:          cw = W, ch = W*3/4, y0 = (H-ch)/2, x0 = 0
    xmap[x] = (x - x0) * 160 / cw        ymap[y] = (y - y0) * 120 / ch
    out[oy][ox] = (sum + count/2) / count       (integer division, rounded)

Used to check the board's result (dump_slot.py) and later to make the
training data, so the CNN is trained on exactly what the board sees.

Usage:
  .venv/bin/python tools/shrink.py photo.jpg            # writes photo_160x120.png
  .venv/bin/python tools/shrink.py photo.jpg -o out.png
"""
import argparse
import os
import sys

import cv2
import numpy as np

OUT_W, OUT_H = 160, 120


def load_y(path):
    """The JPEG's Y (luma) channel. libjpeg's grayscale output for a YCbCr
    JPEG is the decoded Y channel itself, as the STM32 decoder produces."""
    y = cv2.imread(path, cv2.IMREAD_GRAYSCALE | cv2.IMREAD_IGNORE_ORIENTATION)
    if y is None:
        raise SystemExit(f"Cannot read {path}")
    return y


def crop_box(w, h):
    """4:3 centre crop (x0, y0, cw, ch), integer maths as on the board."""
    if w * 3 >= h * 4:
        ch = h
        cw = h * 4 // 3
        return (w - cw) // 2, 0, cw, ch
    cw = w
    ch = w * 3 // 4
    return 0, (h - ch) // 2, cw, ch


def shrink_y(y):
    """Area-average the 4:3 centre crop of a Y image down to 120x160 (uint8)."""
    h, w = y.shape
    x0, y0, cw, ch = crop_box(w, h)
    crop = y[y0:y0 + ch, x0:x0 + cw].astype(np.uint32)
    xmap = (np.arange(cw) * OUT_W) // cw          # output column of each crop column
    ymap = (np.arange(ch) * OUT_H) // ch          # output row of each crop row
    sums = np.zeros((OUT_H, OUT_W), np.uint64)
    counts = np.zeros((OUT_H, OUT_W), np.uint64)
    np.add.at(sums, (ymap[:, None], xmap[None, :]), crop)
    np.add.at(counts, (ymap[:, None], xmap[None, :]), 1)
    return ((sums + counts // 2) // counts).astype(np.uint8)


def shrink_file(path):
    return shrink_y(load_y(path))


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("jpeg")
    ap.add_argument("-o", "--out", help="output PNG (default <name>_160x120.png)")
    args = ap.parse_args()

    y = load_y(args.jpeg)
    out = shrink_y(y)
    x0, y0, cw, ch = crop_box(y.shape[1], y.shape[0])
    dst = args.out or os.path.splitext(args.jpeg)[0] + "_160x120.png"
    cv2.imwrite(dst, out)
    print(f"{args.jpeg}: {y.shape[1]}x{y.shape[0]} -> crop {cw}x{ch} at ({x0},{y0}) "
          f"-> 160x120, {cw // OUT_W}x{ch // OUT_H} source pixels per output pixel -> {dst}")


if __name__ == "__main__":
    sys.exit(main())
