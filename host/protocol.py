"""
protocol.py - Mac side of the board link (DESIGN.md section 6).

Mac -> board: binary frames
    A5 5A | TYPE | SLOT | SEQ (u16 LE) | LEN (u16 LE) | PAYLOAD | CRC32 (u32 LE)
    CRC32 = zlib.crc32 over TYPE .. end of PAYLOAD (bytes 2 .. 7+LEN).
Board -> Mac: ASCII lines ending in '\n' (READY, PONG, ARMED, NAK ..., ...).
"""
import glob
import struct
import time
import zlib

import serial  # pyserial

BAUD = 921600

SOF = b"\xA5\x5A"
PHOTO_START = 0x01
PHOTO_CHUNK = 0x02
PHOTO_END = 0x03
CANCEL = 0x04
PING = 0x05
DUMP = 0x06

CHUNK_MAX = 4096


def build_frame(ftype, slot=0, seq=0, payload=b"", corrupt_crc=False):
    """Return the bytes of one frame. corrupt_crc=True flips the CRC (for testing)."""
    if len(payload) > CHUNK_MAX:
        raise ValueError("payload longer than 4096 bytes")
    body = struct.pack("<BBHH", ftype, slot, seq, len(payload)) + payload
    crc = zlib.crc32(body) & 0xFFFFFFFF
    if corrupt_crc:
        crc ^= 0xFFFFFFFF
    return SOF + body + struct.pack("<I", crc)


def find_port():
    """The ST-LINK virtual COM port shows up as /dev/cu.usbmodem* on macOS."""
    ports = sorted(glob.glob("/dev/cu.usbmodem*"))
    if not ports:
        raise SystemExit("No /dev/cu.usbmodem* port found. Is the board plugged in (CN1, ST-LINK side)?")
    if len(ports) > 1:
        print(f"Several ports found, using {ports[0]}: {ports}")
    return ports[0]


def open_link(port=None):
    port = port or find_port()
    ser = serial.Serial(port, BAUD, timeout=0.05)
    ser.reset_input_buffer()
    _partial.pop(id(ser), None)   # a new port starts with no half-read line
    return ser


# Bytes of a line that has started but not finished yet, per open port.
# Kept between read_line() calls: if a call times out in the middle of a line,
# the bytes already read must not be thrown away (that lost first letters,
# e.g. "ANCELLED" instead of "CANCELLED").
_partial = {}


def read_line(ser, timeout_s):
    """Return one line from the board (without '\\n'), or None on timeout."""
    deadline = time.monotonic() + timeout_s
    buf = _partial.setdefault(id(ser), bytearray())
    while time.monotonic() < deadline:
        b = ser.read(1)
        if not b:
            continue
        if b == b"\n":
            line = buf.decode("ascii", errors="replace").rstrip("\r")
            buf.clear()
            return line
        buf += b
    return None   # partial line (if any) stays in _partial for the next call


# ---------------------------------------------------------------------------
# Sending one photo (DESIGN.md 6.3 rules, FSM-8 SEND_START / SEND_CHUNK / SEND_END)
# ---------------------------------------------------------------------------
class NotArmed(Exception):
    """Board replied NAK ... NOT_ARMED: the blue button has to be pressed first."""


class PhotoFailed(Exception):
    """The photo failed; .reason is the NAK reason (FILECRC, TIMEOUT, ...)."""
    def __init__(self, reason, line=None):
        super().__init__(f"{reason}: {line}")
        self.reason = reason
        self.line = line


def wait_reply(ser, accept, timeout_s, log=None):
    """Read lines until accept(line) is true; return that line, or None after
    timeout_s. Lines that don't match (e.g. a late reply to an earlier resend)
    are skipped, and passed to log() if given."""
    deadline = time.monotonic() + timeout_s
    while True:
        left = deadline - time.monotonic()
        if left <= 0:
            return None
        line = read_line(ser, left)
        if line is None:
            return None
        if accept(line):
            return line
        if log:
            log(f"(skipped: {line})")


def send_photo(ser, slot, data, tries=3, reply_timeout=1.0, on_chunk=None, log=None):
    """Send one JPEG as PHOTO_START, PHOTO_CHUNKs, PHOTO_END with stop-and-wait.

    Returns the board's 'ACK <slot> <W>x<H>' line.
    Raises NotArmed, or PhotoFailed(reason) (the caller may resend the whole photo)."""
    s = str(slot)

    def nak_reason(line):
        return line.split()[-1]

    # --- PHOTO_START: payload = total size (u32 LE) ---
    start = build_frame(PHOTO_START, slot, 0, struct.pack("<I", len(data)))
    for _ in range(tries):
        ser.write(start)
        line = wait_reply(ser, lambda l: l in (f"START_OK {s}",)
                          or l.startswith((f"ACK {s} ", f"NAK {s} ")), reply_timeout, log)
        if line is None:
            continue                                  # no reply: resend START
        if line.startswith("START_OK"):
            break
        if line.startswith("ACK"):
            return line                               # already stored on the board
        if line.endswith("NOT_ARMED"):
            raise NotArmed(line)
        raise PhotoFailed(nak_reason(line), line)
    else:
        raise PhotoFailed("NO_REPLY", "no START_OK")

    # --- PHOTO_CHUNKs: up to 4096 bytes each, wait for OK <slot> <seq> ---
    nchunks = (len(data) + CHUNK_MAX - 1) // CHUNK_MAX
    for seq in range(nchunks):
        payload = data[seq * CHUNK_MAX:(seq + 1) * CHUNK_MAX]
        frame = build_frame(PHOTO_CHUNK, slot, seq, payload)
        ok_line = f"OK {s} {seq}"
        for _ in range(tries):
            ser.write(frame)
            line = wait_reply(ser, lambda l: l == ok_line
                              or l.startswith((f"NAK {s} {seq} ", f"NAK {s} - ")), reply_timeout, log)
            if line == ok_line:
                break
            if line is None or (line.startswith(f"NAK {s} {seq} ") and not line.endswith(" SEQ")):
                continue      # lost, corrupted (CRC) or split (TIMEOUT) frame: resend this chunk
            raise PhotoFailed(nak_reason(line), line)  # SEQ, or photo-level "NAK s - ...": give up
        else:
            ser.write(build_frame(CANCEL, slot))
            raise PhotoFailed("NO_REPLY", f"chunk {seq} not acknowledged")
        if on_chunk:
            on_chunk(seq + 1, nchunks)

    # --- PHOTO_END: payload = CRC-32 of the whole file (u32 LE) ---
    end = build_frame(PHOTO_END, slot, 0, struct.pack("<I", zlib.crc32(data) & 0xFFFFFFFF))
    for _ in range(tries):
        ser.write(end)
        line = wait_reply(ser, lambda l: l.startswith((f"ACK {s} ", f"NAK {s} ")), reply_timeout, log)
        if line is None:
            continue
        if line.startswith("ACK"):
            return line
        raise PhotoFailed(nak_reason(line), line)
    raise PhotoFailed("NO_REPLY", "no ACK after PHOTO_END")
