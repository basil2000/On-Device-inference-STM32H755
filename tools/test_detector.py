#!/usr/bin/env python3
"""
test_detector.py - check the board's C face detector against OpenCV (milestone M7).

For every photo:
  1. shrink it to 160x120 exactly like the board (tools/shrink.py)
  2. run OUR detector (tools/vision_cli = firmware/Common/vision built for the Mac)
  3. run OpenCV's CascadeClassifier on the same image, same model, same settings
  4. compare the boxes with IoU (intersection over union: 1.0 = identical)
Pass (DESIGN.md 10, M7): every face OpenCV finds is matched by one of ours with
IoU >= 0.7, and we find no extra faces; on at least 50 photos.

Needs the OpenCV 4 reference environment:
  .venv-cv4/bin/python tools/test_detector.py PHOTO_OR_FOLDER ... [--show]
"""
import argparse
import glob
import os
import subprocess
import sys
import tempfile

import cv2
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import shrink  # noqa: E402

CLI = os.path.join(HERE, "vision_cli", "vision_cli")


def iou(a, b):
    ax, ay, aw, ah = a
    bx, by, bw, bh = b
    ix = max(0, min(ax + aw, bx + bw) - max(ax, bx))
    iy = max(0, min(ay + ah, by + bh) - max(ay, by))
    inter = ix * iy
    union = aw * ah + bw * bh - inter
    return inter / union if union else 0.0


def ours(img160, params):
    with tempfile.NamedTemporaryFile(suffix=".pgm", delete=False) as f:
        f.write(b"P5 %d %d 255\n" % (img160.shape[1], img160.shape[0]) + img160.tobytes())
        path = f.name
    try:
        out = subprocess.run([CLI, path, str(params.scale), str(params.neighbors), str(params.min_size)],
                             capture_output=True, text=True, check=True).stdout
    finally:
        os.unlink(path)
    boxes, us = [], 0
    for line in out.splitlines():
        p = line.split()
        if p[0] == "FACE":
            boxes.append(tuple(int(v) for v in p[1:5]))
        elif p[0] == "STATS":
            us = int(p[4])
    return boxes, us


def opencv(img160, cascade, params):
    eq = cv2.equalizeHist(img160)
    found = cascade.detectMultiScale(eq, scaleFactor=params.scale, minNeighbors=params.neighbors,
                                     minSize=(params.min_size, params.min_size))
    return [tuple(int(v) for v in b) for b in found]


def compare(ref, got):
    """Each reference face matched to our best box. Returns (worst IoU, ok)."""
    if not ref and not got:
        return 1.0, True
    if not ref or not got:
        return 0.0, False
    worst = min(max(iou(r, g) for g in got) for r in ref)
    return worst, worst >= 0.7 and len(got) == len(ref)


def collect(paths):
    files = []
    for p in paths:
        if os.path.isdir(p):
            files += sorted(glob.glob(os.path.join(p, "**", "*.jpg"), recursive=True))
        else:
            files.append(p)
    return files


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("photos", nargs="+")
    ap.add_argument("--scale", type=float, default=1.1, help="scale factor (default 1.1)")
    ap.add_argument("--neighbors", type=int, default=3, help="min neighbours (default 3)")
    ap.add_argument("--min-size", type=int, default=24, help="smallest face in px (default 24)")
    ap.add_argument("--show", action="store_true", help="show each image: green = OpenCV, red = ours")
    params = ap.parse_args()

    if not os.path.exists(CLI):
        sys.exit("Build the detector first: make -C tools/vision_cli")
    cascade = cv2.CascadeClassifier(os.path.join(cv2.data.haarcascades, "haarcascade_frontalface_default.xml"))
    files = collect(params.photos)
    n_pass, ious, times = 0, [], []
    for path in files:
        img = shrink.shrink_file(path)
        got, us = ours(img, params)
        ref = opencv(img, cascade, params)
        worst, ok = compare(ref, got)
        n_pass += ok
        times.append(us)
        if ref and got:
            ious.append(worst)
        print(f"{'PASS' if ok else 'FAIL'}  IoU {worst:4.2f}  OpenCV {ref}  ours {got}  "
              f"({us / 1000:.1f} ms)  {os.path.relpath(path)}")
        if params.show:
            big = cv2.cvtColor(cv2.resize(img, (640, 480), interpolation=cv2.INTER_NEAREST), cv2.COLOR_GRAY2BGR)
            for (x, y, w, h), col in [(b, (0, 200, 0)) for b in ref] + [(b, (0, 0, 255)) for b in got]:
                cv2.rectangle(big, (x * 4, y * 4), ((x + w) * 4, (y + h) * 4), col, 2)
            cv2.imshow("green = OpenCV, red = ours (any key = next, q = stop)", big)
            if cv2.waitKey(0) & 0xFF == ord("q"):
                break
    n = len(files)
    print(f"\n{n_pass}/{n} photos pass (IoU >= 0.7, same number of faces)"
          + (f"; mean IoU {np.mean(ious):.3f}" if ious else "")
          + (f"; detector {np.mean(times) / 1000:.1f} ms average on the Mac" if times else ""))
    return 0 if n and n_pass == n else 1


if __name__ == "__main__":
    sys.exit(main())
