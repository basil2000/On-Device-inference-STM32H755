#!/usr/bin/env python3
"""
take_pic.py - take photos from the Mac webcam and save them as JPEG.

These JPEG files are what will be sent, unchanged, to the board (a sender will be
added to this script later). The board's hardware JPEG decoder + M4 do the rest.

Shows a live preview (mirrored like Photo Booth). Press SPACE to take a photo.
Each photo is saved as <stamp>.jpg: full camera resolution, baseline JPEG
(the STM32 hardware JPEG decoder does not support progressive JPEG).

Keys:  SPACE = take photo   q / ESC = quit

Usage:
  .venv/bin/python host/take_pic.py                 # default camera, saves to host/captures/
  .venv/bin/python host/take_pic.py --camera 1      # another camera (e.g. iPhone Continuity)
  .venv/bin/python host/take_pic.py --quality 85    # JPEG quality (default 90)

Board link tests (no camera):
  .venv/bin/python host/take_pic.py --ping          # send PING, expect PONG
  .venv/bin/python host/take_pic.py --ping-bad-crc  # PING with a wrong CRC, expect NAK - CRC
  .venv/bin/python host/take_pic.py --listen 30     # print board lines for 30 s
                                                    # (press RESET -> READY, button -> ARMED)
"""
import argparse
import os
import sys
import time

import cv2

import protocol


def link_ping(port, corrupt_crc=False, tries=3):
    """Send a PING frame (up to 3 tries, like DESIGN.md 6.3) and print the reply."""
    ser = protocol.open_link(port)
    frame = protocol.build_frame(protocol.PING, corrupt_crc=corrupt_crc)
    expected = "NAK" if corrupt_crc else "PONG"
    print(f"{ser.port}: sending {'PING (bad CRC)' if corrupt_crc else 'PING'}: {frame.hex(' ')}")
    for attempt in range(1, tries + 1):
        t0 = time.monotonic()
        ser.write(frame)
        while True:
            line = protocol.read_line(ser, 1.0)
            if line is None:
                print(f"try {attempt}: no reply within 1 s")
                break
            rtt_ms = (time.monotonic() - t0) * 1000
            print(f"board: {line}   ({rtt_ms:.1f} ms)")
            if line.startswith(expected) and not line.endswith("TIMEOUT"):
                return 0
            # Other lines (READY after a reset, NAK ... TIMEOUT for a frame that
            # arrived split) are printed; keep waiting / retry.
    return 1


def link_listen(port, seconds):
    """Print every line the board sends, for a while."""
    ser = protocol.open_link(port)
    print(f"{ser.port}: listening for {seconds} s (press RESET or the blue button)...")
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        line = protocol.read_line(ser, 0.5)
        if line is not None:
            print(f"[{time.strftime('%H:%M:%S')}] board: {line}")
    return 0


def draw_overlay(preview, n_saved):
    """Guide box for the 4:3 area the board keeps, a face oval, and help text."""
    h, w = preview.shape[:2]
    crop_w = h * 4 // 3
    x0 = max(0, (w - crop_w) // 2)
    cv2.rectangle(preview, (x0, 0), (x0 + min(w, crop_w) - 1, h - 1), (0, 255, 255), 2)
    cv2.ellipse(preview, (w // 2, h // 2), (int(h * 0.18), int(h * 0.26)),
                0, 0, 360, (0, 255, 0), 2)
    cv2.putText(preview, f"SPACE = take photo   q = quit   saved: {n_saved}",
                (10, h - 15), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (255, 255, 255), 2)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--camera", type=int, default=0, help="camera index (default 0)")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                  "captures"),
                    help="output folder (default host/captures)")
    ap.add_argument("--width", type=int, default=1920, help="requested capture width")
    ap.add_argument("--height", type=int, default=1080, help="requested capture height")
    ap.add_argument("--quality", type=int, default=90, help="JPEG quality 1-100")
    ap.add_argument("--port", default=None, help="serial port (default: first /dev/cu.usbmodem*)")
    ap.add_argument("--ping", action="store_true", help="send PING to the board and expect PONG")
    ap.add_argument("--ping-bad-crc", action="store_true",
                    help="send PING with a wrong CRC and expect a NAK (tests the CRC check)")
    ap.add_argument("--listen", type=float, metavar="SECONDS",
                    help="print lines from the board for SECONDS")
    args = ap.parse_args()

    if args.ping or args.ping_bad_crc:
        sys.exit(link_ping(args.port, corrupt_crc=args.ping_bad_crc))
    if args.listen:
        sys.exit(link_listen(args.port, args.listen))

    cap = cv2.VideoCapture(args.camera, cv2.CAP_AVFOUNDATION)
    if not cap.isOpened():
        sys.exit("Could not open the camera. On macOS, allow camera access for your "
                 "terminal / VS Code in System Settings > Privacy & Security > Camera, "
                 "then try again.")
    cap.set(cv2.CAP_PROP_FRAME_WIDTH, args.width)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, args.height)

    for _ in range(10):                       # let auto-exposure settle
        cap.read()
    ok, frame = cap.read()
    if not ok:
        sys.exit("Camera opened but returned no frames.")
    print(f"Camera {args.camera}: {frame.shape[1]}x{frame.shape[0]} "
          f"(requested {args.width}x{args.height})")

    os.makedirs(args.out, exist_ok=True)
    win = "take_pic (mirrored preview)"
    jpeg_params = [cv2.IMWRITE_JPEG_QUALITY, args.quality,
                   cv2.IMWRITE_JPEG_PROGRESSIVE, 0]   # baseline only, for the HW decoder
    n_saved = 0

    while True:
        ok, frame = cap.read()
        if not ok:
            print("Frame grab failed, stopping.")
            break

        preview = cv2.flip(frame, 1)          # mirror for display only, like Photo Booth
        draw_overlay(preview, n_saved)
        cv2.imshow(win, preview)

        key = cv2.waitKey(1) & 0xFF
        if key in (ord("q"), 27):
            break
        if key == ord(" "):
            stamp = time.strftime("%Y%m%d_%H%M%S") + f"_{n_saved:03d}"
            jpg_path = os.path.join(args.out, f"{stamp}.jpg")
            cv2.imwrite(jpg_path, frame, jpeg_params)   # saved unflipped, as the camera sees
            n_saved += 1
            size = os.path.getsize(jpg_path)
            print(f"[{n_saved}] {os.path.basename(jpg_path)}: {frame.shape[1]}x{frame.shape[0]}, "
                  f"{size:,} bytes, {-(-size // 4096)} chunks of 4 KB")

    cap.release()
    cv2.destroyAllWindows()
    print(f"Saved {n_saved} photo(s) to {args.out}")


if __name__ == "__main__":
    main()
