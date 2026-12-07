#!/usr/bin/env python3
"""
make_crops.py - build the CNN training set (DESIGN.md 8.1, 8.2): 64x64 face crops
made exactly the way the board makes them.

  "me"     : your JPEGs from take_pic.py (--save-only or --keep)
             -> tools/shrink.py (the M4 shrink to 160x120)
             -> vision_cli: equalise, detect, crop the largest face (the M7 code)
  "not_me" : LFW (Labeled Faces in the Wild, 13 233 photos of 5 749 people)
             -> grey, shrunk so the face is about as big as yours in a slot
                (LFW faces are ~113 px in 250x250; yours are ~30-40 px in 160x120)
             -> placed in a 160x120 frame -> the same vision_cli crop

Output: ml/data/crops/{me,not_me}/*.png and ml/data/crops/index.csv with one row
per crop: path, label (1 = me), group (session for me, person for LFW; used to
split train / validation so near-identical photos never land on both sides).

  .venv-ml/bin/python ml/make_crops.py                      # me = host/captures
  .venv-ml/bin/python ml/make_crops.py --me path/to/folder ...
"""
import argparse
import concurrent.futures as cf
import csv
import glob
import os
import random
import subprocess
import sys
import tempfile

import cv2
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "tools"))
import shrink  # noqa: E402

CLI = os.path.join(ROOT, "tools", "vision_cli", "vision_cli")
LFW = os.path.join(HERE, "data", "lfw_raw", "lfw.parquet")
OUT = os.path.join(HERE, "data", "crops")
FRAME_W, FRAME_H = 160, 120
LFW_FACE_PX = 113          # face width in a 250x250 LFW photo (detector box)


def write_pgm(path, img):
    with open(path, "wb") as f:
        f.write(b"P5 %d %d 255\n" % (img.shape[1], img.shape[0]) + img.tobytes())


def crop_160x120(slot):
    """Run the board's vision code on a 160x120 slot. Returns (64x64 crop or None, box)."""
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, "s.pgm"), os.path.join(d, "c.pgm")
        write_pgm(src, slot)
        out = subprocess.run([CLI, src, "1.1", "3", "24", "--crop", dst],
                             capture_output=True, text=True, check=True).stdout
        boxes = [tuple(int(v) for v in l.split()[1:5]) for l in out.splitlines() if l.startswith("FACE")]
        if not boxes or not os.path.exists(dst):
            return None, None
        return cv2.imread(dst, cv2.IMREAD_GRAYSCALE), max(boxes, key=lambda b: b[2] * b[3])


SITTING_GAP_S = 180    # photos more than 3 minutes apart belong to different sittings


def me_groups(paths):
    """Sitting of each photo: its folder if it is a session_* folder; otherwise
    photos (named YYYYMMDD_HHMMSS_n.jpg) are sorted by time and a new sitting
    starts after a gap of more than SITTING_GAP_S. Named sit_<first photo time>."""
    import datetime
    groups, stamped = {}, []
    for p in paths:
        folder = os.path.basename(os.path.dirname(p))
        name = os.path.basename(p)
        if folder.startswith("session_"):
            groups[p] = folder
        else:
            try:
                stamped.append((datetime.datetime.strptime(name[:15], "%Y%m%d_%H%M%S"), p))
            except ValueError:
                groups[p] = "misc"
    stamped.sort()
    current, last = None, None
    for t, p in stamped:
        if last is None or (t - last).total_seconds() > SITTING_GAP_S:
            current = "sit_" + t.strftime("%Y%m%d_%H%M")
        groups[p] = current
        last = t
    return groups


def lfw_frame(jpeg_bytes, rng):
    """An LFW photo as a 160x120 slot with the face ~30-40 px wide, like yours."""
    grey = cv2.imdecode(np.frombuffer(jpeg_bytes, np.uint8), cv2.IMREAD_GRAYSCALE)
    face_px = rng.uniform(30, 40)
    side = int(round(grey.shape[1] * face_px / LFW_FACE_PX))
    small = cv2.resize(grey, (side, side), interpolation=cv2.INTER_AREA)   # area average, like the M4
    # Fill the rest of the frame by repeating the edge pixels (mirroring would add
    # mirrored half-faces the detector can pick), then place the photo at a random spot.
    pad_x, pad_y = FRAME_W, FRAME_H
    big = cv2.copyMakeBorder(small, pad_y, pad_y, pad_x, pad_x, cv2.BORDER_REPLICATE)
    ox = rng.randint(0, FRAME_W - side) if side < FRAME_W else 0
    oy = rng.randint(0, FRAME_H - side) if side < FRAME_H else 0
    x0, y0 = pad_x - ox, pad_y - oy
    return np.ascontiguousarray(big[y0:y0 + FRAME_H, x0:x0 + FRAME_W])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--me", nargs="*", default=[os.path.join(ROOT, "host", "captures")],
                    help="folders (searched recursively) or JPEG files of you")
    ap.add_argument("--lfw-max", type=int, default=0, help="use at most this many LFW photos (0 = all)")
    ap.add_argument("--seed", type=int, default=615)
    ap.add_argument("--keep-lfw", action="store_true",
                    help="only redo your crops; keep the LFW crops of the last run (saves ~4 min)")
    args = ap.parse_args()
    if not os.path.exists(CLI):
        sys.exit("Build the Mac detector first: make -C tools/vision_cli")

    old_lfw_rows = []
    if args.keep_lfw:
        with open(os.path.join(OUT, "index.csv")) as f:
            old_lfw_rows = [tuple(r) for r in list(csv.reader(f))[1:] if r[1] == "0"]
        if not old_lfw_rows:
            sys.exit("--keep-lfw: no LFW crops from an earlier run")
    for sub in ("me",) if args.keep_lfw else ("me", "not_me"):
        os.makedirs(os.path.join(OUT, sub), exist_ok=True)
        for old in glob.glob(os.path.join(OUT, sub, "*.png")):
            os.remove(old)
    rows, missed = [], {"me": 0, "not_me": 0}

    # ---- me ----
    me_paths = []
    for a in args.me:
        me_paths += sorted(glob.glob(os.path.join(a, "**", "*.jpg"), recursive=True)) if os.path.isdir(a) else [a]
    sitting = me_groups(me_paths)

    def do_me(i_path):
        i, path = i_path
        crop, box = crop_160x120(shrink.shrink_file(path))
        return i, path, crop, box

    with cf.ThreadPoolExecutor(8) as ex:
        for i, path, crop, box in ex.map(do_me, enumerate(me_paths)):
            if crop is None:
                missed["me"] += 1
                continue
            out = os.path.join(OUT, "me", f"me_{i:05d}.png")
            cv2.imwrite(out, crop)
            rows.append((os.path.relpath(out, OUT), 1, sitting[path], os.path.basename(path), *box))

    # ---- not me (LFW) ----
    if args.keep_lfw:
        rows += old_lfw_rows
    elif not os.path.exists(LFW):
        sys.exit(f"LFW not found at {LFW}. Download it (188 MB) with:\n  mkdir -p ml/data/lfw_raw && curl -L -o {os.path.relpath(LFW, ROOT)} "
                 "https://huggingface.co/datasets/bitmind/lfw/resolve/main/data/train-00000-of-00001.parquet")
    if not args.keep_lfw:
        add_lfw(args, rows, missed)
    write_index(rows, me_paths, missed, len(old_lfw_rows) if args.keep_lfw else None)


def add_lfw(args, rows, missed):
    import pyarrow.parquet as pq
    table = pq.read_table(LFW)
    names = table.column("filename").to_pylist()
    images = table.column("image").to_pylist()
    order = list(range(len(names)))
    random.Random(args.seed).shuffle(order)
    if args.lfw_max:
        order = order[:args.lfw_max]

    def do_lfw(i):
        rng = random.Random(args.seed * 100003 + i)
        crop, box = crop_160x120(lfw_frame(images[i]["bytes"], rng))
        return i, crop, box

    with cf.ThreadPoolExecutor(8) as ex:
        for n, (i, crop, box) in enumerate(ex.map(do_lfw, order)):
            if crop is None:
                missed["not_me"] += 1
                continue
            out = os.path.join(OUT, "not_me", f"lfw_{i:05d}.png")
            cv2.imwrite(out, crop)
            person = names[i].rsplit("_", 1)[0]
            rows.append((os.path.relpath(out, OUT), 0, "lfw_" + person, names[i], *box))
            if (n + 1) % 2000 == 0:
                print(f"  LFW {n + 1}/{len(order)}")
    missed["lfw_total"] = len(order)


def write_index(rows, me_paths, missed, kept_lfw):
    with open(os.path.join(OUT, "index.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["path", "label", "group", "source", "x", "y", "w", "h"])
        w.writerows(rows)

    me_rows = [r for r in rows if int(r[1]) == 1]
    sizes = {}
    for r in me_rows:
        sizes[r[2]] = sizes.get(r[2], 0) + 1
    print(f"me:     {len(me_rows)} crops from {len(me_paths)} photos ({missed['me']} without a face), "
          f"{len(sizes)} sitting(s): " + ", ".join(f"{g} ({n})" for g, n in sorted(sizes.items())))
    if kept_lfw is not None:
        print(f"not_me: {kept_lfw} LFW crops kept from the last run")
    else:
        print(f"not_me: {len(rows) - len(me_rows)} crops from {missed['lfw_total']} LFW photos "
              f"({missed['not_me']} without a face)")
    print(f"-> {OUT}")


if __name__ == "__main__":
    main()
