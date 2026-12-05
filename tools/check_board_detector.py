#!/usr/bin/env python3
"""
check_board_detector.py - milestone M8: the board's face boxes must equal the
Mac's (same C code, tools/vision_cli) within 1 px, and the M7 time is measured.

Sends 6 JPEGs as a normal session (press the blue button when asked), reads the
board's FACE / TIME lines, then reads each 160x120 slot back with DUMP and runs
the Mac build of the same detector on exactly those pixels.

  .venv/bin/python tools/check_board_detector.py a.jpg b.jpg c.jpg d.jpg e.jpg f.jpg
  .venv/bin/python tools/check_board_detector.py host/captures/session_*/   (first 6 .jpg)
"""
import glob
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "host"))
import protocol    # noqa: E402
import take_pic    # noqa: E402
import dump_slot   # noqa: E402

CLI = os.path.join(HERE, "vision_cli", "vision_cli")


def mac_faces(pixels):
    """Largest face the Mac build of the detector finds in a 120x160 slot."""
    with tempfile.NamedTemporaryFile(suffix=".pgm", delete=False) as f:
        f.write(b"P5 160 120 255\n" + pixels.tobytes())
        path = f.name
    try:
        out = subprocess.run([CLI, path, "1.1", "3", "24"], capture_output=True, text=True, check=True).stdout
    finally:
        os.unlink(path)
    boxes = [tuple(int(v) for v in l.split()[1:5]) for l in out.splitlines() if l.startswith("FACE")]
    return max(boxes, key=lambda b: b[2] * b[3]) if boxes else None


def main():
    paths = []
    for a in sys.argv[1:]:
        paths += sorted(glob.glob(os.path.join(a, "*.jpg"))) if os.path.isdir(a) else [a]
    paths = paths[:take_pic.NUM_PHOTOS]
    if len(paths) != take_pic.NUM_PHOTOS:
        sys.exit("Give exactly 6 JPEG files (or a folder with at least 6).")
    if not os.path.exists(CLI):
        sys.exit("Build the Mac detector first: make -C tools/vision_cli")

    ser = protocol.open_link()
    take_pic.start_clean(ser)
    take_pic.wait_armed(ser)
    for slot, p in enumerate(paths):
        take_pic.send_one_file(ser, slot, p)
    res, err = take_pic.wait_job_result(ser)
    if err:
        sys.exit(f"Processing failed: {err}")

    ok_all, times = True, []
    print("\nslot  board box            Mac box (same pixels)  M7 time   result")
    for slot in range(take_pic.NUM_PHOTOS):
        board = res["faces"][slot]
        mac = mac_faces(dump_slot.dump(ser, slot))
        same = (board is None and mac is None) or (
            board is not None and mac is not None and all(abs(a - b) <= 1 for a, b in zip(board, mac)))
        ok_all &= same
        times.append(res["us"][slot] / 1000)
        print(f"  {slot}   {str(board):20s} {str(mac):22s} {times[-1]:6.1f} ms  {'MATCH' if same else 'DIFFERENT'}")
    print(f"\n{'PASS' if ok_all else 'FAIL'}: board boxes {'=' if ok_all else '!='} Mac boxes (within 1 px); "
          f"M7 detection {min(times):.1f}-{max(times):.1f} ms per photo (budget: detect + classify <= 150 ms)")
    return 0 if ok_all else 1


if __name__ == "__main__":
    sys.exit(main())
