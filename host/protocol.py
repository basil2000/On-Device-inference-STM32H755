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
