# On-Device Face Verification on a Dual-Core STM32H755

ENPM615 course project. The Mac takes 6 webcam photos and sends them over USB to a
**NUCLEO-H755ZI-Q** board. The board decodes and shrinks each photo, finds the face and
decides with a small CNN whether it is the enrolled user: **green LED blinks = match, red blinks = no match**.
All image processing happens on the microcontroller; the Mac only takes the photos.

- **Cortex-M4 (200 MHz):** serial link, protocol, hardware JPEG decoder, shrinking to 160×120, button, LEDs
- **Cortex-M7 (400 MHz):** job controller (gets the 6 photos from the M4, reports back),
  face detection (Viola-Jones, ~100 ms per photo), 64×64 face crop, int8 CNN (X-CUBE-AI,
  3 ms), 4-of-6 vote. It works on each photo while the next one is still arriving.

The full specification (requirements, protocol, memory map, state machines, milestones) is
in **[DESIGN.md](DESIGN.md)**. This README is the practical guide: how to run it, and the
project-specific settings you need to know before changing the CubeMX project.

## Status

| Step (DESIGN.md §10) | State |
|---|---|
| M1 Dual-core bring-up | done: both cores boot and run |
| M2 Inter-core signalling (HSEM) | done: M7 and M4 signal each other (HSEM) |
| M3 Serial PING / button | done: PING -> PONG, button -> ARMED / CANCELLED |
| M4 Chunked photo transfer | done: stop-and-wait 4 KB chunks, CRC-32, retries |
| M5 JPEG decode + shrink | done: board result = `tools/shrink.py` (mean diff 0.06 grey levels) |
| Clocks 400 / 200 MHz | done: 242 KB photo in 3.0 s |
| M6 Full 6-photo session to the M7 | done: M7 checksums each slot; matches the Mac's CRC of a DUMP |
| M7 Face detector on the Mac | done: our C detector = OpenCV on 64/64 photos (mean IoU 0.989) |
| M8 Face detector on the M7 | done: board boxes = Mac boxes on the same pixels; ~99 ms per photo |
| M9 CNN trained (first model) | done for now: 15.7 KB int8 model; preliminary, only 64 photos of you (DESIGN.md §8.4) |
| M10 CNN on the M7 | done: X-CUBE-AI, scores = TFLite exactly, 3 ms per photo; RESULT MATCH / NO_MATCH. Third model (617 photos of you, home + classroom): live test MATCH 6/6 in the classroom |
| M11 LEDs | done: green / red blinking for the result, red steady on error; stays until the next button press |
| Pipeline (DESIGN.md §7.10) | done: the M7 processes each photo while the next arrives; RESULT 150 ms after the last photo (840 ms before) |
| M12 | evaluation |

## Quick start

**Mac (Python 3, from the project folder):**
```bash
python3 -m venv .venv
.venv/bin/pip install -r host/requirements.txt
```

**Board:** plug the USB cable into **CN1** (the ST-LINK side). Build and flash both cores
from STM32CubeIDE (import `firmware/` with *Search for nested projects*, flash CM7 then CM4),
or from the command line with STM32_Programmer_CLI.

**Run a session:**
```bash
.venv/bin/python host/take_pic.py           # press the BLUE button, look at the camera
.venv/bin/python host/take_pic.py --keep    # same, but keep the 6 photos
```
The script checks the board (PING), waits for the blue button, opens the **MacBook's
built-in camera** (found by name, so an iPhone Continuity Camera is never picked), takes 6
photos in ~1 s, sends them, then closes the session and deletes the photos unless `--keep`.
The board answers with the face box, the CNN's P(me) and the M7 times for each photo,
then `RESULT MATCH` or `NO_MATCH` (at least 4 of 6 photos must say "me"). The script prints
them and draws the boxes on the thumbnails: green = "me", red = "not me".

**The board's LEDs** (DESIGN.md §7.5): green steady = ready (after reset); yellow steady = armed,
receiving photos; yellow blinking = processing; then **green blinking = it's you**, **red
blinking = not you**, **red steady = error** (e.g. armed for 60 s without photos). The outcome
stays until the next blue press. Run the script first, then press blue (the script cancels a
session that was already armed).

**Other tools:**
```bash
.venv/bin/python host/take_pic.py --ping                    # link check: PING -> PONG
.venv/bin/python host/take_pic.py --listen 30               # print what the board says
.venv/bin/python host/take_pic.py --files a.jpg b.jpg ...   # send existing JPEGs (no camera)
.venv/bin/python host/dump_slot.py --slot 0 --compare photo.jpg --show   # board slot vs Mac
.venv/bin/python tools/shrink.py photo.jpg                  # the board's shrink, in Python
```

**Face detector test (M7):** OpenCV 5 no longer ships the Viola-Jones detector, so the
reference runs in a separate OpenCV 4 environment:
```bash
python3 -m venv .venv-cv4 && .venv-cv4/bin/pip install -r tools/requirements-ref.txt
.venv-cv4/bin/python tools/cascade_to_c.py          # regenerate the C tables (only if needed)
make -C tools/vision_cli                            # build the detector for the Mac
.venv-cv4/bin/python tools/test_detector.py host/captures [--show]
```
**Face detector on the board (M8):** sends 6 JPEGs (press the blue button when asked),
then reads each slot back and runs the Mac build on exactly the same pixels:
```bash
.venv/bin/python tools/check_board_detector.py a.jpg b.jpg c.jpg d.jpg e.jpg f.jpg   # or a folder of JPEGs
```
**CNN on the board (M10):** the board's scores must equal TFLite's exactly on the same slots:
```bash
.venv-ml/bin/python tools/check_board_cnn.py --mix      # 3 of your photos + 3 LFW photos
```
After retraining: regenerate the X-CUBE-AI code from the new `ml/out/face_cnn_int8.tflite`
with the pack's `stedgeai generate` command (DESIGN.md §8.4, no CubeMX needed), copy the
`face*` files into `firmware/CM7/X-CUBE-AI/App`, rebuild the M7, run this check again.

The vision files are compiled with `#pragma GCC optimize("O2")` at the top, because the
CubeIDE Debug configuration builds everything at `-O0` (4-6 times slower). Keep the pragma
when adding files to `Common/vision/`.
Photos (`host/captures/`) are personal data and are **git-ignored**.

**Training the CNN (M9):** TensorFlow needs Python 3.12, so it has its own environment:
```bash
uv venv --python 3.12 .venv-ml && VIRTUAL_ENV=.venv-ml uv pip install -r ml/requirements.txt
mkdir -p ml/data/lfw_raw && curl -L -o ml/data/lfw_raw/lfw.parquet \
  https://huggingface.co/datasets/bitmind/lfw/resolve/main/data/train-00000-of-00001.parquet
.venv/bin/python host/take_pic.py --save-only     # photos of you: SPACE = photo, q = quit
.venv-ml/bin/python ml/make_crops.py              # 64x64 crops, made by the board's C code
.venv-ml/bin/python ml/train.py                   # -> ml/out/face_cnn.keras
.venv-ml/bin/python ml/export_tflite.py           # -> ml/out/face_cnn_int8.tflite + threshold
```

## Project-specific settings (read before regenerating with CubeMX)

These are particular to **this** project. A new CubeMX project starts from ST's defaults
and has none of them.

### Clocks (DESIGN.md §4.1)
- HSE **bypass**, 8 MHz from the ST-LINK → PLL1 → **M7 400 MHz, M4 / AXI / AHB 200 MHz, APB 100 MHz**.
- Not 480 MHz: the board feeds the core from the **SMPS**, and in that mode the top voltage
  scale (VOS0) is not available, so the limit is 400 MHz (VOS1).
- **Never change the supply setting** (`PWR_DIRECT_SMPS_SUPPLY`, RCC page). A supply mode that
  does not match the board's wiring can leave the chip unable to boot.
- USART3 is clocked from **PLL3Q = 29.4912 MHz** (fractional PLL, FRACN = 1940), so
  921 600 baud is exact (BRR = 32).

### Memory map (DESIGN.md §5.1)
| RAM | Address (M4 view) | Size | Used for |
|---|---|---|---|
| SRAM1 | 0x3000_0000 | 128 KB | the 6 image slots (160×120), shared with the M7 (`FRAME_STORE`) |
| SRAM2 | 0x1002_0000 | 128 KB | M4 variables, buffers, stack (the M4's only linker RAM) |
| SRAM3 | 0x1004_0000 | 32 KB | JPEG decoder output buffers (`.sram3` section) |
| SRAM4 | 0x3800_0000 | 64 KB | mailbox shared by both cores (`SHARED_CTRL`) |

ST's default M4 linker script gives the M4 **all of SRAM1–3**. This project's
`firmware/CM4/STM32H755ZITX_FLASH.ld` is edited by hand so the M4 uses SRAM2 only, SRAM3
holds the decoder buffers, and SRAM1 stays free for the image slots.

### What CubeMX keeps and what it overwrites
| Item | Where it lives | On GENERATE CODE |
|---|---|---|
| Your code inside `/* USER CODE BEGIN … END */` | `main.c`, `stm32h7xx_it.c`, … | kept |
| Code outside those blocks in generated files | — | **lost**: put logic in our own files (`serial.c`, `photo_rx_fsm.c`, …) |
| Our own files (`Core/Src/*_fsm.c`, `Common/Inc/shared.h`, …) | — | never touched |
| M4 linker script: memory regions, `.sram3` section | `CM4/STM32H755ZITX_FLASH.ld` | kept |
| **Minimum stack / heap size** | `firmware.ioc` (Project Manager → Linker Settings) | **written into the linker script**: M4 stack must stay **0x2000** there |
| Clocks, pins, interrupts, priorities | `firmware.ioc` | regenerated from the `.ioc` |

### X-CUBE-AI (M7 only, network "face")
- If CubeMX asks to **"fix non-optimal clock and peripheral parameters"**, answer **No**:
  it would push the clocks past what the SMPS supply allows.
- CubeMX switches the caches on at the start of the M7's `main()` because of X-CUBE-AI;
  that is fine (`job_mpu_and_caches()` handles it).

### After regenerating, check
1. `git diff firmware/CM4/STM32H755ZITX_FLASH.ld` shows no change to the memory regions or `_Min_Stack_Size`.
   In `firmware/CM7/STM32H755ZITX_FLASH.ld`, `_estack` must still be the end of **DTCMRAM**
   (the `._user_heap_stack` check is in DTCMRAM).
   `firmware/CM7/.cproject` must still list `X-CUBE-AI` as a source folder (otherwise the
   link fails with `undefined reference to ai_face_...`).
2. Both cores build with 0 errors / 0 warnings.
3. `take_pic.py --ping` answers PONG, and a `--files host/captures/testset/*.jpg` run gives 6 ACKs.

## Repository layout
```
DESIGN.md                 specification (kept in sync with the code)
docs/CALL_FLOW.md         a session through both cores, function by function; every name links to
                          its line (VS Code: Cmd+Shift+V, then click). Check links after code
                          changes: python3 tools/check_doc_links.py [--fix]
firmware/                 STM32CubeIDE dual-core project (firmware.ioc = CubeMX settings)
  Common/Inc/shared.h     shared memory map, HSEM IDs, shared structs (both cores)
  Common/vision/          face detector in portable C (builds on the Mac and the M7)
  CM4/Core/Src/           M4: event loop, serial, parser, session, photo receive, shrink, button
  CM7/Core/Src/           M7: boot, MPU + caches, job controller (detector, crop, CNN, vote)
  CM7/X-CUBE-AI/App/      generated CNN "face" (X-CUBE-AI); Middlewares/ST/AI = its runtime
host/                     Mac side: take_pic.py, protocol.py, dump_slot.py
tools/shrink.py           Python copy of the board's shrink (reference + training data)
tools/cascade_to_c.py     OpenCV face model -> C tables for the detector
tools/vision_cli/         Mac build of the board's detector; test_detector.py compares it with OpenCV
tools/check_board_detector.py   board boxes vs Mac boxes on the same slots, M7 time (M8)
tools/check_board_cnn.py        board CNN scores vs TFLite on the same slots (M10)
ml/                       CNN training: crops, Keras model, int8 export (runs in .venv-ml)
```
