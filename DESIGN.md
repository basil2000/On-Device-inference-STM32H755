# Dual-Core Face Verification on STM32H755 — Design Document

**Course:** ENPM615 — Final Project
**Board:** NUCLEO-H755ZI-Q (STM32H755ZIT6: Cortex-M7 @ 400 MHz + Cortex-M4 @ 200 MHz; see 4.1)
**Host:** MacBook Pro webcam + Python 3 (OpenCV for capture only, pyserial)
**Last updated:** 2026-11-07

---

## 1. Overview

The user presses the blue button on the board to **arm** it. The user then takes **6 photos**
with our Python script on the Mac (`host/take_pic.py`): once the board is armed it opens the
webcam and takes the 6 photos in a quick burst, saves each camera frame as a JPEG and sends that
**JPEG file unchanged** over the USB cable to the board. Saving the frame as a JPEG (what any camera app does) is the
only thing the Mac does. It does **no image processing**: no grayscale, no resizing, no face finding.

On the board, all image work happens on-chip:

| Stage | Done by | What happens |
|-------|---------|--------------|
| 1. Receive | **Cortex-M4** | Receives the photo in 4 KB pieces and checks each piece for errors |
| 2. Decompress | **Hardware JPEG decoder** | Turns the compressed JPEG bytes back into real pixels |
| 3. Shrink | **Cortex-M4** | Keeps only brightness (grayscale) and averages the pixels down to **160×120**, stored in slot 0–5 |
| 4. Find face | **Cortex-M7** | Viola-Jones face detection (classical computer vision) |
| 5. Recognise | **Cortex-M7** | Crops the face to 64×64 and a small int8 CNN answers "is this me?" |
| 6. Decide | **Cortex-M7** | Majority vote over the 6 photos (≥ 4 yes → MATCH) |
| 7. Show | **Cortex-M4** | **Green LED blinks** = match, **red LED blinks** = no match, until the next button press; result also sent to the Mac |

### 1.1 Who does what

| Worker | Role | Why |
|--------|------|-----|
| **Cortex-M4** (200 MHz) | Input side: serial port, protocol, JPEG decoder control, shrinking, button, LEDs | Handles the steady flow of incoming data and stays responsive |
| **JPEG codec** (hardware block) | Decompression only | A dedicated circuit, much faster than doing it in software |
| **Cortex-M7** (400 MHz, FPU) | Analysis side: face detection + recognition | The fastest core does the heaviest maths, uninterrupted |

**Ownership rule:** every peripheral (GPIO, LEDs, button, USART3, JPEG codec) is controlled
**only by the M4**. The M7 only touches shared memory and the hardware semaphore (HSEM).

---

## 2. How It Works — Background

### 2.1 Programming the board vs. running it

These are two separate things:

**A. Programming (done once, before the demo).** We write the C firmware in STM32CubeIDE.
Clicking *Run* sends it over the USB cable to the **ST-LINK** chip (the small section of the
Nucleo near the USB connector). ST-LINK writes it into the STM32's **flash memory**, where
it stays after power-off.

**B. Running (every time a photo is taken).**

```
① take_pic.py (ours)     after ARMED, a burst of 6 webcam frames saved as photo0..5.jpg (1920×1080)
② take_pic.py (ours)     reads the file's bytes, sends them out the USB port
③ USB cable → ST-LINK    turns USB data into plain serial signals (TX/RX wires)
④ USART3 (STM32 serial)  receives the bytes
⑤ M4 firmware (ours)     feeds the bytes to the JPEG decoder, shrinks the result
⑥ RAM                    the small 160×120 image is stored in slot k
```

On the Mac, the board appears as a serial device such as `/dev/cu.usbmodem1234`. The same
USB cable does both jobs: programming and the serial link.

### 2.2 Flash vs. RAM

| | Flash (~2 MB) | RAM (~1 MB) |
|---|---|---|
| Holds | Program code, face-detector tables, CNN weights | Photos being processed, working buffers |
| Written | Once, when programming | Constantly while running |
| After power-off | Kept | Lost |

The photos are temporary, so they go in **RAM**.

### 2.3 A custom protocol on top of the serial port

A serial port is just a stream of bytes with no boundaries. So we define our **own rules**
(a protocol) that the Python script and the M4 firmware both follow:

1. The Mac first sends **PHOTO_START**: "a photo for slot 0 is coming, it is 312 456 bytes".
2. It then sends the JPEG in **4 KB pieces (CHUNKs)**, each with a sequence number and a
   **CRC** checksum. The board answers `OK` after each piece, and the Mac waits for it.
3. It ends with **PHOTO_END**, which carries a CRC of the whole file.
4. The board replies `ACK 0` once the photo is decoded and stored. Then the Mac sends the next photo.

```
Our custom protocol   ← we write this (START / CHUNK / END, OK / ACK / NAK, CRC)
Serial port (UART)    ← exists already: moves bytes
USB + ST-LINK         ← exists already
```

**Why pieces?** The board never holds the whole photo. It only holds about 8 KB of JPEG and
one small strip of decoded pixels at a time. The `OK` reply stops the Mac from sending too
fast. A corrupted piece is resent on its own (4 KB) instead of the whole photo.

### 2.4 What the JPEG decoder does

A `.jpg` file **does not contain pixels**. It is compressed, like a `.zip` for photos.

```
1920×1080 color photo = 6 220 800 bytes of pixels
the same photo as JPEG =   ~312 000 bytes            (≈ 20× smaller)
```

JPEG splits the image into 8×8-pixel squares. It stores each square as a short "recipe" of
numbers, not 64 pixel values. The decoder rebuilds the real pixels:

| Step | What happens | Analogy |
|------|--------------|---------|
| 1. Header | Reads photo size and decoding tables | Reading the instructions page |
| 2. Huffman decode | Unpacks short codes into numbers | Morse code → letters |
| 3. Dequantize | Scales numbers back up | Un-rounding the recipe |
| 4. Inverse DCT | Rebuilds each 8×8 square of pixels | Cooking from the recipe |

The output is pixel blocks in **YCbCr** form. **Y = brightness**, which is exactly the
grayscale image. **Cb and Cr = color**, and we ignore them. The STM32H755 has this decoder
as a **separate hardware block**. The M4 only starts it, feeds it bytes, and collects pixels.
**The decoder does not shrink.** It outputs full-size pixels, and the M4 shrinks them.

### 2.5 How much to shrink, and why 6 photos fit

| Size (grayscale, 1 byte/pixel) | 1 photo | 6 photos | Fits in ~1 MB RAM? |
|---|---|---|---|
| 1920×1080 (webcam original) | 2 MB | 12 MB | no, not even one |
| 640×480 | 300 KB | 1.8 MB | no |
| 320×240 | 75 KB | 450 KB | barely; leaves no room for face detection |
| **160×120 (chosen)** | **19 KB** | **115 KB** | yes |

Shrinking a 1920×1080 photo:
```
keep the centre 1440×1080 (4:3 shape, drops the empty left/right edges)
→ average every 9×9 block of pixels into 1 pixel → 160×120
```
A face in front of a MacBook ends up about 50–60 px tall at this size, which is enough for
detection and recognition. Six photos are kept because one bad photo (a blink or blur)
cannot change a 4-of-6 vote.

---

## 3. Requirements

### 3.1 Functional
| ID | Requirement |
|----|-------------|
| FR-1 | Pressing the user button (B1) while IDLE arms the board and clears all 6 slots. |
| FR-2 | After ARMED, the Mac script (`take_pic.py`) captures 6 webcam photos in a burst, saves each as a baseline JPEG, and sends each file **unmodified** to the next slot (0–5). |
| FR-3 | Photos are sent in ≤ 4 KB chunks. Each chunk has a CRC-32 and is acknowledged. The whole file is also CRC-checked. |
| FR-4 | The M4 decodes each JPEG with the **hardware JPEG codec**, uses only the Y (brightness) channel, and shrinks it to 160×120 by area averaging. |
| FR-5 | Photos of any size from 160×120 to 2400×1800 (after 4:3 centre crop) are accepted. Progressive JPEGs are rejected with a clear error. |
| FR-6 | After the 6th photo is stored, the M4 tells the M7 to start processing. |
| FR-7 | The M7 detects the face in each 160×120 image (Haar cascade), crops it, and resizes it to 64×64. |
| FR-8 | The M7 classifies each crop with the CNN. A photo with no detected face counts as a **NO** vote. |
| FR-9 | MATCH if ≥ 4 of 6 votes are yes. |
| FR-10 | MATCH → green LED (LD1) blinks. NO-MATCH → red LED (LD3) blinks. Error → red LED steady. The outcome stays until the next button press. The decision and face boxes are sent to the Mac. |
| FR-11 | Pressing the button while receiving cancels the session. 60 s with no data causes a timeout. |

### 3.2 Non-functional
| ID | Requirement |
|----|-------------|
| NFR-1 | Transfer of a ~300 KB photo ≤ 5 s at 921 600 baud. |
| NFR-2 | Decoding and shrinking keep up with the transfer (no extra wait after the last chunk beyond ~100 ms). |
| NFR-3 | Detection + classification ≤ 150 ms per photo on the M7. |
| NFR-4 | No dynamic memory allocation. Bare-metal, event-driven firmware, no RTOS. |
| NFR-5 | Vision code is portable C99 with no HAL calls, so the same source compiles on the Mac for testing. |

---

## 4. Hardware Resources

| Resource | Pin / Instance | Owner | Use |
|----------|---------------|-------|-----|
| LD1 Green | PB0 | M4 | MATCH indicator |
| LD2 Yellow | PE1 | M4 | Status (idle / receiving / busy) |
| LD3 Red | PB14 | M4 | NO-MATCH / error |
| B1 User button | PC13 (active high, EXTI13) | M4 | Arm / cancel |
| USART3 (ST-LINK VCP) | PD8 TX / PD9 RX | M4 | Mac link over the ST-LINK USB cable |
| DMA1 stream | — | M4 | USART3 RX into a ring buffer |
| **JPEG codec** | D1 domain, AHB3 | M4 | Hardware JPEG decompression (interrupt mode) |
| CRC unit | — | M4 | CRC-32 of chunks and of the whole file |
| HSEM | IDs 0, 1, 2 | Both | Inter-core signalling |
| FPU | — | M7 | Detector thresholds, resize |
| DWT cycle counter | — | Both | Timing each stage |
| SRAM1 / SRAM2 / SRAM3 / SRAM4 | D2 / D3 | see 5.1 | Image slots / M4 private / codec output / mailbox |

### 4.1 Clocks

The M7 sets the clocks at boot (`SystemClock_Config`, CubeMX) while the M4 waits in STOP.

| Clock | Source | Value |
|---|---|---|
| HSE | 8 MHz from the ST-LINK (MCO), **bypass** mode | 8 MHz |
| PLL1 | HSE ÷ 1 × 100 = 800 MHz VCO; P ÷ 2 | **400 MHz** SYSCLK |
| Cortex-M7 (D1CPRE ÷ 1) | SYSCLK | **400 MHz** |
| Cortex-M4, AXI, AHB (HPRE ÷ 2) | | **200 MHz** (also the JPEG codec) |
| APB1–4 (÷ 2 each) | | 100 MHz (timers 200 MHz) |
| PLL3 | HSE ÷ 1 × 44.2368 (FRACN 1940) = 353.894 MHz VCO; Q ÷ 12 | **29.4912 MHz** = 921 600 × 32 → USART3, BRR = 32, exact baud |
| Flash | 2 wait states | |

**Why 400/200 and not 480/240:** the board powers the core with the on-chip **SMPS** (direct
SMPS supply, the board's wiring). In that supply mode the highest voltage scale **VOS0** is not
available, so the limit is **VOS1: 400 MHz (M7), 200 MHz (AXI/AHB, M4), 100 MHz (APB)**.
480 MHz would need the LDO supply, i.e. different solder bridges on the board; a supply
setting that does not match the board's wiring can leave the chip unbootable, so the supply
configuration (`PWR_DIRECT_SMPS_SUPPLY`) is never changed.

Measured: a 1920×1080 photo (242 KB) takes 3.0 s end to end, 79 KB/s, close to the link limit
of 921 600 baud (~92 KB/s raw, ~83 KB/s with stop-and-wait). At 64 MHz it took 6.0 s because
the M4 could not keep up with the JPEG codec interrupt.

---

## 5. Memory Map & Shared Data

### 5.1 Placement

| Region | Address | Size | Contents |
|--------|---------|------|----------|
| Flash bank 1 | 0x0800_0000 | 1 MB | M7 code + Haar cascade tables (~114 KB) + CNN weights (4 KB) + X-CUBE-AI runtime (~32 KB); 163 KB in total |
| Flash bank 2 | 0x0810_0000 | 1 MB | M4 code |
| DTCM | 0x2000_0000 | 128 KB | M7 stack (+ heap), from the top down |
| AXI SRAM | 0x2400_0000 | 512 KB | M7 variables, vision buffers and CNN buffers (~305 KB, see 5.2) |
| **SRAM1** | 0x3000_0000 | 128 KB | **6 image slots** (6 × 19 200 B = 115 200 B), shared with M7 |
| SRAM2 | 0x3002_0000 | 128 KB | M4 private: UART ring, chunk buffers, shrink accumulators, stack |
| SRAM3 | 0x3004_0000 | 32 KB | M4: JPEG decoder output buffers |
| SRAM4 | 0x3800_0000 | 64 KB | Shared control block (mailbox) |

### 5.2 RAM budget

| Item | Where | Size |
|------|-------|------|
| 6 slots × 160×120 | SRAM1 | 115.2 KB |
| UART DMA ring buffer (holds ~3 whole frames, see below) | SRAM2 | 16 KB |
| Chunk buffers (2 × 4 KB) | SRAM2 | 8 KB |
| Shrink accumulators: sum u16 + count u8 per output pixel | SRAM2 | 57.6 KB |
| Crop/scale lookup tables (`xmap`, `ymap`) | SRAM2 | ~4.2 KB |
| M4 stack + data | SRAM2 | ~16 KB |
| JPEG output buffers (2 × 12 288 B) | SRAM3 | 24.6 KB |
| M7 vision buffers: 2 integral images with 161-entry rows (156 KB), hit list + grouping arrays for up to 2048 hits (90 KB), pyramid level (19 KB), copy of the slot (19 KB) | AXI SRAM | ~286 KB |
| CNN: activation buffer (incl. its 4 KB input) 9.7 KB + runtime 5 KB + 64×64 crop 4 KB | AXI SRAM | ~19 KB |
| M7 stack + heap | DTCM | 4 KB reserved (heap/stack check), the rest of DTCM free |
| **Total** | | **≈ 550 KB of ~1 MB** |

Section 14 lists every buffer one by one, with its address, who writes and reads it, and
the sizes of the CNN model and the face-detector tables.

The hit list is sized generously (a 160×120 photo gives about 100 raw hits); it can
shrink if the CNN needs the room.

The accumulator limit is 15 × 15 source pixels per output pixel, so 225 × 255 = 57 375
fits in u16. That covers photos up to 2400×1800 after the 4:3 crop.

The UART ring is sized by the protocol, not by CPU speed: with stop-and-wait at most one
frame (≤ 4108 B) is in flight, plus one resend after a timeout. A 2 KB ring covers only
22 ms of data at 921 600 baud and overflowed while the JPEG codec interrupt (interrupt
mode moves one 32-bit word per FIFO event) held the main loop up; 16 KB can never overflow.

### 5.3 Cache coherency

The M7 has a D-cache and the M4 does not.
- The M7's **MPU** marks SRAM4 (control block) as non-cacheable, shareable.
- Before reading a slot, the M7 calls `SCB_InvalidateDCache_by_Addr()` on it.
  Verified by experiment (M6): with the invalidate removed, a second job with the photos in
  reverse order gave wrong checksums for 3 of 6 slots (stale 32-byte lines from the first
  job left scattered in the 16 KB D-cache); with it, 6 of 6 match.
- Both cores put a `__DMB()` between writing data and raising an HSEM notification.

### 5.4 Shared structures (`firmware/Common/Inc/shared.h`)

```c
#define FRAME_W        160
#define FRAME_H        120
#define FRAME_BYTES    (FRAME_W * FRAME_H)    /* 19200 */
#define NUM_SLOTS      6
#define CROP_SIZE      64
#define VOTE_THRESHOLD 4
#define CHUNK_MAX      4096

#define HSEM_CM7_READY  0   /* M7 -> M4 */
#define HSEM_JOB        1   /* M4 -> M7 */
#define HSEM_RESULT     2   /* M7 -> M4 */

typedef enum { JOB_NONE = 0, JOB_PENDING, JOB_RUNNING, JOB_DONE, JOB_ERROR } job_status_t;
typedef enum { DEC_NONE = 0, DEC_MATCH, DEC_NO_MATCH } decision_t;

typedef struct { uint8_t found, x, y, w, h; } face_box_t;   /* 160x120 coords */

/* SRAM1 0x3000_0000 (not used by the M4 linker script; see 5.1) */
typedef struct { uint8_t px[NUM_SLOTS][FRAME_BYTES]; } frame_store_t;
#define FRAME_STORE  ((frame_store_t *) 0x30000000UL)

/* SRAM4 0x3800_0000, non-cacheable on M7 */
typedef struct {
    volatile uint32_t     magic;            /* 0xFACEFACE */
    volatile uint32_t     cm7_ready;
    volatile uint32_t     session_id;       /* M4: +1 on arm / cancel / error; starts at 1 (7.10) */
    volatile uint8_t      slot_valid_mask;  /* bit i = slot i stored, current session */
    volatile uint16_t     src_w[NUM_SLOTS], src_h[NUM_SLOTS];  /* original photo size */
    volatile job_status_t status;
    volatile decision_t   decision;
    volatile uint8_t      yes_votes;
    volatile face_box_t   box[NUM_SLOTS];
    volatile int8_t       score_q[NUM_SLOTS];
    volatile uint32_t     detect_cycles[NUM_SLOTS];
    volatile uint32_t     classify_cycles[NUM_SLOTS];
    volatile uint32_t     res_sid[NUM_SLOTS];  /* M7: session of box/score/cycles [i] */
    volatile uint32_t     result_sid;          /* M7: session of decision/votes/status */
    volatile uint32_t     m7_discards;         /* M7: results dropped, session changed */
} shared_ctrl_t;
#define SHARED_CTRL  ((shared_ctrl_t *) 0x38000000UL)   /* the M7 clears it before waking the M4 */
```

### 5.5 Inter-core signalling (HSEM)

The receiver enables the HSEM notification interrupt for a semaphore ID. The sender does
`HAL_HSEM_FastTake(id)` and then `HAL_HSEM_Release(id, 0)`, which fires
`HAL_HSEM_FreeCallback()` on the receiver. The data lives in `shared_ctrl_t`, and the HSEM
is only a doorbell.

| ID | Direction | Rung when |
|----|-----------|-----------|
| 0 `HSEM_CM7_READY` | M7 → M4 | the M7 has finished INIT (also the CubeMX boot sync) |
| 1 `HSEM_JOB` | M4 → M7 | after **every** stored photo: "go and look" (pipelined, 7.10) |
| 2 `HSEM_RESULT` | M7 → M4 | all 6 photos of the current session are processed and decided |

A pending notification is a single flag, so the M7 never counts doorbells: each wake-up scans
the slots (7.10). Data is always written first, then `__DMB()`, then the bit or stamp that
publishes it, then the doorbell.

---

## 6. Host ↔ Board Protocol (USART3, 921 600 8N1)

### 6.1 Mac → Board: binary frames

Every frame has the same layout:

| Offset | Field | Size | Notes |
|--------|-------|------|-------|
| 0 | SOF1 | 1 | `0xA5` |
| 1 | SOF2 | 1 | `0x5A` |
| 2 | TYPE | 1 | see below |
| 3 | SLOT | 1 | 0–5 |
| 4 | SEQ | 2 | chunk number (u16 LE), 0 for other types |
| 6 | LEN | 2 | payload length (u16 LE), ≤ 4096 |
| 8 | PAYLOAD | LEN | |
| 8+LEN | CRC32 | 4 | CRC-32 (IEEE, = Python `zlib.crc32`) over bytes 2 … 7+LEN, u32 LE |

| TYPE | Name | Payload |
|------|------|---------|
| `0x01` | PHOTO_START | u32 total JPEG size in bytes |
| `0x02` | PHOTO_CHUNK | up to 4096 bytes of the JPEG file, in order |
| `0x03` | PHOTO_END | u32 CRC-32 of the **whole** JPEG file |
| `0x04` | CANCEL | — |
| `0x05` | PING | — |
| `0x06` | DUMP | — (debug: board sends back slot's 160×120 pixels) |

### 6.2 Board → Mac: ASCII lines (`\n` terminated)

| Message | Meaning |
|---------|---------|
| `READY` / `PONG` | Board up / reply to PING |
| `ARMED` | Button pressed, ready for photo 0 |
| `START_OK <slot>` | Decoder started, send chunks |
| `OK <slot> <seq>` | Chunk received and accepted. Send the next one. |
| `ACK <slot> <W>x<H>` | Photo fully decoded, shrunk and stored (reports original size) |
| `NAK <slot> <seq\|-> <reason>` | Rejected. Reasons: `CRC`, `SEQ`, `HDR`, `TIMEOUT`, `NOT_ARMED`, `BUSY`, `FORMAT` (e.g. progressive), `TOO_LARGE`, `JPEG` (decode error), `FILECRC`, `EMPTY` (DUMP of a slot with no photo) |
| `DUMP <slot> 19200` + raw bytes | Debug image readback |
| `FACE <slot> <x> <y> <w> <h> <score>` / `FACE <slot> NONE` | Result per photo, 6 lines after the job: face box in 160×120 coordinates and the CNN's int8 output `score` (−128…127, P(me) = (score + 128) / 256) |
| `TIME <slot> <detect µs> <classify µs>` | M7 time for the photo (DWT cycle counter / 400): detection, then crop + CNN; 6 lines after the FACE lines |
| `RESULT <MATCH\|NO_MATCH> <yes>/6` | Final decision, after the TIME lines |
| `CANCELLED` / `ERR <reason>` | Session ended early |

### 6.3 Rules
- **Chunk sizes:** every chunk except the last of a photo is a multiple of 4 bytes (the Mac
  always sends 4096). The JPEG HAL feeds the codec in 32-bit words and trims odd-sized
  input buffers; the board feeds a photo's last 1–3 bytes to the codec separately.
- **Stop-and-wait:** the Mac sends one chunk, then waits for `OK` (1 s timeout, 3 tries).
  The board only sends `OK` when it has a free chunk buffer, which gives automatic flow control.
- **Duplicates:** if `OK` is lost and the Mac resends the same chunk (same SEQ), the board
  replies `OK` again **but does not feed it to the decoder twice**. The decoder cannot "undo" data.
- **Photos in order:** slot must equal the number of photos already stored. A `PHOTO_START`
  for a slot that is already stored gets `ACK` again, so a lost ACK is harmless.
- **Whole-photo retry:** on `NAK … JPEG` or `FILECRC`, the Mac restarts that photo from
  PHOTO_START (at most 2 times).
- **Timing:** a 300 KB photo is ~77 chunks. 300 KB × 10 bits / 921 600 baud ≈ 3.3 s, plus about
  77 × 3 ms of turnaround ≈ **3.6 s per photo**.

---

## 7. Finite State Machines

All M4 logic is **event-driven and run-to-completion**. ISRs (UART/DMA, EXTI, JPEG, HSEM,
SysTick) only push events into a ring queue. `main()` pops one event at a time and passes
it to the FSMs.

```
ISRs → event queue → dispatcher → { Session, Parser, Photo-RX/Decode, Button, LED }
```

M4 interrupt priorities (NVIC2, 4 bits pre-emption, lower = more urgent). Every handler only
pushes an event, so they rarely compete; the data path still comes first:

| Priority | Interrupts | Why |
|---|---|---|
| 0 | SysTick | HAL time base (`HAL_GetTick`) |
| 1 | DMA1 Stream 0, USART3 | serial receive: errors must restart reception quickly |
| 2 | HSEM2, JPEG | messages from the M7; codec FIFO handling |
| 3 | EXTI15_10 (button) | a person is the slowest source |

| FSM | Core | Purpose |
|-----|------|---------|
| FSM-1 Session | M4 | Overall session control |
| FSM-2 Frame Parser | M4 | Byte-level protocol decoding |
| FSM-3 Photo Receive & Decode | M4 | One photo: chunks → JPEG codec → shrink → slot |
| FSM-4 Button Debouncer | M4 | Clean button events |
| FSM-5 LED Indicator | M4 | LED patterns |
| FSM-6 Job Controller | M7 | Job lifecycle on the compute core |
| FSM-7 Vision Pipeline | M7 | Per photo: detect → crop → classify |
| FSM-8 Host App | Mac | Capture, send, retry, display |

### 7.1 FSM-1 — M4 Session (main controller)

```mermaid
stateDiagram-v2
    [*] --> BOOT
    BOOT --> WAIT_CM7 : peripherals initialised
    WAIT_CM7 --> IDLE : EV_CM7_READY / send READY
    WAIT_CM7 --> ERROR : 3 s timeout / ERR CM7

    IDLE --> ARMED : EV_BTN / n=0, clear slots, new session_id, send ARMED
    IDLE --> IDLE : photo frame / NAK NOT_ARMED

    ARMED --> ARMED : photo frame / pass to FSM-3
    ARMED --> ARMED : EV_PHOTO_OK [n<5] / publish slot n, ring HSEM_JOB, n++
    ARMED --> ARMED : EV_PHOTO_FAIL / wait for Mac to resend
    ARMED --> PROC_WAIT : EV_PHOTO_OK [n==5] / publish slot 5, ring HSEM_JOB
    ARMED --> IDLE : EV_BTN or CANCEL / abort decoder, retire session, send CANCELLED
    ARMED --> ERROR : 60 s no data / retire session, ERR TIMEOUT

    PROC_WAIT --> SHOW_RESULT : EV_RESULT [DONE, result_sid ok] / send FACE lines + RESULT
    PROC_WAIT --> ERROR : EV_RESULT [ERROR] or 5 s timeout
    PROC_WAIT --> PROC_WAIT : photo frame / NAK BUSY
    PROC_WAIT --> PROC_WAIT : EV_BTN / ignored

    SHOW_RESULT --> IDLE : 5 s elapsed
    SHOW_RESULT --> ARMED : EV_BTN / new session
    ERROR --> IDLE : 3 s elapsed
    ERROR --> ARMED : EV_BTN / new session
```

| # | Current | Event | Guard | Action | Next |
|---|---------|-------|-------|--------|------|
| 1 | BOOT | init done | — | init GPIO, USART3+DMA, CRC, JPEG codec, HSEM notify IDs 0, 2; `session_id` = 1 | WAIT_CM7 |
| 2 | WAIT_CM7 | EV_CM7_READY | `cm7_ready==1` | send `READY` | IDLE |
| 3 | WAIT_CM7 | EV_TICK | t > 3 s | send `ERR CM7` | ERROR |
| 4 | IDLE | EV_BTN | — | n=0, `slot_valid_mask=0`, `__DMB()`, `session_id++`, send `ARMED` | ARMED |
| 5 | IDLE | PHOTO_* frame | — | send `NAK <slot> - NOT_ARMED` | IDLE |
| 6 | ARMED | PHOTO_* frame | — | forward to FSM-3, reset inactivity timer | ARMED |
| 7 | ARMED | EV_PHOTO_OK | n < 5 | `__DMB()`, set bit n, `__DMB()`, ring `HSEM_JOB` (the M7 starts on this photo), n++ | ARMED |
| 8 | ARMED | EV_PHOTO_FAIL | — | (FSM-3 already sent NAK) | ARMED |
| 9 | ARMED | EV_PHOTO_OK | n == 5 | as #7 for slot 5 | PROC_WAIT |
| 10 | ARMED | EV_BTN / CANCEL | — | FSM-3 abort, retire the session (`slot_valid_mask=0`, `__DMB()`, `session_id++`), send `CANCELLED` | IDLE |
| 11 | ARMED | EV_TICK | idle > 60 s | FSM-3 abort, retire the session, send `ERR TIMEOUT` | ERROR |
| 12 | PROC_WAIT | EV_RESULT | `result_sid == session_id`, DONE | send 6 × `FACE …`, 6 × `TIME …`, `RESULT …`, LED ← decision. A result of another session is ignored. | SHOW_RESULT |
| 13 | PROC_WAIT | EV_RESULT / EV_TICK | ERROR or t > 5 s | retire the session, send `ERR PROC` | ERROR |
| 14 | PROC_WAIT | PHOTO_* frame | — | send `NAK <slot> - BUSY` | PROC_WAIT |
| 15 | PROC_WAIT | EV_BTN | — | ignored: only the last photo is left on the M7 (~0.15 s) | PROC_WAIT |
| 16 | SHOW_RESULT | EV_TICK | t > 5 s | — | IDLE |
| 17 | SHOW_RESULT | EV_BTN | — | same as #4 | ARMED |
| 18 | ERROR | EV_TICK | t > 3 s | — (red LED stays on) | IDLE |
| 18b | ERROR | EV_BTN | — | same as #4 (one press starts again) | ARMED |

---

### 7.2 FSM-2 — M4 Frame Parser (byte level)

The parser reads bytes from the UART DMA ring buffer. The payload is copied into a free
**chunk buffer**, and it is only passed on if the CRC matches.

```mermaid
stateDiagram-v2
    [*] --> HUNT_SOF1
    HUNT_SOF1 --> HUNT_SOF2 : byte == 0xA5
    HUNT_SOF1 --> HUNT_SOF1 : other byte
    HUNT_SOF2 --> HEADER : byte == 0x5A / crc_init
    HUNT_SOF2 --> HUNT_SOF1 : other byte
    HEADER --> HEADER : collect bytes 2..7
    HEADER --> PAYLOAD : header valid and LEN>0 / dst = free chunk buffer
    HEADER --> CRC : header valid and LEN==0
    HEADER --> HUNT_SOF1 : header invalid / EV_FRAME_BAD HDR
    PAYLOAD --> PAYLOAD : byte / copy to dst, crc_update
    PAYLOAD --> CRC : LEN bytes received
    CRC --> HUNT_SOF1 : CRC match / emit EV_FRAME type slot seq buf
    CRC --> HUNT_SOF1 : CRC mismatch / EV_FRAME_BAD CRC
    HEADER --> HUNT_SOF1 : 100 ms gap / EV_FRAME_BAD TIMEOUT
    PAYLOAD --> HUNT_SOF1 : 100 ms gap / EV_FRAME_BAD TIMEOUT
    CRC --> HUNT_SOF1 : 100 ms gap / EV_FRAME_BAD TIMEOUT
```

**Header check:** `TYPE ∈ 1..6`, `SLOT < 6`, `LEN ≤ 4096`, and `LEN == 4` for START and END.
A failed check sends the parser back to HUNT_SOF1, so it resyncs on the next `A5 5A`.

---

### 7.3 FSM-3 — M4 Photo Receive & JPEG Decode (one photo)

This FSM connects three things: chunks arriving from the Mac, the **hardware JPEG codec**,
and the **shrink** step.

**How the M4 talks to the JPEG codec (HAL interrupt mode):**

| Codec callback (ISR) | Meaning | What the ISR does |
|----------------------|---------|-------------------|
| `HAL_JPEG_GetDataCallback` | "I finished this input piece, give me more" | If the next chunk is ready, hand it over. Otherwise pause input and post `EV_JPEG_NEED_DATA`. |
| `HAL_JPEG_InfoReadyCallback` | "I read the header" (width, height, color format) | post `EV_JPEG_INFO` |
| `HAL_JPEG_DataReadyCallback` | "An output buffer is full of pixel blocks" | pause output, post `EV_JPEG_DATA(buf)` |
| `HAL_JPEG_DecodeCpltCallback` | "Whole image decoded" | post `EV_JPEG_DONE` |
| `HAL_JPEG_ErrorCallback` | Decode failure | post `EV_JPEG_ERR` |

The shrinking itself runs in the main loop on `EV_JPEG_DATA`, not inside the ISR. Then the
buffer is given back and output resumes. Two output buffers (ping-pong) let the codec fill
one while the M4 shrinks the other.

```mermaid
stateDiagram-v2
    [*] --> NO_PHOTO
    NO_PHOTO --> WAIT_INFO : START [slot==n, size ok] / reset file CRC, send START_OK (codec starts with chunk 0)
    NO_PHOTO --> NO_PHOTO : START [slot<n] / resend ACK (already stored)
    NO_PHOTO --> NO_PHOTO : START [slot>n] / NAK SEQ
    WAIT_INFO --> WAIT_INFO : CHUNK [seq ok] / feed codec, send OK
    WAIT_INFO --> DECODING : EV_JPEG_INFO [supported and size ok] / build xmap and ymap
    WAIT_INFO --> FAILED : EV_JPEG_INFO [unsupported or too large]
    DECODING --> DECODING : CHUNK [seq==expected] / feed codec, send OK when buffer free
    DECODING --> DECODING : CHUNK [seq==expected-1] / resend OK only
    DECODING --> DECODING : EV_JPEG_DATA / add Y pixels to accumulators, return buffer
    DECODING --> DRAINING : END [file CRC ok]
    DECODING --> FAILED : END [file CRC bad] or EV_JPEG_ERR or 10 s gap
    DRAINING --> DRAINING : EV_JPEG_DATA / add Y pixels to accumulators
    DRAINING --> FINALIZE : EV_JPEG_DONE
    DRAINING --> FAILED : EV_JPEG_ERR
    FINALIZE --> NO_PHOTO : slot = sum / count, send ACK n WxH, emit EV_PHOTO_OK
    FAILED --> NO_PHOTO : abort codec, send NAK reason, emit EV_PHOTO_FAIL
```

| # | Current | Event | Guard | Action | Next |
|---|---------|-------|-------|--------|------|
| 1 | NO_PHOTO | START | slot == n, size ≤ 4 MB | expected_seq = 0, running file CRC reset, send `START_OK n`. The codec is started by chunk 0 (`HAL_JPEG_Decode_IT()` needs input data); accumulators are cleared on EV_JPEG_INFO | WAIT_INFO |
| 2 | NO_PHOTO | START | slot < n | send `ACK slot …` again | NO_PHOTO |
| 3 | WAIT_INFO / DECODING | CHUNK | seq == expected | update file CRC, give chunk to codec (resume input), expected++, send `OK` once a chunk buffer is free | same |
| 4 | WAIT_INFO / DECODING | CHUNK | seq == expected − 1 | send `OK` only (duplicate) | same |
| 5 | WAIT_INFO / DECODING | CHUNK | other seq | send `NAK n seq SEQ` | same |
| 6 | WAIT_INFO | EV_JPEG_INFO | baseline, 4:3 crop height between 120 and 1800 | compute crop, build `xmap[]`, `ymap[]`, store `src_w/h` | DECODING |
| 7 | WAIT_INFO | EV_JPEG_INFO | otherwise | reason = `FORMAT` / `TOO_LARGE` | FAILED |
| 8 | DECODING / DRAINING | EV_JPEG_DATA | — | walk MCUs, add each Y pixel to `sum[ymap][xmap]`, `count++`, return buffer, resume output | same |
| 9 | DECODING | END | file CRC matches | — | DRAINING |
| 10 | DECODING | END / EV_JPEG_ERR / gap | CRC mismatch, error, or 10 s | reason = `FILECRC` / `JPEG` / `TIMEOUT` | FAILED |
| 11 | DRAINING | EV_JPEG_DONE | — | — | FINALIZE |
| 11b | DRAINING | EV_TICK | > 3 s after END | reason = `JPEG` (all data in, codec never finished) | FAILED |
| 12 | FINALIZE | (entry) | — | `slot[y][x] = sum / count` for all 19 200 pixels, send `ACK n WxH`, emit EV_PHOTO_OK | NO_PHOTO |
| 13 | FAILED | (entry) | — | `HAL_JPEG_Abort()`, send `NAK n - <reason>`, emit EV_PHOTO_FAIL | NO_PHOTO |

**The shrink math (area averaging):**
```
From the JPEG header: W × H (e.g. 1920 × 1080)
4:3 centre crop:      if W·3 ≥ H·4:  ch = H, cw = H·4/3, x0 = (W−cw)/2, y0 = 0
                      else:          cw = W, ch = W·3/4, y0 = (H−ch)/2, x0 = 0
Lookup tables:        xmap[x] = (x − x0)·160 / cw   (or "skip" if outside the crop)
                      ymap[y] = (y − y0)·120 / ch
For every decoded Y pixel p at (x, y):  sum[ymap[y]][xmap[x]] += p;  count[...]++
Finally:              out = sum / count
```
For 1920×1080: crop 1440×1080 at x0 = 240, and every output pixel averages 9 × 9 = 81 source pixels.

**Reading Y from the codec output:** pixels come out in **MCUs** (minimum coded units),
left to right and top to bottom. For the usual 4:2:0 color JPEG, one MCU is 16×16 pixels
= 4 Y blocks (8×8 each: top-left, top-right, bottom-left, bottom-right) + 1 Cb + 1 Cr
= 384 bytes. We read the 4 Y blocks and skip Cb/Cr. The output buffer size (12 288 B) is a
multiple of every MCU size (64, 192, 256, 384 B), so an MCU never splits across buffers.

---

### 7.4 FSM-4 — M4 Button Debouncer

```mermaid
stateDiagram-v2
    [*] --> RELEASED
    RELEASED --> DEBOUNCE : EXTI13 rising edge / t0 = now
    DEBOUNCE --> PRESSED : 30 ms elapsed and pin high / emit EV_BTN
    DEBOUNCE --> RELEASED : 30 ms elapsed and pin low (bounce)
    PRESSED --> RELEASED : pin low for 30 ms
```

---

### 7.5 FSM-5 — M4 LED Indicator

The session controller picks a pattern when it enters a state (`session_fsm.c`, `show()`);
`led_fsm.c` runs it without blocking. The **outcome stays until the next blue-button press**,
also after the session has gone back to IDLE, so the board always shows the last answer.

| Pattern | Set by session state | Green LD1 | Yellow LD2 | Red LD3 |
|---------|---------------------|-----------|------------|---------|
| `PAT_BOOT` | WAIT_CM7 (a fraction of a second) | off | off | off |
| `PAT_READY` | IDLE after power-up / reset, or after a cancelled session | **on** | off | off |
| `PAT_ARMED` | ARMED | off | **on**, off for 40 ms when a chunk arrives | off |
| `PAT_BUSY` | PROC_WAIT (~0.7 s) | off | **4 Hz blink** | off |
| `PAT_MATCH` | SHOW_RESULT (MATCH), then IDLE | **2 Hz blink** | off | off |
| `PAT_NOMATCH` | SHOW_RESULT (NO_MATCH), then IDLE | off | off | **2 Hz blink** |
| `PAT_ERROR` | ERROR, then IDLE | off | off | **on** |

Steady and blinking are kept apart on purpose: green steady = ready, green blinking = you;
red blinking = someone else, red steady = something went wrong. Normal use after the first
session: last outcome → blue → yellow → yellow blinking → new outcome. Green steady comes back
only after a reset or a cancelled session (blue pressed while armed).

```mermaid
stateDiagram-v2
    [*] --> LED_ON_PHASE : led_init / PAT_BOOT
    LED_ON_PHASE --> LED_OFF_PHASE : t >= on_ms [blinking pattern] / write OFF mask
    LED_OFF_PHASE --> LED_ON_PHASE : t >= off_ms / write ON mask
    LED_ON_PHASE --> LED_ON_PHASE : new pattern / write its ON mask, t = 0
    LED_OFF_PHASE --> LED_ON_PHASE : new pattern / write its ON mask, t = 0
```

---

### 7.6 FSM-6 — M7 Job Controller

```mermaid
stateDiagram-v2
    [*] --> BOOT
    BOOT --> INIT : clocks + MPU configured, M4 released
    INIT --> SELF_TEST : cascade tables checked, CNN init OK
    INIT --> FAULT : init error
    SELF_TEST --> READY : golden image gives expected box and score
    SELF_TEST --> FAULT : mismatch
    READY --> WAIT_JOB : cm7_ready=1, ring HSEM_CM7_READY
    WAIT_JOB --> WAIT_JOB : no event / WFI sleep
    WAIT_JOB --> SCAN : EV_JOB (HSEM_JOB, after every stored photo)
    SCAN --> PROCESS : slot i stored and res_sid[i] != session_id
    PROCESS --> SCAN : result stamped with its session (or discarded)
    SCAN --> DECIDE : all 6 res_sid == session_id, not yet published
    SCAN --> WAIT_JOB : nothing to do
    DECIDE --> PUBLISH : decision = yes_votes>=4 ? MATCH : NO_MATCH
    PUBLISH --> WAIT_JOB : status=DONE, DMB, result_sid, ring HSEM_RESULT
    FAULT --> FAULT : status=ERROR, cm7_ready=0, halt
```

| # | Current | Event / Condition | Action | Next |
|---|---------|-------------------|--------|------|
| 1 | BOOT | reset | 400 MHz clocks (4.1), MPU, I/D-cache on, release M4 | INIT |
| 2 | INIT | `ai_face_create_and_init()` OK | — | SELF_TEST |
| 3 | SELF_TEST | golden 160×120 image → expected box (±1 px) and score (±1) | — (done from the Mac instead, see notes) | READY |
| 4 | READY | — | `cm7_ready=1`, `__DMB()`, ring HSEM 0, enable notify on HSEM 1 | WAIT_JOB |
| 5 | WAIT_JOB | HSEM 1 notification | — | SCAN |
| 6 | SCAN | a stored slot i with `res_sid[i] != session_id` | — | PROCESS(i) |
| 7 | PROCESS(i) | — | invalidate slot i cache, copy it, re-check the session (else discard), run FSM-7 on the copy, re-check, store box, score, cycles, `__DMB()`, `res_sid[i] = s` | SCAN |
| 8 | SCAN → DECIDE | all 6 stamped with the current session, `result_sid` not | majority vote | PUBLISH |
| 9 | PUBLISH | session unchanged | `status=DONE`, `__DMB()`, `result_sid = s`, `__DMB()`, ring HSEM 2 | WAIT_JOB |

Implementation notes (`CM7/Core/Src/job_fsm.c`):
- **Pipelined (7.10):** `run_jobs()` (SCAN), `process_slot()` (PROCESS), `publish()`
  (DECIDE + PUBLISH). The M7 processes each photo while the next one arrives.
- INIT creates the X-CUBE-AI network `face`. If that fails the M7 never
  sets `cm7_ready`, so the M4 reports `ERR CM7` (FAULT). PROCESS runs all of FSM-7 on one
  slot: copy the slot into M7 memory (AXI SRAM, cached, because the detector reads it many
  times), EQUALIZE, DETECT + GROUP, keep the largest face, CROP + NORMALIZE, CLASSIFY
  (`score_q[i]`; -128 when there is no face). Times: `detect_cycles[i]`,
  `classify_cycles[i]`. DECIDE: a photo votes "me" if it has a face and
  `score_q >= FACE_THRESHOLD_Q` (`CM7/Core/Inc/face_model.h`, written by
  `ml/export_tflite.py`); MATCH if `yes_votes >= 4`.
- **SELF_TEST is done from the Mac** (`tools/check_board_cnn.py`): the board's boxes and
  scores for 6 real photos must equal what the Mac computes from DUMPs of the same slots
  with the same C code and the TFLite int8 model. This tests more than one stored golden
  image could, and keeps face crops out of the firmware.
- (M6 checked the hand-over with a CRC-32 of each slot: ~763 µs per slot.)
- The M7 enables the **D2 SRAM1 clock** before reading the slots.
- WAIT_JOB sleeps with `WFI`. `HAL_DBGMCU_EnableDBGSleepMode()` keeps the debug clocks
  running in sleep; without it the programmer / debugger cannot reach the M7.
- Caches: since X-CUBE-AI was added, CubeMX switches the I- and D-cache on at the very
  start of `main()` (its "CPU cache" option, set by X-CUBE-AI). ST's own templates do the
  same; the boot-sync wait still has plenty of time. `job_mpu_and_caches()` then sets up
  the MPU (SRAM4 non-cacheable) and cleans + invalidates the D-cache, so no line cached
  before the MPU setup survives. Its own cache-enable calls return at once.

---

### 7.7 FSM-7 — M7 Vision Pipeline (per 160×120 image)

```mermaid
stateDiagram-v2
    [*] --> EQUALIZE
    EQUALIZE --> INTEGRAL : histogram-equalised copy
    INTEGRAL --> DETECT : integral + squared integral built
    DETECT --> GROUP : at least 1 candidate window
    DETECT --> NO_FACE : 0 candidates
    GROUP --> CROP : best group has >= 3 neighbours
    GROUP --> NO_FACE : no group survives
    CROP --> NORMALIZE : box + 15% margin, bilinear resize to 64x64
    NORMALIZE --> CLASSIFY : equalise crop, u8 to int8
    CLASSIFY --> [*] : score, vote = score >= threshold
    NO_FACE --> [*] : found=0, score=-128, vote = NO
```

| Stage | What it does | Est. cost on the M7 |
|-------|--------------|---------------------|
| EQUALIZE | Histogram → lookup table remap. Evens out lighting. | < 1 ms |
| INTEGRAL | `ii` and `ii_sq` in one pass, so any rectangle sum takes 4 reads | < 1 ms |
| DETECT | Viola-Jones sliding window (below) | **measured 82–128 ms** for faces at webcam distance (31–43 px); **146–192 ms** for 71–77 px faces (LFW photos), because more windows pass the early stages. See below. |
| GROUP | Merge overlapping hits, keep the biggest group (≥ 3 hits) | < 1 ms |
| CROP | Square around the box, grown by 15 % of its side on every side, bilinear resize to 64×64 (integer maths; pixels outside the image repeat the edge). `Common/vision/crop.c`, also used on the Mac to make the training crops | < 1 ms |
| NORMALIZE | Equalise crop (inside `vj_crop`), u8 → int8 (`x − 128`) | < 1 ms |
| CLASSIFY | X-CUBE-AI `ai_face_run()`, 205 554 MACC | **measured 3.0 ms** (M10) |

**Viola-Jones cascade evaluation** (`firmware/Common/vision/haar_detect.c`, implemented the
way OpenCV 4 `CascadeClassifier::detectMultiScale` works, so the boxes can be checked against it)
```
model: OpenCV haarcascade_frontalface_default (24x24 window, 25 stages, 2913 stumps),
       converted to C tables by tools/cascade_to_c.py (~114 KB of flash); each stump
       carries its 2-3 rectangles as integral-image corner offsets (rows of 161 entries)
equalise the 160x120 image (same algorithm as cv::equalizeHist)
for factor f = 1, 1.1, 1.1^2, ...:                 # image pyramid
    window = round(24 f); skip if < min_size (24), stop when larger than the image
    shrink the image to round(160/f) x round(120/f) (bilinear), build ii and ii_sq
    for each 24x24 position (step 2 px, 1 px once f >= 2):
        norm = 1 / sqrt(484 * sumsq - sum^2) over the inner 22x22   # lighting
        for each of the 25 stages:
            total = sum of stumps: (sum of weight * rectangle sum) * norm < thr ? left : right
            if total < stage threshold: reject window  # most windows end in stages 0-1
        all stages passed: hit at (round(x f), round(y f), window)
group overlapping hits (cv::groupRectangles, eps 0.2), keep groups of > 3 hits
```
Parameters: scale factor 1.1, min neighbours 3, **min face 24 px**. In the 160×120 slots a
face at webcam distance is only ~32–39 px wide, so the minimum must stay small (a 40 px
minimum would miss it). Speed-ups if needed: scale factor 1.2, or the LBP cascade.

**Checked on the Mac (milestone M7, `tools/test_detector.py`):** 64 photos (1 person),
64/64 match OpenCV with IoU >= 0.7 (mean 0.989, 47 boxes pixel-identical, the rest within
1 px); 12/12 images without a face (upside-down photos, flat grey, noise) give no face in
both. ~3.7 ms per image on the Mac. OpenCV 5 dropped the Haar detector and its model files,
so the reference runs in a separate OpenCV 4 environment (`.venv-cv4`,
`tools/requirements-ref.txt`).

**Measured on the M7 (milestone M8, `tools/check_board_detector.py`):** the board's boxes for
6 photos are identical to the Mac's on the same slot pixels (read back with DUMP). Time per
160×120 photo (about 19 000 windows, 655 000 stumps, 1.36 million rectangle sums):

| Version | ms per photo | What changed |
|---------|-------------:|--------------|
| CubeIDE Debug build | 575 | everything compiled at `-O0` (no optimisation) |
| `#pragma GCC optimize("O2")` in the vision files | 213 | optimised, but `rect_sum` was still a real function call |
| + `always_inline` on `rect_sum` | 190 | the call is gone; still ~115 cycles per stump |
| + precomputed corner offsets, integer sums | **99** | ~60 cycles per stump; the Mac version went from 3.8 to 2.4 ms |

- The first rows are about **how** the code is compiled: the Debug configuration builds the
  M7 at `-O0`. The pragma optimises only `Common/vision`, so the rest stays easy to debug,
  and it lives in the source files, so CubeMX cannot undo it. `fp-contract=off` stops GCC
  from fusing `a*b + c` into one instruction (it rounds differently), on the board and on
  the Mac, so both compute the same floats.
- The last row is about **what** the loop does. Before, each rectangle meant: stump ->
  feature -> rectangle (three table lookups), then `y * stride + x` for 4 corners. Now the
  integral images always have rows of 161 entries (`VJ_STRIDE`), so
  `tools/cascade_to_c.py` works out each rectangle's 4 corner offsets once, and a rectangle
  sum is 4 loads. All weights of this cascade are whole numbers (-1, 2, 3), so the feature
  is summed in integers; the sum is below 2^24, so this gives exactly the float the old
  code computed. Checked: the old and new code give the same boxes, window counts and
  raw hit counts on 64 photos + 6 noise images at scale factors 1.1 and 1.2.
- Ruled out: the caches are on (`SCB->CCR`), the flash has the right 2 wait states, and
  moving the integral image into DTCM made it slightly slower (198 ms), so the time was
  spent on instructions, not waiting for memory.
- Still possible if the CNN needs more time: scale factor 1.2 (about half the pyramid
  levels; boxes then differ slightly from the 1.1 reference).

**Why classical CV instead of a second neural network:** it's explainable C code (~400 lines),
needs about 290 KB of RAM, and shows real image processing on the MCU. A CNN detector
(e.g. BlazeFace from the ST Model Zoo) is a stretch-goal comparison.

---

### 7.8 FSM-8 — Mac Host App (`take_pic.py`: capture + send)

The script captures the photo itself and saves it as a JPEG. After that it **never changes
the photo**: it only reads the file and sends its bytes.

```mermaid
stateDiagram-v2
    [*] --> CONNECT
    CONNECT --> WAIT_READY : open serial port 921600, open webcam
    WAIT_READY --> WAIT_ARMED : READY or PONG / prompt press blue button
    WAIT_ARMED --> CAPTURE : ARMED / open camera
    CAPTURE --> CAPTURE : ~1 s settle, then burst / save 0..5.jpg (baseline)
    CAPTURE --> SEND_START : 6 photos taken / close camera, k=0
    SEND_START --> SEND_CHUNK : START_OK k / i=0
    SEND_START --> WAIT_ARMED : NAK NOT_ARMED
    SEND_CHUNK --> SEND_CHUNK : OK k i [more chunks] / i++
    SEND_CHUNK --> SEND_CHUNK : NAK or 1 s timeout [tries<3] / resend chunk i
    SEND_CHUNK --> SEND_END : OK for last chunk
    SEND_CHUNK --> ABORT : tries exhausted / send CANCEL
    SEND_END --> SEND_START : ACK k [k<5] / k++
    SEND_END --> WAIT_RESULT : ACK 5
    SEND_END --> SEND_START : NAK JPEG or FILECRC [photo tries<2] / resend whole photo
    WAIT_RESULT --> WAIT_RESULT : FACE line / store box and score
    WAIT_RESULT --> SHOW : RESULT line
    WAIT_RESULT --> ABORT : ERR or 5 s timeout
    SHOW --> WAIT_ARMED : show the 6 photos with board-found boxes + decision
    ABORT --> WAIT_ARMED
```

- **Capture:** OpenCV (`cv2.VideoCapture`, AVFoundation) at 1920×1080. JPEG quality 90,
  progressive turned off, so the file always suits the hardware decoder.
- **Preview:** mirrored on screen (like a selfie camera) with a 4:3 guide box and a face
  oval. The **saved photo is not mirrored**.
- **Storage:** a session's photos are saved in `host/captures/session_<timestamp>/` (so a
  failed transfer can resend the file) and **deleted when the session ends**, also after an
  error or Ctrl+C. `--keep` keeps them; `--save-only` just takes photos without the board
  (e.g. to collect training data).
- **Capture:** no keys. After ARMED the Mac's built-in camera opens. It is found by name
  (OpenCV numbers cameras by sorting their uniqueIDs, which `system_profiler` also lists,
  so an iPhone Continuity Camera can take number 0). The script shows "Look at the camera" for
  ~1 s while exposure settles, then takes the 6 photos in a burst (~1 s). Black frames are
  never sent. The photos are then sent one after another in a background thread while
  the window shows them with the progress.
- Before arming, the script sends PING and a CANCEL, so every run starts at photo 0 even if
  a session was left open on the board. It closes its session when it ends.
- macOS asks once for **camera permission** for Terminal or VS Code
  (*System Settings → Privacy & Security → Camera*).
- Face boxes come back in 160×120 coordinates. The Mac maps them back (× scale + crop
  offset) to draw them on the original photo.
- Result: per photo the box, P(me), the vote and both M7 times, then the RESULT line.
  On the thumbnails, boxes are green for a "me" vote and red for "not me". The script reads
  the threshold from `firmware/CM7/Core/Inc/face_model.h` to colour the boxes; the board's
  RESULT line is the actual decision.
- Fallback: `--files a.jpg b.jpg …` sends existing JPEG files instead of using the webcam.

---

### 7.9 End-to-end sequence

```mermaid
sequenceDiagram
    participant U as User
    participant Mac as Mac script
    participant M4 as Cortex-M4
    participant J as JPEG codec (HW)
    participant M7 as Cortex-M7

    M7->>M7: init cascade + CNN, self-test
    M7-->>M4: HSEM 0 (ready)
    M4->>Mac: READY
    U->>M4: press B1
    M4->>Mac: ARMED
    Mac->>Mac: open webcam, burst of 6 frames saved as 0..5.jpg
    loop 6 photos (k = 0..5)
        Mac->>M4: PHOTO_START slot k, size
        M4->>J: start decode
        M4->>Mac: START_OK k
        loop ~60 chunks
            Mac->>M4: CHUNK i (4 KB + CRC)
            M4->>J: compressed bytes
            J-->>M4: pixel blocks (full size, YCbCr)
            M4->>M4: add Y into 160x120 accumulators
            M4->>Mac: OK k i
        end
        Mac->>M4: PHOTO_END (file CRC)
        J-->>M4: decode complete
        M4->>M4: slot k = sum / count
        M4->>Mac: ACK k 1920x1080
        M4-->>M7: HSEM 1 (slot k stored)
        Note over M7: while photo k+1 arrives: copy slot k, equalise, Haar detect, crop 64x64, CNN, stamp result
    end
    M7->>M7: all 6 done: vote
    M7-->>M4: HSEM 2 (result, ~0.15 s after the last ACK)
    M4->>M4: green or red blink
    M4->>Mac: FACE x6, RESULT MATCH 5/6
```

### 7.10 Pipelined processing: the M7 works while the next photo arrives

**Status: implemented and measured** (tag `v2-pipeline`; the version without it is tag
`v1-batch`). Results at the end of this section.

**Goal.** Today the M7 sleeps during the whole transfer and processes the 6 photos only after
the 6th has arrived. With the pipeline the M4 rings the M7 after **every** stored photo, so the
M7 processes photo *i* while photo *i+1* is still on the wire.

| Step | Time |
|------|------|
| Transfer, 6 photos (1080p JPEG, ~220 KB each) | ~16 s |
| M7 per photo (detect ~100 ms + CNN 3 ms) | ~0.1 s |
| Wait from the last ACK to RESULT, today | ~6 × 0.1 s ≈ 0.6 s or more |
| Wait from the last ACK to RESULT, pipelined | ~0.1 s (only the last photo is left) |

The serial link stays the bottleneck (lower camera resolution is the large speed-up); the
pipeline shortens the wait at the end and uses both cores at the same time.

**What stays the same:** the serial protocol and all Mac scripts; the M4's receive, decode and
shrink; the per-photo vision steps on the M7 (detect, crop, CNN, vote).

**Key idea: a session number on everything.** `job_id` becomes `session_id` and goes up when a
session starts, and also when one is cancelled or fails ("retired"). The M7 stamps every result
with the session number it was working for; the M4 accepts only results with the current number.
Results of an old session can never mix into a new one.

**Shared memory changes** (`shared.h`, SRAM4, not cacheable on the M7):

| Field | Written by | Meaning |
|-------|-----------|---------|
| `session_id` (was `job_id`) | M4 | current session; +1 on arm and on cancel / timeout / error |
| `slot_valid_mask` | M4 | bit *i* = slot *i* holds a finished photo **of the current session** |
| `res_sid[6]` (new) | M7 | session that `box[i]`, `score_q[i]` and the cycle counts belong to |
| `result_sid` (new) | M7 | session that `decision`, `yes_votes` and `status` belong to |
| `m7_discards` (new) | M7 | count of slots the M7 threw away because the session changed (test aid) |

**Publishing rule (both cores):** write the data, `__DMB()`, then write the stamp or bit that
says "ready". A reader checks the stamp first, then reads the data. The stamp is never visible
before the data it vouches for.

**Doorbells:**

| HSEM | Today | Pipelined |
|------|-------|-----------|
| 1 JOB, M4 → M7 | once, after photo 6 | after every stored photo; it only means "go and look" |
| 2 RESULT, M7 → M4 | after the 6 results | the same: when all 6 slots of the current session are done |

A pending HSEM interrupt is a single flag, so two doorbells while the M7 is busy look like one.
The M7 therefore never counts doorbells: each time it wakes it **scans** for slots that are valid
and not yet done for the current session.

**M4 changes (FSM-1):**

| Row | Today | Pipelined |
|-----|-------|-----------|
| #4 arm | mask = 0, `job_id++` | mask = 0 → `__DMB()` → `session_id++` (order matters: case 1 below) |
| #7 photo *n* stored (n < 5) | set bit *n*, n++ | `__DMB()` (slot pixels written) → set bit *n* → `__DMB()` → ring JOB, n++ |
| #9 photo 6 stored | set bit 5, ring JOB, PROC_WAIT | as #7, then PROC_WAIT |
| #10, #11, #13 cancel / timeout / error | to IDLE / ERROR | also retire: mask = 0 → `__DMB()` → `session_id++` |
| #12 RESULT | send the lines | only if `result_sid == session_id`, otherwise ignore (stay in PROC_WAIT) |

PROC_WAIT now lasts ~0.1 s, so the yellow "processing" blinking is very short. The 5 s safety
timeout stays.

**M7 changes (FSM-6): `run_job` becomes a scan loop.**
```
on every wake-up (doorbell):
  loop:
    s = session_id                                    (read once)
    a slot i with (bit i set in slot_valid_mask) and (res_sid[i] != s)?
      yes -> PROCESS(i, s), then loop again
      no  -> if all six res_sid[i] == s and result_sid != s: DECIDE(s)
             back to sleep (WFI)

PROCESS(i, s):
  1. invalidate the D-cache lines of slot i
  2. copy slot i into the M7's own buffer                         ~20 us
  3. __DMB(); session_id still s and bit i still set?  no -> discard the copy (m7_discards++)
  4. detect + crop + CNN on the private copy                        ~100 ms
  5. session_id still s?  yes -> box[i], score_q[i], cycles; __DMB(); res_sid[i] = s
                          no  -> discard (m7_discards++)

DECIDE(s):
  votes from box[i] / score_q[i] -> yes_votes, decision, status = DONE
  __DMB(); result_sid = s; __DMB(); ring RESULT
```

**Cases that need care, and why each is safe:**

| # | Situation | What could go wrong | Why it cannot |
|---|-----------|--------------------|---------------|
| 1 | Blue pressed while old slots are still marked valid | M7 reads the new session number with the old mask and processes old photos as new | M4 clears the mask **before** incrementing the number; the M7 sees either "old number, no slots" or "new number, no slots" |
| 2 | Cancel while the M7 works on a slot | the old result appears in the next session | it is stamped with the old number and ignored; step 5 normally drops it |
| 3 | A new session's photo lands in slot *i* while the M7 copies old slot *i* | a half-old, half-new copy | the number changed between steps 1 and 3, so the copy is discarded (the new photo needs ≥ 0.2 s to arrive, the copy 20 µs) |
| 4 | Two doorbells while the M7 is busy | one is lost | the M7 scans instead of counting |
| 5 | A photo fails and is sent again | M7 processes a broken slot | bit *i* is set only after a successful finish; each slot is written once per session |
| 6 | The M7's cache holds old pixels of a slot | stale data | step 1 invalidates the slot's cache lines; the mailbox is never cached |
| 7 | M4 writes slot *i+1* while the M7 copies slot *i* | bus interference | different addresses; the bus matrix serves both, at worst a few cycles slower |
| 8 | DUMP after a cancelled session | — | it answers `EMPTY` (retiring clears the mask); completed sessions keep their slots for DUMP |
| 9 | Right after reset the session number and all stamps would both be 0 | the M7 takes every slot as already done (found in testing: a session armed over the debug link, without `arm()`, timed out with `ERR PROC`) | the M4 starts a session number at boot (`session_init`), after the M7 has cleared the mailbox, so numbers start at 1 and 0 always means "no session" |

**Tests:**
1. Baseline: time from the last ACK to RESULT with the current firmware (the Mac scripts print it).
2. Same answers: `tools/check_board_cnn.py --mix` still PASS (every score equal to TFLite).
3. Speed-up: the same timing after the change (expected ~0.1 s).
4. Cancel race: send a photo, CANCEL right after its ACK (the M7 is still processing it), then a
   full `--mix` session: `m7_discards` goes up by one and the new results match the new photos.
5. Old behaviour unchanged: 60 s timeout (red steady), button ignored in PROC_WAIT, `NAK BUSY`.

**Results (7 Dec):**

| Test | Result |
|------|--------|
| 1. Baseline, without the pipeline | RESULT 840 ms after the last ACK |
| 2. Same answers | `check_board_cnn.py --mix`: PASS, every box and score equal to TFLite (3 runs) |
| 3. Speed-up | RESULT **150 ms** after the last ACK (= the last photo's detect 146 ms + CNN 3 ms), 5.6× shorter |
| 4. Cancel race | CANCEL 0.5 ms after the ACK while the M7 was processing that photo: `session_id` 1 → 2, the M7 discarded the result (`m7_discards` = 1, `res_sid[0]` not stamped); the next session PASS with `result_sid` = 2 |
| 5. Live, with the button | camera session `MATCH 4/6`; 60 s armed without photos → red steady, then one press → armed again |

---

## 8. Machine-Learning Pipeline (verification CNN)

### 8.1 Key rule: train on exactly what the board sees
Training images go through the **same chain** as live photos:
1. **JPEG → Y channel → 160×120:** `tools/shrink.py` copies the M4 shrink exactly. It decodes
   luma only (Pillow `draft('L')`), uses the same 4:3 crop, and the same area averaging.
2. **160×120 → 64×64 face crop:** `vision_cli`, the Mac build of the **same C vision code**
   that runs on the M7.

### 8.2 Data
| Class | Source | Target count | Now (first model) |
|-------|--------|--------------|-------------------|
| `me` (1) | Photos from **`take_pic.py --save-only`** over 10–15 sessions (different days, lighting, angles, glasses). | 300–500 | 617 crops, 4 sittings: home 6 + 58 (5 Dec) + 216 (7 Dec), classroom 337 (7 Dec) |
| `not_me` (0) | LFW (Labeled Faces in the Wild, 13 233 photos of 5 749 people) + classmates (with permission) | 1 000+ | 11 173 LFW crops |

`ml/make_crops.py` makes all crops with the board's code:
- **me:** JPEG → `tools/shrink.py` → 160×120 → `vision_cli --crop` (equalise, detect, crop the
  largest face). Sitting = the folder for `session_*` folders; otherwise photos are sorted
  by the time in their file name and a new sitting starts after a gap of more than 3
  minutes. (Grouping by the clock minute, as at first, split one 2-minute sitting in two,
  which could put near-identical photos on both sides of the split.) `--keep-lfw` redoes
  only your crops.
- **not_me:** the official LFW download sites no longer work (university site down, figshare
  answers 403), so LFW comes from the Hugging Face copy `bitmind/lfw` (one 188 MB parquet
  file in `ml/data/lfw_raw/`). Each photo is turned grey, shrunk (area average, like the M4)
  so the face is 30–40 px wide like yours in a slot (LFW faces are ~113 px in 250×250), and
  placed in a 160×120 frame whose rest repeats the photo's edge pixels (mirroring would add
  half-faces the detector picks up). Then the same `vision_cli --crop`. 2 060 photos give
  no face at that size and are skipped.
- `ml/data/` (LFW, crops) is git-ignored: the crops of you are personal data.

Augmentation (on each crop, then equalised again because the board equalises every crop):
±10° rotation, ±3 px shift, 0.9–1.1 scale, horizontal flip, light from one side (a
brightness ramp of ±20–70 % in a random direction, 70 % of crops), lighting (gamma 0.6–1.6),
occasional blur and sensor noise. Equalisation cancels overall brightness, so uneven light
is the lighting change that matters.

### 8.3 Model (TensorFlow/Keras → int8 TFLite)
```
Input 64x64x1 (pixel / 255)
Conv 3x3, 8,  stride 2 → BN → ReLU   32x32x8
DWConv 3x3 + Conv 1x1, 16, stride 2  16x16x16    (each followed by BN + ReLU)
DWConv 3x3 + Conv 1x1, 32, stride 2   8x8x32
DWConv 3x3 + Conv 1x1, 64, stride 2   4x4x64
GlobalAvgPool → Dropout 0.2 → Dense 1 → Sigmoid = P(me)
```
**4 033 parameters** (smaller than the 10–20 k first estimated; BN is folded into the
convolutions at export). Training (`ml/train.py`): Adam 1e-3, binary cross-entropy, up to 30
epochs with early stopping on the validation loss. Each batch has about 1 `me` per 3
`not_me` (your crops are repeated, each time augmented differently). Validation = whole
groups: ~20 % of the LFW persons, and whole sittings of yours (the largest sitting always
stays in training; the next largest go to validation until they hold ~20 % of your
photos; `--val-me <sitting>` picks them by name), so the same moment or the same person is
never on both sides. TensorFlow needs Python ≤ 3.12, so training runs in
its own environment `.venv-ml` (`ml/requirements.txt`, TensorFlow 2.22).

### 8.4 Deployment
- `ml/export_tflite.py`: full-integer quantisation (int8 weights, activations, input and
  output) with 600 training crops as calibration data. **`ml/out/face_cnn_int8.tflite`,
  15.7 KB**, ops CONV_2D, DEPTHWISE_CONV_2D, MEAN, FULLY_CONNECTED, LOGISTIC.
  - Input: scale 1/255, zero point −128, so the M7 feeds **`pixel − 128`**.
  - Output: scale 1/256, zero point −128: P(me) = (q + 128) / 256.
  - int8 vs float model on the validation crops: mean score difference 0.001, max 0.10.
- **X-CUBE-AI 10.2.1** (CubeMX → Software Packs; installed with a myST login), **CM7
  only**, network name `face`, TFLite, STM32Cube.AI MCU runtime, no compression, balanced.
  Analysis (ST Edge AI Core 2.2): 205 554 MACC, weights 4.0 KB + runtime library 32 KB of
  flash, activations 9.7 KB (input and output inside them) + 5 KB runtime RAM.
  "Validate on desktop" (generated C code vs TFLite on 10 random inputs): error exactly 0.
  Generated files: `CM7/X-CUBE-AI/App/face*.c/h` (graph + weights) and
  `Middlewares/ST/AI` (headers + `NetworkRuntime1020_CM7_GCC.a`).
- CubeMX quirks when generating (checked, README "After regenerating"):
  - it did not add `X-CUBE-AI` to the M7 project's source folders, so `face.c` was not
    compiled; added in `CM7/.cproject`;
  - it moved the M7 heap/stack check to DTCM but left the stack start in AXI SRAM; the
    stack now starts at the top of DTCM too (`_estack`, M7 linker script);
  - it offered to "fix non-optimal clock parameters": declined, since that would raise the
    clocks beyond what the direct-SMPS supply allows (4.1).
- **Retraining** with more photos changes only the `.tflite` and the threshold
  (`face_model.h`) as long as the layers stay the same: re-run `make_crops.py`,
  `train.py`, `export_tflite.py`, then regenerate the network code from the new `.tflite`
  without CubeMX, with the pack's command line (the same command CubeMX runs):
  ```
  ~/STM32Cube/Repository/Packs/STMicroelectronics/X-CUBE-AI/10.2.1/Utilities/macarm/stedgeai \
      generate --target stm32h7 --name face -m ml/out/face_cnn_int8.tflite \
      --compression none --output <tmp dir>
  ```
  copy its `face*.c/h` and `face_generate_report.txt` into `CM7/X-CUBE-AI/App`, rebuild the
  M7, and re-run `tools/check_board_cnn.py`. Only the weights, the per-layer scaling tables
  and the model signature change.
- **Golden tests:** (1) a JPEG + the expected 160×120 output from `shrink.py`, compared using
  the board's `DUMP` command; (2) validation crops + the int8 output they must give
  (`ml/out/golden.npz`, git-ignored because it holds face crops); (3) on the board,
  `tools/check_board_cnn.py` (7.6).

**On the board (M10):** `tools/check_board_cnn.py --mix` (3 of your photos + 3 LFW
photos): boxes and int8 scores of all 6 identical to the Mac's (yours 127, LFW −128),
`RESULT NO_MATCH 3/6` on both sides; CLASSIFY 3.04–3.05 ms per photo.

**First live test (M10):** you in front of the camera on a later day, closer (faces 39–43
px instead of 34–38) and in different light: P(me) 0.07–0.44 on all 6 photos, below the
threshold, so `NO_MATCH 0/6` (LFW strangers score 0.00). As expected from section 8.4's
warning, the model knows you only from one sitting; it needs photos from more sessions.

**Second model (7 Dec):** trained with 216 new photos from one sitting (head turns, closer
and further), validated on the whole 5 Dec sitting it never saw (a different day and
light). Threshold q ≥ 102 (P(me) ≥ 0.90).

| Validation (int8) | predicted me | predicted not me |
|-------------------|-------------:|-----------------:|
| actually me (58, the 5 Dec sitting) | 58 | 0 |
| actually not me (2 015 LFW crops) | 3 | 2 012 |

FAR 0.15 % per photo, FRR 0 %. Slightly optimistic: the 6-photo session that stayed in
training was taken 40 minutes before the validation sitting. On the board,
`check_board_cnn.py --mix` again gives identical scores. **Live test:** you, same setup as
the failed first test: P(me) 0.96–1.00 on all 6 photos, `RESULT MATCH 6/6`.

**Third model (7 Dec, classroom):** in the classroom (ceiling lights, bright background) the
second model rejected you: P(me) 0.05–0.88, `NO_MATCH 0/6`. Added one classroom sitting
(377 photos, 337 with a face found) and the side-light augmentation; validation again the 5
Dec sitting (`--val-me sit_20261205_0051`). Threshold q ≥ 69 (P(me) ≥ 0.77).

| Validation (int8) | predicted me | predicted not me |
|-------------------|-------------:|-----------------:|
| actually me (58, the 5 Dec sitting) | 58 | 0 |
| actually not me (2 015 LFW crops) | 4 | 2 011 |

FAR 0.20 % per photo, FRR 0 %. Board check: identical scores. **Live test in the
classroom:** P(me) 1.00 on all 6 photos, `RESULT MATCH 6/6`. The lesson: the model works
where it has seen you; each new place or light needs a sitting there. Still to do: sittings
without glasses and in other places, and other people in front of the same camera
(section 11).

**First model (preliminary):** threshold q ≥ 82 (P(me) ≥ 0.82), chosen on the validation set
as the threshold with the fewest errors on both classes (middle of the tied range).

| Validation (int8) | predicted me | predicted not me |
|-------------------|-------------:|-----------------:|
| actually me (6, 1 session) | 6 | 0 |
| actually not me (2 015 LFW crops) | 0 | 2 015 |

This only shows the pipeline works. All photos of you come from one room and one sitting, and
only 6 are in validation; and every `me` crop comes from the MacBook camera while every
`not_me` crop comes from press photos, so the model may partly learn "MacBook camera" instead
of "this person". It is used to integrate the CNN on the M7 (M10, M11); it is retrained when
more sessions of you exist, and tested with other people in front of the same camera (section 11).

### 8.5 Decision rule
Per photo: `yes` if a face is found **and** score ≥ threshold (tuned on validation data).
Session: **MATCH if ≥ 4 of 6.**

---

## 9. Project Layout

```
course proj/
├── DESIGN.md
├── README.md                          # how to run it + project-specific CubeMX notes
├── docs/CALL_FLOW.md                  # a session through both cores, function by function (clickable)
├── firmware/                          # STM32CubeIDE dual-core project (H755ZI-Q)
│   ├── Common/
│   │   ├── Inc/shared.h               # memory map, shared structs, HSEM IDs
│   │   └── vision/                    # portable C99 (also builds on the Mac)
│   │       ├── vision.h               # API + cascade table types (VJ_STRIDE)
│   │       ├── equalize.c  integral.c  haar_detect.c  resize.c
│   │       ├── crop.c                 # CROP + NORMALIZE: 64x64 CNN input (M7 and Mac)
│   │       └── cascade_frontalface.c  # generated by tools/cascade_to_c.py
│   ├── CM4/STM32H755ZITX_FLASH.ld     # M4 RAM = SRAM2 only, .sram3 = codec output (5.1)
│   ├── CM4/Core/Src/
│   │   ├── main.c  evq.c              # event loop + ISR-safe queue
│   │   ├── serial.c                   # USART3: 16 KB circular DMA ring, line output
│   │   ├── crc32.c                    # hardware CRC-32 = zlib.crc32 (+ continue)
│   │   ├── session_fsm.c              # FSM-1
│   │   ├── parser_fsm.c               # FSM-2
│   │   ├── photo_rx_fsm.c             # FSM-3 (codec callbacks + chunk handling)
│   │   ├── shrink.c                   # Y-block walk + area averaging
│   │   ├── button_fsm.c  led_fsm.c    # FSM-4, FSM-5 (LED patterns chosen by session_fsm.c)
│   │   └── (Inc/diag.h)               # g_diag counters, read with the debugger
│   └── CM7/Core/Src/
│       ├── main.c                     # boot, MPU + caches, calls FSM-6
│       ├── job_fsm.c                  # FSM-6 job controller + FSM-7 (detect, crop, CNN, vote)
│       ├── (Inc/face_model.h)         # CNN threshold, written by ml/export_tflite.py
│       └── ../X-CUBE-AI/App/          # generated network "face" (graph + weights)
│   (Middlewares/ST/AI/                # X-CUBE-AI runtime library + headers, M7 only)
├── tools/
│   ├── shrink.py                      # Python copy of the M4 shrink (for training + tests)
│   ├── cascade_to_c.py                # OpenCV XML → C arrays
│   ├── vision_cli/                    # Mac build of Common/vision (Makefile + vision_cli.c)
│   ├── test_detector.py               # our detector vs OpenCV, IoU per photo (M7)
│   ├── check_board_detector.py        # board boxes vs Mac boxes on the same slots + M7 time (M8)
│   ├── check_board_cnn.py             # board boxes + CNN scores = Mac + TFLite, exactly (M10)
│   ├── check_doc_links.py             # code links in docs/*.md still land on their line (--fix)
│   └── requirements-ref.txt           # OpenCV 4 reference environment (.venv-cv4)
├── host/
│   ├── take_pic.py                    # FSM-8: webcam capture → JPEG → sender
│   ├── protocol.py                    # frame builder, CRC, reply parser
│   ├── dump_slot.py                   # debug: read back a 160×120 slot and show it
│   ├── requirements.txt               # opencv-python, numpy, pyserial
│   └── captures/                      # session_<time>/ photos (deleted after a session unless
│                                      #   --keep), testset/, slot PNGs; all git-ignored
└── ml/                                # runs in .venv-ml (Python 3.12 + TensorFlow)
    ├── requirements.txt
    ├── make_crops.py                  # your photos + LFW -> 64x64 crops with the board's code
    ├── train.py                       # Keras model, grouped split, augmentation
    ├── export_tflite.py               # int8 quantization, threshold, golden vectors
    ├── out/                           # face_cnn_int8.tflite + model_info.json (in git)
    └── data/                          # lfw_raw/, crops/{me,not_me}/ + index.csv (git-ignored)
```

---

## 10. Implementation Milestones

| # | Milestone | Done when |
|---|-----------|-----------|
| M1 | Dual-core bring-up | M4 blinks green and M7 blinks yellow (temporary) |
| M2 | HSEM ping-pong | M7 rings HSEM every 1 s, M4 toggles an LED each time |
| M3 | Serial PING | `take_pic.py --ping` gets `PONG`. Button sends `ARMED`. |
| M4 | Chunked transfer | A `take_pic.py` JPEG is sent in chunks. The board's whole-file CRC matches the Mac's. (No decoding yet.) |
| M5 | JPEG decode + shrink | Board decodes and shrinks one photo. `dump_slot.py` shows it, and it matches `shrink.py` (mean abs. difference ≤ 2 grey levels). |
| M6 | Full 6-photo session | `take_pic.py` burst of 6 → 6 slots filled → M7 checksums each slot → 6 `SUM` lines that equal the CRC-32 of a `DUMP` of each slot (SUM was replaced by FACE / TIME in M8) |
| M7 | Vision lib on Mac | `vision_cli` boxes match OpenCV `detectMultiScale` (IoU ≥ 0.7) on 50 images |
| M8 | Detector on M7 | Board boxes = Mac boxes (±1 px) (`tools/check_board_detector.py`). DETECT time measured. |
| M9 | Classifier trained | ≥ 95 % validation accuracy, confusion matrix recorded (first model: 8.4; to be retrained with more sessions) |
| M10 | Classifier on M7 | X-CUBE-AI golden test passes (`tools/check_board_cnn.py`). CLASSIFY time measured. |
| M11 | Integration | Green blink for the user, red for others / no face (done: green / red blinking and red steady on error, until the next press) |
| M12 | Evaluation | Section 11 table completed for the report |

---

## 11. Test & Evaluation Plan

| Test | Method | Pass criterion |
|------|--------|----------------|
| Chunk CRC error | Mac flips 1 byte in a chunk | `NAK k i CRC`, resend succeeds, photo decodes correctly |
| Lost OK | Mac ignores one `OK` and resends that chunk | Board re-sends `OK`, does not feed it twice, photo still correct |
| Lost ACK | Mac resends PHOTO_START for a stored slot | Board re-ACKs, slot count unchanged |
| Truncated file | Mac sends END early | `NAK k - FILECRC`, whole-photo retry succeeds |
| Progressive JPEG | Send a progressive JPEG | `NAK k - FORMAT` (Mac also warns before sending) |
| Oversized photo | Send a 4000×3000 JPEG | `NAK k - TOO_LARGE` |
| Shrink accuracy | Same JPEG through board (`DUMP`) and `shrink.py` | Mean abs. difference ≤ 2 grey levels |
| Cancel | Press B1 mid-photo | Codec aborted, `CANCELLED`, back to IDLE |
| Timeout | Arm, send nothing | `ERR TIMEOUT` after 60 s |
| Busy guard | Send a photo during processing | `NAK BUSY`, slots untouched |
| No face | 6 photos of an empty wall | 6 × `FACE k NONE`, `NO_MATCH 0/6`, red blink |
| Transfer time | Mac timestamps START → ACK | ≤ 5 s per ~300 KB photo |
| Decode overhead | DWT: last chunk → ACK | ≤ 100 ms |
| M7 latency | DWT per stage | Detect + classify ≤ 150 ms per photo |
| End-to-end accuracy | 20 sessions of the user + 20 of others | Report TPR / FPR |

---

## 12. Assumptions, Risks & Stretch Goals

**Assumptions**
1. `take_pic.py` saves **baseline JPEG** files. **Confirmed 2026-11-07** on real photos:
   JFIF, SOF0 (baseline), 1920×1080, 8-bit YCbCr 4:2:0, about 230–245 KB at quality 90.
2. **"Location"** = slot index 0–5.
3. The Mac does **no** image processing. Decoding, grayscale, shrinking, detection and
   recognition all run on the board.
4. Faces are frontal, 40–80 cm from the camera, in normal indoor light.

**Risks**
| Risk | Mitigation |
|------|-----------|
| Mac script blocked from the camera | Allow Terminal or VS Code under *Privacy & Security → Camera*. `--files` fallback sends existing JPEGs. |
| Large EXIF/metadata blocks confuse the codec | M4 skips APPn segments (`FF E1`…`FF EF`) by their length field before feeding the codec |
| Photos bigger than 2400×1800 | Switch accumulators to u32 sum + u16 count (115 KB, placed in AXI SRAM) |
| Transfer too slow | Try 2 Mbaud. Stretch: USB OTG FS on the board's user USB port. |
| Haar detection too slow | Larger minimum face, bigger step, LBP cascade |
| Training ≠ deployment crops | `shrink.py` + `vision_cli` copy the board exactly, checked with golden tests |
| CNN accuracy | More varied `me` data. The 4-of-6 vote absorbs a bad photo. |

**Stretch goals**
- **MDMA** feeds and drains the JPEG codec, so the M4 does even less copying.
- ~~Pipelining~~: done (7.10).
- **On-board camera** (OV7670/OV2640 on the **DCMI** interface) for a fully standalone device.
- CNN face detector (ST Model Zoo) compared against Viola-Jones.

---

## 13. Design history

The repository history keeps every version; tags mark the larger steps. On GitHub, pick a
tag in the branch menu to see the code and documents exactly as they were.

| Step | What changed | Measured effect |
|------|--------------|-----------------|
| M5 / clocks | JPEG decode + shrink on the M4; 64 → 400/200 MHz | 242 KB photo in 3.0 s (6.0 s at 64 MHz) |
| M8 | Viola-Jones on the M7: `-O2` for the vision code, inlined rectangle sums, precomputed corner offsets | 575 → 99 ms per photo, boxes unchanged |
| M10 | int8 CNN on the M7 (X-CUBE-AI) | 3 ms per photo, scores = TFLite exactly |
| M11 | LED state machine; result shown until the next press | — |
| Models 2 and 3 | more sittings of you (home, then classroom) + side-light augmentation | classroom: `NO_MATCH 0/6` → `MATCH 6/6` |
| **Tag `v1-batch`** | the M7 processes all 6 photos after the last one has arrived | RESULT 840 ms after the last ACK |
| **Tag `v2-pipeline`** (7.10) | the M7 processes each photo while the next one arrives; session numbers on every result | RESULT 150 ms after the last ACK |

---

## 14. Memory reference: every buffer, table and model

One place to look up where each piece of data lives. Sizes come from the source code.
Addresses come from the Debug builds' map files (`firmware/CM4/Debug/firmware_CM4.map`,
`firmware/CM7/Debug/firmware_CM7.map`); they move a little whenever the code changes.

The M4 sees the D2 SRAMs at `0x1000_0000` as well as at `0x3000_0000` (same memory, two
addresses). Its linker script uses the `0x1000_0000` addresses; `shared.h` uses the
`0x3000_0000` ones so both cores share the same numbers. So SRAM2 at `0x1002_0000` is the
same memory as `0x3002_0000`.

### 14.1 RAM: every buffer

| Buffer | Declared in | Core | RAM | Address | Size | Written by | Read by | Holds data for |
|--------|-------------|------|-----|---------|------|------------|---------|----------------|
| `rx_ring` | `serial.c` | M4 | SRAM2 | `0x1002_3418` | 16 384 B | DMA (UART bytes) | `serial_poll` | until read (circular) |
| `hdr` | `parser_fsm.c` | M4 | SRAM2 | `0x1002_0380` | 6 B | `parser_feed` | `parser_feed` (decode + frame CRC) | one frame |
| `payload` | `parser_fsm.c` | M4 | SRAM2 | `0x1002_039C` | 4 096 B | `parser_feed` | frame CRC; `on_start`, `on_chunk`, `on_end` (through `ev->data`) | one frame |
| `q` (event queue) | `evq.c` | M4 | SRAM2 | `0x1002_00B4` | 512 B (32 × 16 B) | `evq_push` (main loop and interrupts) | `evq_pop` (queue-drain loop) | until popped |
| `chunk_buf[2]` | `photo_rx_fsm.c` | M4 | SRAM2 | `0x1002_139C` | 2 × 4 096 B | `on_chunk` (`memcpy` from `payload`) | file CRC; JPEG codec | until the codec has used it (`chunk_busy`) |
| `xmap`, `ymap` | `shrink.c` | M4 | SRAM2 | `0x1002_7428`, `0x1002_8428` | 2 × 4 096 B | `shrink_begin` | `shrink_feed` | one photo |
| `sum` | `shrink.c` | M4 | SRAM2 | `0x1002_9428` | 38 400 B (19 200 × u16) | `shrink_feed` | `shrink_finish` | one photo |
| `cnt` | `shrink.c` | M4 | SRAM2 | `0x1003_2A28` | 19 200 B (19 200 × u8) | `shrink_feed` | `shrink_finish` | one photo |
| other M4 variables (state machines, `g_diag`, ...) | various | M4 | SRAM2 | — | ~1.1 KB | — | — | always |
| M4 stack (+ heap) | linker script | M4 | SRAM2 | top, `0x1004_0000` down | 8 704 B reserved | — | — | always |
| `out_buf[2]` | `photo_rx_fsm.c` (section `.sram3`) | M4 | **SRAM3** | `0x1004_0000` | 2 × 12 288 B | JPEG codec (through the HAL interrupt) | `shrink_feed` | one 12 KB batch of pixels |
| `FRAME_STORE->px[6]` (image slots) | `shared.h` (fixed pointer) | both | **SRAM1** | `0x3000_0000` | 6 × 19 200 B | `shrink_finish` (M4) | `process_slot` (M7), `DUMP` | one session |
| `SHARED_CTRL` (mailbox) | `shared.h` (fixed pointer) | both | **SRAM4** | `0x3800_0000` | 160 B | both cores | both cores | always |
| `frame` (copy of one slot) | `job_fsm.c` | M7 | AXI SRAM | `0x2404_5D60` | 19 200 B | `process_slot` (copy from SRAM1) | equalize, detect | one photo |
| `level` (pyramid level) | `haar_detect.c` | M7 | AXI SRAM | `0x2400_131C` | 19 200 B | resize | integral images | one pyramid level |
| `isum` (integral image) | `haar_detect.c` | M7 | AXI SRAM | `0x2400_5E1C` | 77 924 B (161 × 121 × u32) | integral | Haar stumps | one pyramid level |
| `isq` (squared integral image) | `haar_detect.c` | M7 | AXI SRAM | `0x2401_8E80` | 77 924 B | integral | window variance | one pyramid level |
| `hits`, `label` | `haar_detect.c` | M7 | AXI SRAM | `0x2402_BEE4`, `0x2402_FEE4` | 16 384 + 8 192 B (2 048 hits) | detector | grouping | one photo |
| grouping arrays (`cls_of_root`, `ax`, `ay`, `aw`, `ah`, `cnt`, `avg`) | `haar_detect.c` | M7 | AXI SRAM | `0x2403_1EE4` … | 65 536 B | grouping | grouping | one photo |
| resize tables (`xs0`, `xs1`, `xw`) | `resize.c` | M7 | AXI SRAM | `0x2404_1EE8` … | 1 920 B | resize | resize | one pyramid level |
| `crop` (64×64 face) | `job_fsm.c` | M7 | AXI SRAM | `0x2404_4D4C` | 4 096 B | `vj_crop` | normalize into the CNN input | one photo |
| `face_act` (CNN activations, incl. input and output) | `job_fsm.c` | M7 | AXI SRAM | `0x2404_2680` | 9 932 B | X-CUBE-AI runtime | X-CUBE-AI runtime | one CNN run |
| X-CUBE-AI runtime state | X-CUBE-AI library | M7 | AXI SRAM | — | ~5 KB | — | — | always |
| M7 stack + heap | linker script | M7 | DTCM | top, `0x2002_0000` down | 4 096 B reserved (the rest of DTCM is free for it) | — | — | always |

### 14.2 RAM: totals per region

| RAM | Address | Size | Used | Used for |
|-----|---------|------|------|----------|
| SRAM1 | `0x3000_0000` | 128 KB | 115 200 B (88 %) | the 6 image slots |
| SRAM2 | `0x3002_0000` | 128 KB | 104 872 B (80 %): 96 068 B variables + 100 B initialised data + 8 704 B stack/heap | all M4 variables |
| SRAM3 | `0x3004_0000` | 32 KB | 24 576 B (75 %) | JPEG codec output |
| SRAM4 | `0x3800_0000` | 64 KB | 160 B | mailbox |
| AXI SRAM | `0x2400_0000` | 512 KB | 305 504 B (58 %): 300 652 B variables + 4 852 B initialised data | all M7 variables, vision and CNN buffers |
| DTCM | `0x2000_0000` | 128 KB | 4 096 B reserved | M7 stack (grows down from `0x2002_0000`) |

### 14.3 Flash

| Flash | Address | Size | Used | Contents |
|-------|---------|------|------|----------|
| Bank 1 (M7) | `0x0800_0000` | 1 MB | 168 284 B (16 %) | code 40 104 B; read-only data 122 664 B, of which the Haar cascade (`stumps` 116 520 B + `stages` 200 B) and the CNN weights (4 040 B); initial values 4 852 B |
| Bank 2 (M4) | `0x0810_0000` | 1 MB | 58 416 B (6 %) | code 56 488 B; read-only data 1 164 B; vector table 664 B; initial values 100 B |

### 14.4 The models

| Model | Stored in | Size | Working RAM | Time per photo |
|-------|-----------|------|-------------|----------------|
| Face detector: OpenCV `haarcascade_frontalface_default` (`Common/vision/cascade_frontalface.c`) | flash bank 1 | 116 720 B (stumps + stages) | ~280 KB AXI SRAM (14.1, M7 vision rows) | 80–190 ms, more for bigger faces (99 ms on the M8 test photos) |
| Verification CNN: `ml/out/face_cnn_int8.tflite` through X-CUBE-AI (`firmware/CM7/X-CUBE-AI/App/`) | flash bank 1 | 3 505 parameters, 4 036 B of int8 weights | 9 932 B activations (includes the 4 096 B input and the 1 B output) | ~3 ms |

CNN figures from `face_generate_report.txt`: input 64×64×1 int8, output 1 int8
(P(me) = (q + 128) / 256), 205 554 multiply-accumulates per run.

### 14.5 One photo, from the Mac to the M7

Default camera photo: 1920×1080, JPEG quality 90, about 242 KB.

| Stage | Size | Where | Whole photo in memory at once? |
|-------|------|-------|--------------------------------|
| JPEG file | ~242 KB | Mac | yes (on the Mac) |
| Frames on the cable | START (16 B) + ~60 CHUNKs (≤ 4 108 B each) + END (16 B) | `rx_ring` → `payload` | no: one frame at a time |
| JPEG chunks for the codec | ≤ 4 096 B each | `chunk_buf[0/1]` | no: at most 2 chunks |
| Decoded pixels | 1920×1080, 4:2:0 = ~3.1 MB (8 160 blocks of 16×16, 384 B each) | `out_buf[0/1]` | no: 12 KB (32 blocks) at a time, ~255 batches |
| Shrink totals | crop 1440×1080 → 160×120; 9×9 = 81 pixels per cell | `sum`, `cnt` | yes: 57 600 B |
| Final slot | 160×120 grayscale = 19 200 B | `FRAME_STORE->px[slot]` | yes |
| M7 working copy | 19 200 B | `frame` | yes |
| Face crop for the CNN | 64×64 = 4 096 B | `crop`, then `face_act` | yes |
| CNN result | 1 B score + face box | `SHARED_CTRL` | yes |
