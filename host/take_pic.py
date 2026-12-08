#!/usr/bin/env python3
"""
take_pic.py - Mac side of the face-verification session (DESIGN.md 7.8, FSM-8).

Default: a camera session.
  1. Checks the board answers PING and cancels any session left open on it.
  2. Waits for the BLUE button on the board (ARMED).
  3. Opens the camera (the first one that gives real, non-black frames), shows
     "Look at the camera" for about a second while the exposure settles, then
     takes 6 photos in a quick burst (no keys needed). Photos are baseline JPEGs
     (the STM32 decoder cannot read progressive JPEG).
  4. Closes the camera and sends the 6 photos one after another, showing them
     with the progress.
  5. When the session ends (6 photos, q/ESC, an error or Ctrl+C) the session on
     the board is closed and the photos on the Mac are deleted, unless --keep.

Keys:  q / ESC = quit

Usage:
  .venv/bin/python host/take_pic.py                 # camera session
  .venv/bin/python host/take_pic.py --keep          # ... and keep the 6 photos
  .venv/bin/python host/take_pic.py --camera 1      # use camera number 1 (default: the
                                                    # MacBook's built-in camera, by name)
  .venv/bin/python host/take_pic.py --save-only     # just take photos (no board), e.g. training data

Board link tests (no camera):
  .venv/bin/python host/take_pic.py --ping          # send PING, expect PONG
  .venv/bin/python host/take_pic.py --ping-bad-crc  # PING with a wrong CRC, expect NAK - CRC
  .venv/bin/python host/take_pic.py --listen 30     # print board lines for 30 s
  .venv/bin/python host/take_pic.py --files a.jpg b.jpg   # send JPEGs as photos 0, 1, ...
"""
import argparse
import os
import plistlib
import shutil
import subprocess
import sys
import threading
import time

import cv2

import protocol

NUM_PHOTOS = 6


# ---------------------------------------------------------------------------
# Board link tests
# ---------------------------------------------------------------------------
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


# ---------------------------------------------------------------------------
# Session helpers shared by the camera session and --files
# ---------------------------------------------------------------------------
def start_clean(ser):
    """Board alive? Then cancel any session left over from before (an early
    button press, or a run that was killed), so this one starts at photo 0."""
    ser.write(protocol.build_frame(protocol.PING))
    if protocol.wait_reply(ser, lambda l: l == "PONG", 1.0) is None:
        sys.exit("Board does not answer PING. Is it plugged in and running? (press RESET)")
    ser.write(protocol.build_frame(protocol.CANCEL))
    if protocol.wait_reply(ser, lambda l: l == "CANCELLED", 0.3):
        print("(cancelled a session that was still open on the board)")


def close_session(ser):
    """Close the session this script opened, so the board does not stay ARMED.
    (Once the M7 processing step exists, a full 6-photo session will wait for
    the RESULT line instead, and the board will leave ARMED by itself.)"""
    ser.write(protocol.build_frame(protocol.CANCEL))
    if protocol.wait_reply(ser, lambda l: l == "CANCELLED", 1.0):
        print("Session closed on the board (back to IDLE).")


def wait_armed(ser, timeout_s=120):
    print("Press the BLUE button on the board to start a session...")
    line = protocol.wait_reply(ser, lambda l: l == "ARMED", timeout_s)
    if line is None:
        sys.exit("No ARMED within 2 minutes, giving up.")
    print("board: ARMED")


def send_with_retry(ser, slot, data, on_chunk=None):
    """send_photo with the whole-photo retry of DESIGN.md 6.3 (2 more tries on
    FILECRC / JPEG). Returns the ACK line; raises NotArmed / PhotoFailed."""
    tries = 0
    while True:
        try:
            return protocol.send_photo(ser, slot, data, on_chunk=on_chunk)
        except protocol.PhotoFailed as e:
            tries += 1
            if e.reason in ("FILECRC", "JPEG") and tries <= 2:
                print(f"\n  [{slot}] {e.reason}: resending the whole photo (try {tries + 1})")
                continue
            raise


def wait_job_result(ser, timeout_s=10.0):
    """After the 6th photo the board hands the job to the M7: face detection and the
    CNN on each 160x120 slot, then the 4-of-6 vote. The board sends (DESIGN.md 6.2):
        FACE <slot> <x> <y> <w> <h> <score>  or  FACE <slot> NONE     (6 lines)
        TIME <slot> <detect us> <classify us>                          (6 lines)
        RESULT <MATCH|NO_MATCH> <yes>/6
    score = the CNN's int8 output q, P(me) = (q + 128) / 256.
    Returns ({"faces": {slot: (x, y, w, h) or None}, "score": {slot: q or None},
              "us": {slot: detect us}, "us_cls": {slot: classify us},
              "decision": "MATCH" | "NO_MATCH", "yes": n,
              "wait_ms": time from this call (just after the last ACK) to the RESULT line}, None)
    or (None, error text)."""
    faces, score, us, us_cls, result = {}, {}, {}, {}, None
    t0 = time.monotonic()
    deadline = t0 + timeout_s
    while result is None:
        left = deadline - time.monotonic()
        line = protocol.wait_reply(ser, lambda l: l.startswith(("FACE ", "TIME ", "RESULT ", "ERR")),
                                   max(left, 0))
        if line is None:
            return None, "no result from the board"
        if line.startswith("ERR"):
            return None, f"board: {line}"
        p = line.split()
        if p[0] == "FACE":
            slot = int(p[1])
            faces[slot] = None if p[2] == "NONE" else tuple(int(v) for v in p[2:6])
            score[slot] = None if p[2] == "NONE" else int(p[6])
        elif p[0] == "TIME":
            us[int(p[1])], us_cls[int(p[1])] = int(p[2]), int(p[3])
        else:
            result = (p[1], int(p[2].split("/")[0]))
    return {"faces": faces, "score": score, "us": us, "us_cls": us_cls,
            "decision": result[0], "yes": result[1], "wait_ms": (time.monotonic() - t0) * 1000}, None


def board_threshold():
    """The board's vote threshold (int8), from the header the training writes."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "firmware", "CM7",
                        "Core", "Inc", "face_model.h")
    try:
        for line in open(path):
            if line.startswith("#define FACE_THRESHOLD_Q"):
                return int(line.split("(")[1].split(")")[0])
    except OSError:
        pass
    return None


def votes_me(res, slot, thr):
    return thr is not None and res["score"].get(slot) is not None and res["score"][slot] >= thr


def print_job_result(res, err):
    if err:
        print(f"Processing failed: {err}")
        return
    thr = board_threshold()
    print("M7 result per photo (box in the 160x120 slot, CNN score, time on the M7):")
    for slot in sorted(res["faces"]):
        box, q = res["faces"][slot], res["score"][slot]
        if box is None:
            what = "no face".ljust(44)
        else:
            vote = "me" if votes_me(res, slot, thr) else "not me"
            what = "x={} y={} w={} h={}".format(*box).ljust(22) + f"P(me)={(q + 128) / 256:.2f} -> {vote}".ljust(22)
        print(f"  photo {slot + 1}: {what} detect {res['us'][slot] / 1000:5.1f} ms, "
              f"CNN {res['us_cls'][slot] / 1000:4.1f} ms")
    print(f"RESULT: {res['decision']} ({res['yes']} of 6 photos voted 'me'; 4 needed), "
          f"{res['wait_ms']:.0f} ms after the last photo was stored")


def box_on_photo(box, photo_w, photo_h):
    """Map a box from the 160x120 slot back onto the original photo: the board
    keeps the 4:3 centre crop of the photo and scales it to 160x120."""
    if photo_w * 3 >= photo_h * 4:
        ch = photo_h; cw = photo_h * 4 // 3; x0 = (photo_w - cw) // 2; y0 = 0
    else:
        cw = photo_w; ch = photo_w * 3 // 4; y0 = (photo_h - ch) // 2; x0 = 0
    x, y, w, h = box
    return (x0 + x * cw / 160, y0 + y * ch / 120, w * cw / 160, h * ch / 120)


def describe_end(reason, line):
    if reason == "QUIT":
        return "stopped by the user"
    if reason == "NOT_ARMED":
        return "the board ended the session (blue button pressed, 60 s timeout, or reset)"
    return f"photo failed: {reason} ({line})"


# ---------------------------------------------------------------------------
# --files: send existing JPEGs (no camera)
# ---------------------------------------------------------------------------
def send_files(port, paths):
    """Send existing JPEG files as photos 0, 1, 2, ... (DESIGN.md 7.8 --files fallback)."""
    if len(paths) > NUM_PHOTOS:
        sys.exit(f"At most {NUM_PHOTOS} photos per session.")
    ser = protocol.open_link(port)
    print(f"{ser.port}: sending {len(paths)} file(s)")
    start_clean(ser)
    wait_armed(ser)
    board_finished = False
    try:
        total_t0 = time.monotonic()
        for slot, path in enumerate(paths):
            send_one_file(ser, slot, path)
        print(f"Done: {len(paths)} photo(s) in {time.monotonic() - total_t0:.1f} s")
        if len(paths) == NUM_PHOTOS:
            res, err = wait_job_result(ser)
            print_job_result(res, err)
            board_finished = res is not None    # the board leaves the session by itself
    finally:
        if not board_finished:
            close_session(ser)
    return 0


def send_one_file(ser, slot, path):
    with open(path, "rb") as f:
        data = f.read()
    name = os.path.basename(path)
    t0 = time.monotonic()
    last_pct = [-1]

    def progress(done, total):
        pct = done * 100 // total
        if pct // 10 != last_pct[0] // 10:     # print every 10 %
            last_pct[0] = pct
            print(f"  [{slot}] {name}: {done}/{total} chunks ({pct}%)", end="\r")

    try:
        ack = send_with_retry(ser, slot, data, on_chunk=progress)
    except protocol.NotArmed as e:
        sys.exit(f"\n  [{slot}] {name}: {describe_end('NOT_ARMED', e)}")
    except protocol.PhotoFailed as e:
        sys.exit(f"\n  [{slot}] {name}: {describe_end(e.reason, e.line)}")
    dt = time.monotonic() - t0
    print(f"  [{slot}] {name}: {len(data):,} bytes in {dt:.2f} s "
          f"({len(data) / dt / 1024:.0f} KB/s)  ->  board: {ack}")


# ---------------------------------------------------------------------------
# Camera
# ---------------------------------------------------------------------------
BLACK_LEVEL = 8      # mean brightness below this = a black frame (camera not delivering)


def try_camera(index, args):
    """Open camera <index>; return it if it delivers real (non-black) frames
    within ~2 s, else release it and return None."""
    cap = cv2.VideoCapture(index, cv2.CAP_AVFOUNDATION)
    if not cap.isOpened():
        return None
    cap.set(cv2.CAP_PROP_FRAME_WIDTH, args.width)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, args.height)
    deadline = time.monotonic() + 2.0
    while time.monotonic() < deadline:
        ok, frame = cap.read()
        if ok and frame.mean() >= BLACK_LEVEL:
            print(f"Camera {index}: {frame.shape[1]}x{frame.shape[0]} "
                  f"(requested {args.width}x{args.height})")
            return cap
    cap.release()
    return None


def list_cameras():
    """[(name, unique_id)] in the order OpenCV numbers them.

    OpenCV's macOS backend numbers cameras by sorting the AVFoundation devices
    by their uniqueID. macOS reports the same uniqueIDs in system_profiler, so
    sorting those gives the same numbering. (The order can change when e.g. an
    iPhone Continuity Camera connects, so this is looked up on every run.)"""
    try:
        out = subprocess.run(["system_profiler", "-xml", "SPCameraDataType"],
                             capture_output=True, timeout=10).stdout
        items = plistlib.loads(out)[0].get("_items", [])
    except Exception:
        return []
    cams = [(it.get("_name", "?"), it.get("spcamera_unique-id", "")) for it in items]
    return sorted(cams, key=lambda c: c[1])


def open_camera(args):
    """The camera given by --camera N, else the one whose name contains
    --camera-name (default "MacBook": the built-in camera, not an iPhone)."""
    if args.camera is not None:
        index, name = args.camera, f"camera {args.camera}"
    else:
        cams = list_cameras()
        match = [i for i, (n, _) in enumerate(cams) if args.camera_name.lower() in n.lower()]
        if not match:
            names = ", ".join(f"{i}: {n}" for i, (n, _) in enumerate(cams)) or "none found"
            sys.exit(f"No camera named like '{args.camera_name}'. Cameras: {names}. "
                     f"Use --camera N or --camera-name NAME.")
        index, name = match[0], cams[match[0]][0]
    cap = try_camera(index, args)
    if cap is None:
        sys.exit(f"Camera {index} ({name}) gives no picture (or only black frames). On macOS, "
                 "allow camera access for your terminal / VS Code in System Settings > "
                 "Privacy & Security > Camera, and check nothing covers the camera.")
    print(f"Using camera {index}: {name}")
    return cap


def jpeg_params(args):
    return [cv2.IMWRITE_JPEG_QUALITY, args.quality,
            cv2.IMWRITE_JPEG_PROGRESSIVE, 0]   # baseline only, for the HW decoder


def draw_overlay(preview, status, help_text):
    """Guide box for the 4:3 area the board keeps, a face oval, status and help text."""
    h, w = preview.shape[:2]
    crop_w = h * 4 // 3
    x0 = max(0, (w - crop_w) // 2)
    cv2.rectangle(preview, (x0, 0), (x0 + min(w, crop_w) - 1, h - 1), (0, 255, 255), 2)
    cv2.ellipse(preview, (w // 2, h // 2), (int(h * 0.18), int(h * 0.26)),
                0, 0, 360, (0, 255, 0), 2)
    cv2.rectangle(preview, (0, 0), (w, 60), (0, 0, 0), -1)
    cv2.putText(preview, status, (15, 42), cv2.FONT_HERSHEY_SIMPLEX, 1.1, (255, 255, 255), 2)
    cv2.putText(preview, help_text, (10, h - 15), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (255, 255, 255), 2)


class BatchSender(threading.Thread):
    """Sends the session's photos one after another in the background, so the
    window keeps updating. While it runs, only this thread uses the serial port."""

    def __init__(self, ser, paths):
        super().__init__(daemon=True)
        self.ser, self.paths = ser, paths
        self.current = 0            # photo being sent
        self.done = self.total = 0  # chunks of the current photo
        self.acks = []
        self.error = None           # (reason, line)
        self.stop = False           # set by q/ESC: stop after the photo in progress

    def _progress(self, done, total):
        self.done, self.total = done, total

    def run(self):
        for slot, path in enumerate(self.paths):
            if self.stop:
                self.error = ("QUIT", "stopped by the user")
                return
            self.current, self.done, self.total = slot, 0, 0
            with open(path, "rb") as f:
                data = f.read()
            t0 = time.monotonic()
            try:
                ack = send_with_retry(self.ser, slot, data, on_chunk=self._progress)
            except protocol.NotArmed as e:
                self.error = ("NOT_ARMED", str(e))
                return
            except protocol.PhotoFailed as e:
                self.error = (e.reason, e.line)
                return
            except Exception as e:      # serial port gone, etc.
                self.error = ("ERROR", repr(e))
                return
            self.acks.append(ack)
            print(f"  photo {slot + 1}/{len(self.paths)}: {len(data):,} bytes in "
                  f"{time.monotonic() - t0:.1f} s -> board: {ack}")


def thumbnails(photos, status, sent, res=None):
    """The captured photos in a 3x2 grid (mirrored, like the preview) with a status bar.
    Photos already stored on the board get a green frame; faces found by the
    board (if res is given) are boxed: green = the CNN voted "me", red = not me."""
    tiles = []
    thr = board_threshold()
    for i, img in enumerate(photos):
        if res is not None and res["faces"].get(i):
            img = img.copy()
            x, y, w, h = (int(round(v)) for v in box_on_photo(res["faces"][i], img.shape[1], img.shape[0]))
            color = (0, 220, 0) if votes_me(res, i, thr) else (0, 0, 255)
            cv2.rectangle(img, (x, y), (x + w, y + h), color, 8)
        t = cv2.resize(cv2.flip(img, 1), (320, 180))
        color = (0, 200, 0) if i < sent else (80, 80, 80)
        cv2.rectangle(t, (0, 0), (319, 179), color, 4)
        cv2.putText(t, str(i + 1), (10, 30), cv2.FONT_HERSHEY_SIMPLEX, 0.9, (255, 255, 255), 2)
        tiles.append(t)
    while len(tiles) < NUM_PHOTOS:
        tiles.append(tiles[-1] * 0)
    grid = cv2.vconcat([cv2.hconcat(tiles[:3]), cv2.hconcat(tiles[3:])])
    bar = grid[:50].copy() * 0
    cv2.putText(bar, status, (12, 34), cv2.FONT_HERSHEY_SIMPLEX, 0.9, (255, 255, 255), 2)
    return cv2.vconcat([bar, grid])


def camera_session(args):
    """FSM-8: CONNECT -> WAIT_READY -> WAIT_ARMED -> burst of 6 -> SEND x6 -> end."""
    ser = protocol.open_link(args.port)
    print(f"Board on {ser.port}")
    start_clean(ser)
    wait_armed(ser)                           # camera opens only after the blue button

    session_dir = os.path.join(args.out, "session_" + time.strftime("%Y%m%d_%H%M%S"))
    os.makedirs(session_dir, exist_ok=True)
    win = "take_pic - face verification session"
    paths, photos = [], []
    sender = None
    cap = None
    stored = 0
    board_finished = False
    res = None
    try:
        # --- 1) camera: settle ~1 s while you look at it, then a burst of 6 ---
        cap = open_camera(args)
        t_start = time.monotonic()
        next_shot = t_start + args.countdown
        while len(photos) < NUM_PHOTOS:
            ok, frame = cap.read()
            if not ok:
                sys.exit("Frame grab failed.")
            now = time.monotonic()
            if now >= next_shot:
                if frame.mean() < BLACK_LEVEL:
                    sys.exit("The camera started giving black frames; not sending them.")
                path = os.path.join(session_dir, f"photo{len(photos)}.jpg")
                cv2.imwrite(path, frame, jpeg_params(args))   # saved unflipped, as the camera sees
                paths.append(path)
                photos.append(frame)
                next_shot = now + args.interval
            status = (f"Look at the camera... {max(0.0, t_start + args.countdown - now):.1f}"
                      if not photos else f"Taking photos: {len(photos)}/{NUM_PHOTOS}")
            preview = cv2.flip(frame, 1)      # mirror for display only, like Photo Booth
            draw_overlay(preview, status, "q = quit")
            cv2.imshow(win, preview)
            if (cv2.waitKey(1) & 0xFF) in (ord("q"), 27):
                print("Quit.")
                return 1
        cap.release()
        print(f"Took {NUM_PHOTOS} photos in {time.monotonic() - t_start:.1f} s "
              f"({photos[0].shape[1]}x{photos[0].shape[0]})")

        # --- 2) send them one after another, showing progress ---
        sender = BatchSender(ser, paths)
        sender.start()
        while sender.is_alive():
            status = (f"Sending photo {sender.current + 1}/{NUM_PHOTOS}... "
                      f"{sender.done}/{sender.total or '?'} chunks")
            cv2.imshow(win, thumbnails(photos, status, len(sender.acks)))
            if (cv2.waitKey(30) & 0xFF) in (ord("q"), 27) and not sender.stop:
                print("Quit: stopping after the photo in progress...")
                sender.stop = True
        sender.join()
        stored = len(sender.acks)
        if sender.error:
            msg = describe_end(*sender.error)
        else:
            print(f"All {NUM_PHOTOS} photos stored on the board")
            cv2.imshow(win, thumbnails(photos, "Board is processing the 6 photos...", stored))
            cv2.waitKey(1)
            res, err = wait_job_result(ser)
            print_job_result(res, err)
            board_finished = res is not None
            if res:
                found = sum(1 for b in res["faces"].values() if b)
                msg = f"{res['decision']}: {res['yes']}/6 voted me (faces found: {found}/6)"
            else:
                msg = f"Processing failed: {err}"
        print(msg)
        cv2.imshow(win, thumbnails(photos, msg, stored, res))
        cv2.waitKey(4000)                     # leave the result on screen briefly
        return 0 if stored == NUM_PHOTOS else 1
    finally:
        if cap is not None:
            cap.release()
        if sender is not None and sender.is_alive():
            sender.stop = True
            sender.join(timeout=15)           # e.g. Ctrl+C: let the photo in progress end
        cv2.destroyAllWindows()
        if not board_finished:                # a finished job ends the session on the board
            close_session(ser)
        if args.keep:
            print(f"Kept {len(paths)} photo(s) in {session_dir}")
        else:
            shutil.rmtree(session_dir, ignore_errors=True)
            print("Photos deleted from the Mac (use --keep to keep them).")


# ---------------------------------------------------------------------------
# --save-only: just take photos (no board)
# ---------------------------------------------------------------------------
def capture_only(args):
    cap = open_camera(args)
    os.makedirs(args.out, exist_ok=True)
    win = "take_pic - save only (no board)"
    n_saved = 0
    while True:
        ok, frame = cap.read()
        if not ok:
            print("Frame grab failed, stopping.")
            break
        preview = cv2.flip(frame, 1)
        draw_overlay(preview, f"Save only: {n_saved} saved", "SPACE = take photo   q = quit")
        cv2.imshow(win, preview)
        key = cv2.waitKey(1) & 0xFF
        if key in (ord("q"), 27):
            break
        if key == ord(" "):
            stamp = time.strftime("%Y%m%d_%H%M%S") + f"_{n_saved:03d}"
            jpg_path = os.path.join(args.out, f"{stamp}.jpg")
            cv2.imwrite(jpg_path, frame, jpeg_params(args))
            n_saved += 1
            size = os.path.getsize(jpg_path)
            print(f"[{n_saved}] {os.path.basename(jpg_path)}: {frame.shape[1]}x{frame.shape[0]}, "
                  f"{size:,} bytes, {-(-size // 4096)} chunks of 4 KB")
    cap.release()
    cv2.destroyAllWindows()
    print(f"Saved {n_saved} photo(s) to {args.out}")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--camera", type=int, default=None,
                    help="camera number to use (default: chosen by --camera-name)")
    ap.add_argument("--camera-name", default="MacBook",
                    help="use the camera whose name contains this (default: MacBook, "
                         "the built-in camera)")
    ap.add_argument("--countdown", type=float, default=1.0,
                    help="seconds to look at the camera before the burst (default 1.0)")
    ap.add_argument("--interval", type=float, default=0.15,
                    help="seconds between the 6 burst photos (default 0.15)")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                  "captures"),
                    help="photo folder (default host/captures)")
    ap.add_argument("--width", type=int, default=1920, help="requested capture width")
    ap.add_argument("--height", type=int, default=1080, help="requested capture height")
    ap.add_argument("--quality", type=int, default=90, help="JPEG quality 1-100")
    ap.add_argument("--keep", action="store_true",
                    help="keep the session's photos (default: deleted when the session ends)")
    ap.add_argument("--save-only", action="store_true",
                    help="just take photos with the camera, no board (e.g. training data)")
    ap.add_argument("--port", default=None, help="serial port (default: first /dev/cu.usbmodem*)")
    ap.add_argument("--ping", action="store_true", help="send PING to the board and expect PONG")
    ap.add_argument("--ping-bad-crc", action="store_true",
                    help="send PING with a wrong CRC and expect a NAK (tests the CRC check)")
    ap.add_argument("--listen", type=float, metavar="SECONDS",
                    help="print lines from the board for SECONDS")
    ap.add_argument("--files", nargs="+", metavar="JPG",
                    help="send existing JPEG files to the board as photos 0..5 (no camera)")
    args = ap.parse_args()

    if args.files:
        sys.exit(send_files(args.port, args.files))
    if args.ping or args.ping_bad_crc:
        sys.exit(link_ping(args.port, corrupt_crc=args.ping_bad_crc))
    if args.listen:
        sys.exit(link_listen(args.port, args.listen))
    if args.save_only:
        sys.exit(capture_only(args))
    sys.exit(camera_session(args))


if __name__ == "__main__":
    main()
