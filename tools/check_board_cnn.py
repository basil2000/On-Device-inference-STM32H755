#!/usr/bin/env python3
"""
check_board_cnn.py - milestone M10: the board's CNN scores must equal the Mac's
int8 TFLite scores exactly, on exactly the same pixels.

Sends 6 JPEGs as a normal session (press the blue button when asked), reads the
board's FACE / TIME / RESULT lines, then for each slot:
  DUMP the 160x120 slot -> vision_cli --crop (the board's C code) -> 64x64 crop
  -> ml/out/face_cnn_int8.tflite (TFLite reference kernels) -> int8 score
and checks: same box, same score (no tolerance), same 4-of-6 decision.

Runs in the training environment (TensorFlow): .venv-ml
  .venv-ml/bin/python tools/check_board_cnn.py a.jpg b.jpg c.jpg d.jpg e.jpg f.jpg
  .venv-ml/bin/python tools/check_board_cnn.py --mix      # 3 of your photos + 3 LFW photos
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
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "host"))
import protocol    # noqa: E402
import take_pic    # noqa: E402
import dump_slot   # noqa: E402

os.environ.setdefault("TF_CPP_MIN_LOG_LEVEL", "2")
import tensorflow as tf  # noqa: E402

CLI = os.path.join(HERE, "vision_cli", "vision_cli")
MODEL = os.path.join(ROOT, "ml", "out", "face_cnn_int8.tflite")
LFW = os.path.join(ROOT, "ml", "data", "lfw_raw", "lfw.parquet")


def mac_crop(pixels):
    """Largest face box and its 64x64 crop, made by the board's C code on the Mac."""
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, "s.pgm"), os.path.join(d, "c.pgm")
        with open(src, "wb") as f:
            f.write(b"P5 160 120 255\n" + pixels.tobytes())
        out = subprocess.run([CLI, src, "1.1", "3", "24", "--crop", dst],
                             capture_output=True, text=True, check=True).stdout
        boxes = [tuple(int(v) for v in l.split()[1:5]) for l in out.splitlines() if l.startswith("FACE")]
        if not boxes:
            return None, None
        return max(boxes, key=lambda b: b[2] * b[3]), cv2.imread(dst, cv2.IMREAD_GRAYSCALE)


class Int8Model:
    def __init__(self, path):
        self.it = tf.lite.Interpreter(model_path=path,
                                      experimental_op_resolver_type=tf.lite.experimental.OpResolverType.BUILTIN_REF)
        self.it.allocate_tensors()
        self.inp = self.it.get_input_details()[0]
        self.out = self.it.get_output_details()[0]

    def score(self, crop):
        x = (crop.astype(np.int16) - 128).astype(np.int8)        # what the M7 feeds
        self.it.set_tensor(self.inp["index"], x[None, ..., None])
        self.it.invoke()
        return int(self.it.get_tensor(self.out["index"])[0, 0])


def mix_photos(tmp):
    """3 of your photos (host/captures) + 3 LFW photos written as JPEG files."""
    mine = sorted(glob.glob(os.path.join(ROOT, "host", "captures", "*.jpg")))
    if len(mine) < 3 or not os.path.exists(LFW):
        sys.exit("--mix needs >= 3 photos in host/captures and the LFW file (see README)")
    import pyarrow.parquet as pq
    t = pq.read_table(LFW).slice(5000, 3).to_pylist()             # 3 fixed LFW people
    lfw = []
    for i, row in enumerate(t):
        p = os.path.join(tmp, f"lfw_{i}_{row['filename']}")
        with open(p, "wb") as f:
            f.write(row["image"]["bytes"])
        lfw.append(p)
    picks = [mine[0], mine[len(mine) // 2], mine[-1]]
    return [picks[0], lfw[0], picks[1], lfw[1], picks[2], lfw[2]]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("photos", nargs="*")
    ap.add_argument("--mix", action="store_true", help="3 of your photos + 3 LFW photos")
    ap.add_argument("--no-arm", action="store_true", help=argparse.SUPPRESS)   # armed over SWD (tests)
    args = ap.parse_args()
    if not os.path.exists(CLI):
        sys.exit("Build the Mac detector first: make -C tools/vision_cli")

    tmp = tempfile.mkdtemp()
    paths = mix_photos(tmp) if args.mix else args.photos
    if len(paths) != take_pic.NUM_PHOTOS:
        sys.exit("Give exactly 6 JPEG files, or --mix.")
    model, thr = Int8Model(MODEL), take_pic.board_threshold()

    ser = protocol.open_link()
    if not args.no_arm:
        take_pic.start_clean(ser)
        take_pic.wait_armed(ser)
    for slot, p in enumerate(paths):
        take_pic.send_one_file(ser, slot, p)
    res, err = take_pic.wait_job_result(ser)
    if err:
        sys.exit(f"Processing failed: {err}")

    ok, yes = True, 0
    print(f"\nthreshold q >= {thr}\n"
          "slot  photo                     board box / score        Mac box / score          detect  CNN    result")
    for slot in range(take_pic.NUM_PHOTOS):
        b_box, b_q = res["faces"][slot], res["score"][slot]
        m_box, crop = mac_crop(dump_slot.dump(ser, slot))
        m_q = model.score(crop) if crop is not None else None
        same = b_box == m_box and b_q == m_q
        ok &= same
        yes += int(m_q is not None and m_q >= thr)
        fmt = lambda b, q: "no face" if b is None else f"{b} {q:4d}"
        print(f"  {slot}   {os.path.basename(paths[slot])[:24]:24s}  {fmt(b_box, b_q):24s} {fmt(m_box, m_q):24s} "
              f"{res['us'][slot] / 1000:5.1f}  {res['us_cls'][slot] / 1000:4.2f}  {'MATCH' if same else 'DIFFERENT'}")
    expect = "MATCH" if yes >= 4 else "NO_MATCH"
    ok &= res["decision"] == expect and res["yes"] == yes
    print(f"\nboard: RESULT {res['decision']} {res['yes']}/6   Mac: {expect} {yes}/6   "
          f"(RESULT {res['wait_ms']:.0f} ms after the last ACK)")
    print(f"{'PASS' if ok else 'FAIL'}: board scores {'=' if ok else '!='} TFLite int8 scores; "
          f"CNN {min(res['us_cls'].values()) / 1000:.2f}-{max(res['us_cls'].values()) / 1000:.2f} ms per photo")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
