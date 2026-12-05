#!/usr/bin/env python3
"""
dump_slot.py - read back a 160x120 slot from the board and check it (DESIGN.md 6.2).

Sends a DUMP frame; the board answers "DUMP <slot> 19200" followed by the 19200
raw grayscale pixels (row by row). The image is saved as a PNG. With --compare,
the same photo is shrunk on the Mac by tools/shrink.py and the two are compared
(DESIGN.md 10: mean absolute difference <= 2 grey levels).

Usage:
  .venv/bin/python host/dump_slot.py --slot 0
  .venv/bin/python host/dump_slot.py --slot 0 --compare host/captures/xxx.jpg
  .venv/bin/python host/dump_slot.py --slot 0 --compare host/captures/xxx.jpg --show
"""
import argparse
import os
import sys
import time

import cv2
import numpy as np

import protocol

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import shrink  # noqa: E402  (tools/shrink.py)

W, H = 160, 120


def read_exact(ser, n, timeout_s):
    buf = bytearray()
    deadline = time.monotonic() + timeout_s
    while len(buf) < n and time.monotonic() < deadline:
        buf += ser.read(n - len(buf))
    return bytes(buf)


def dump(ser, slot):
    """Return the slot as a 120x160 uint8 array, or exit with the board's reply."""
    ser.write(protocol.build_frame(protocol.DUMP, slot))
    line = protocol.wait_reply(ser, lambda l: l.startswith((f"DUMP {slot} ", f"NAK {slot} ")), 1.0)
    if line is None:
        sys.exit("No reply to DUMP.")
    if line.startswith("NAK"):
        sys.exit(f"board: {line}  (slot {slot} holds no photo)")
    n = int(line.split()[2])
    data = read_exact(ser, n, 2.0)
    if len(data) != n:
        sys.exit(f"Expected {n} bytes, got {len(data)}.")
    return np.frombuffer(data, np.uint8).reshape(H, W)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--slot", type=int, default=0)
    ap.add_argument("--port", default=None)
    ap.add_argument("--compare", metavar="JPG", help="photo that was sent into this slot")
    ap.add_argument("--out", help="output PNG (default host/captures/slot<N>.png)")
    ap.add_argument("--show", action="store_true", help="show board | Mac | difference in a window")
    args = ap.parse_args()

    ser = protocol.open_link(args.port)
    board = dump(ser, args.slot)
    out = args.out or os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                   "captures", f"slot{args.slot}.png")
    cv2.imwrite(out, board)
    print(f"slot {args.slot}: 160x120, min {board.min()} max {board.max()} "
          f"mean {board.mean():.1f}  -> {out}")

    if not args.compare:
        return 0

    ref = shrink.shrink_file(args.compare)
    diff = np.abs(board.astype(int) - ref.astype(int))
    mad = diff.mean()
    print(f"vs tools/shrink.py of {os.path.basename(args.compare)}: "
          f"mean |diff| = {mad:.3f}, max |diff| = {diff.max()}, "
          f"pixels within 2 levels = {100.0 * (diff <= 2).mean():.2f} %")
    ok = mad <= 2.0
    print("PASS (mean |diff| <= 2)" if ok else "FAIL (mean |diff| > 2)")

    # Side by side, 3x bigger: board | Mac reference | difference x 20
    side = np.hstack([board, ref, np.clip(diff * 20, 0, 255).astype(np.uint8)])
    side = cv2.resize(side, (side.shape[1] * 3, side.shape[0] * 3), interpolation=cv2.INTER_NEAREST)
    cmp_path = os.path.splitext(out)[0] + "_compare.png"
    cv2.imwrite(cmp_path, side)
    print(f"board | Mac | diff x20 -> {cmp_path}")
    if args.show:
        cv2.imshow("board | Mac reference | difference x20", side)
        cv2.waitKey(0)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
