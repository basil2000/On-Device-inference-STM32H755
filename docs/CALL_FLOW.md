# Call flow: one session through both cores

How a session moves through the firmware, function by function, and how the two cores and
the interrupts stay in step. **Every function name is a link to its line in the code.**

- **VS Code:** open this file, press **Cmd+Shift+V** (Markdown preview), click a name. In the
  editor itself, **Cmd+click** the link.
- **GitHub:** the links work in the repository view too.
- Line numbers move when code changes. `python3 tools/check_doc_links.py` checks every link
  (`--fix` repairs them). Run it after editing the firmware. A link written as a bare name
  points at the function's definition; a link followed by `(...)` points at that call.

The design behind it is in [DESIGN.md](../DESIGN.md): memory map in section 5.1, state
machines in 7, shared memory in 5.4, signalling in 5.5.

Memory tags used below: **[F1]** flash bank 1 (M7 code), **[F2]** flash bank 2 (M4 code),
**[DTCM]** Data Tightly-Coupled Memory, **[AXI]** AXI SRAM, **[S1]**…**[S4]** SRAM1…SRAM4.
**Shared** = used by both cores.

### Abbreviations

| Short | Stands for | What it is here |
|---|---|---|
| **ACK / NAK** | Acknowledge / Negative acknowledge | the board's "photo stored" / "rejected" replies |
| **AXI** | Advanced eXtensible Interface | ARM's fast bus; "AXI SRAM" is the 512 KB RAM on the M7's main bus |
| **CNN** | Convolutional Neural Network | the "me / not me" classifier |
| **CRC** | Cyclic Redundancy Check | a 32-bit checksum that detects corrupted data; also the hardware unit computing it |
| **D1 / D2 / D3** | power Domains 1, 2, 3 | D1 = the M7 side, D2 = the M4 side, D3 = always on; each has its own bus and memories |
| **DMA** | Direct Memory Access | a hardware unit that copies data (here UART bytes → RAM) without the CPU |
| **DMB** | Data Memory Barrier | an instruction: all memory writes before it finish before any write after it |
| **DTCM** | Data Tightly-Coupled Memory | 128 KB RAM wired straight to the M7 core: no cache, no wait; the M4 cannot reach it |
| **DWT** | Data Watchpoint and Trace | a debug block in the M7; we use its cycle counter to time code |
| **FSM** | Finite State Machine | the session, parser, photo, button, LED and job controllers |
| **GPIO** | General-Purpose Input/Output | the pins for the LEDs and the button |
| **HAL** | Hardware Abstraction Layer | ST's driver library (`HAL_…` functions) |
| **HSEM** | Hardware SEMaphore | a hardware lock both cores can see; releasing one interrupts the other core (our "doorbell") |
| **ITCM** | Instruction Tightly-Coupled Memory | 64 KB RAM for M7 code that must run with no wait; unused here |
| **JPEG** | Joint Photographic Experts Group | the photo format; also the hardware unit that decodes it |
| **LED** | Light-Emitting Diode | the green, yellow and red lights on the board |
| **MPU** | Memory Protection Unit | sets per-region rules in the M7 (e.g. "SRAM4: do not cache") |
| **NVIC** | Nested Vectored Interrupt Controller | each core's interrupt controller |
| **SCB** | System Control Block | each core's control registers (caches, reset, sleep) |
| **SRAM** | Static Random-Access Memory | normal RAM; SRAM1…SRAM4 are the 4 RAMs in the D2/D3 domains |
| **ST-LINK** | ST's debug probe | the chip on the Nucleo that flashes the board and passes the UART to USB |
| **STOP** | STOP mode | a deep-sleep mode; the M4 waits in it at boot |
| **SysTick** | System Tick timer | each core's 1 ms timer (`HAL_GetTick`) |
| **UART / USART** | Universal (Synchronous/) Asynchronous Receiver-Transmitter | the serial port; USART3 talks to the Mac |
| **WFI** | Wait For Interrupt | an instruction that sleeps until an interrupt arrives |
| **X-CUBE-AI** | ST's AI package | turns the trained model into C code for the M7 |

---

## 1. The three kinds of synchronisation

| Level | Problem | How it is solved |
|---|---|---|
| **Inside the M4** | Interrupts (UART + DMA (Direct Memory Access), JPEG decoder, button, HSEM (Hardware SEMaphore)) can fire at any time | Interrupt handlers never run state-machine logic. They push a small **event** into a queue ([`evq_push`](../firmware/CM4/Core/Src/evq.c#L21)). The main loop takes events out one at a time ([`evq_pop`](../firmware/CM4/Core/Src/evq.c#L47)) and runs each to completion, so two handlers never interleave and no locks are needed. |
| **Between the cores** | Two CPUs use the same memory | Data is written to shared memory, then `__DMB()` (Data Memory Barrier: all earlier writes finish first), then an **HSEM doorbell**: releasing a hardware semaphore interrupts the other core ("go and look"). |
| **M7 cache** | The M7 may hold an old copy of memory the M4 changed | The M7 **invalidates** a slot's cache lines before reading it; the mailbox in SRAM4 is never cached (MPU, Memory Protection Unit, [`job_mpu_and_caches`](../firmware/CM7/Core/Src/job_fsm.c#L97)). |

Shared memory ([shared.h](../firmware/Common/Inc/shared.h)): the 6 photo slots `FRAME_STORE`
in SRAM1 (written by the M4, read by the M7) and the mailbox `SHARED_CTRL` in SRAM4 (session
state from the M4, results from the M7).

---

## 2. Memory: where code and data live

The STM32H755 has one address space (every byte has a 32-bit address) with several
separate memories in it. Both cores see the same addresses, but each memory sits on a bus
that belongs to one "power domain" (D1 = the M7 side, D2 = the M4 side, D3 = always-on), and
**our design gives each memory one job**:

| Address | Memory (size) | Used by | Contents in this project |
|---|---|---|---|
| 0x0000_0000 | **ITCM** (Instruction Tightly-Coupled Memory), 64 KB | M7 only | unused |
| 0x0800_0000 | **Flash bank 1**, 1 MB **[F1]** | M7 code | M7 vector table + startup + program (40 KB), Haar cascade 114 KB, CNN weights 4 KB, X-CUBE-AI runtime |
| 0x0810_0000 | **Flash bank 2**, 1 MB **[F2]** | M4 code | M4 vector table + startup + program (57 KB) |
| 0x2000_0000 | **DTCM** (Data Tightly-Coupled Memory), 128 KB **[DTCM]** | M7 only | M7 stack (from the top down) + heap |
| 0x2400_0000 | **AXI SRAM** (static RAM on the Advanced eXtensible Interface bus, D1 domain), 512 KB **[AXI]** | M7 | M7 variables ~300 KB: slot copy, integral images, pyramid level, hit list, CNN activations, crop |
| 0x3000_0000 | **SRAM1** (static RAM 1, D2 domain), 128 KB **[S1]** | **SHARED** | the 6 photo slots `FRAME_STORE` (6 × 19 200 B), written by the M4, read by the M7 |
| 0x3002_0000 | **SRAM2** (static RAM 2, D2 domain), 128 KB **[S2]** | M4 | M4 variables + stack: UART ring, chunk buffers, shrink sums, event queue |
| 0x3004_0000 | **SRAM3** (static RAM 3, D2 domain), 32 KB **[S3]** | M4 | JPEG decoder output buffers (section `.sram3`) |
| 0x3800_0000 | **SRAM4** (static RAM 4, D3 always-on domain), 64 KB **[S4]** | **SHARED** | mailbox `SHARED_CTRL`: session, slot mask, results |
| 0x4000_0000… | peripheral registers | see the table below | |
| 0xE000_0000 | core registers | each core its own | NVIC (interrupt controller), SysTick (1 ms timer), SCB (system control), the M7's DWT cycle counter |

- **Code is never shared at run time.** Each core runs its own program from its own flash
  bank: [`firmware_CM7`](../firmware/CM7/STM32H755ZITX_FLASH.ld) links to bank 1, [`firmware_CM4`](../firmware/CM4/STM32H755ZITX_FLASH.ld)
  to bank 2. Files under `Common/` (e.g. [shared.h](../firmware/Common/Inc/shared.h)) are compiled
  into **both** programs separately; the vision code is switched off for the M4
  (`#if !defined(CORE_CM4)`).
- **Data is shared only in two places:** SRAM1 (the slots, [`FRAME_STORE_ADDR`](../firmware/Common/Inc/shared.h#L45)) and
  SRAM4 (the mailbox, [`SHARED_CTRL_ADDR`](../firmware/Common/Inc/shared.h#L53)). Both are left out of both linker
  scripts, so the compiler never puts anything else there; the code reaches them through
  fixed pointers.
- **The M4 links SRAM2/SRAM3 at 0x1002_0000 / 0x1004_0000**, an alias the M4's bus provides
  for the same memory as 0x3002_0000 / 0x3004_0000. Its linker script uses only SRAM2 as
  "RAM", so SRAM1 stays free for the slots.
- **Caches:** only the M7 has them (16 KB instruction cache + 16 KB data cache: small fast copies of recently used memory). That is why the M7
  invalidates a slot before reading it, and why the MPU marks SRAM4 as not cacheable
  ([`job_mpu_and_caches`](../firmware/CM7/Core/Src/job_fsm.c#L97)). The M4 has no data cache, so it always sees memory as it is.
- **The M7 must switch on SRAM1's clock** before it can read the slots (it is in the M4's
  domain): [`__HAL_RCC_D2SRAM1_CLK_ENABLE`](../firmware/CM7/Core/Src/job_fsm.c#L141).

**Biggest variables, and where they are:**

| Variable | Size | Where | Core | Purpose |
|---|---|---|---|---|
| [`rx_ring`](../firmware/CM4/Core/Src/serial.c#L23) | 16 KB | S2 | M4 | UART DMA ring buffer |
| [`payload`](../firmware/CM4/Core/Src/parser_fsm.c#L40) | 4 KB | S2 | M4 | the frame being parsed |
| [`chunk_buf`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L49) | 2 × 4 KB | S2 | M4 | JPEG bytes waiting for the decoder |
| [`out_buf`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L50) | 2 × 12 KB | S3 | M4 | decoded pixel blocks from the JPEG unit |
| [`sum`](../firmware/CM4/Core/Src/shrink.c#L30), [`cnt`](../firmware/CM4/Core/Src/shrink.c#L31) | 38 + 19 KB | S2 | M4 | shrink accumulators (per output pixel) |
| [`xmap`](../firmware/CM4/Core/Src/shrink.c#L28), [`ymap`](../firmware/CM4/Core/Src/shrink.c#L29) | 2 × 4 KB | S2 | M4 | photo column / row → slot column / row |
| [`q`](../firmware/CM4/Core/Src/evq.c#L17) | small | S2 | M4 | event queue |
| `FRAME_STORE` | 115 KB | **S1** | **both** | the 6 slots, 160×120 each |
| `SHARED_CTRL` | 160 B | **S4** | **both** | the mailbox |
| [`frame`](../firmware/CM7/Core/Src/job_fsm.c#L52) | 19 KB | AXI | M7 | private copy of the slot being processed |
| [`isum`](../firmware/Common/vision/haar_detect.c#L35), [`isq`](../firmware/Common/vision/haar_detect.c#L36) | 2 × 76 KB | AXI | M7 | integral images |
| [`level`](../firmware/Common/vision/haar_detect.c#L34), [`hits`](../firmware/Common/vision/haar_detect.c#L37) | 19 + 16 KB | AXI | M7 | pyramid level, raw detections |
| [`face_act`](../firmware/CM7/Core/Src/job_fsm.c#L47), [`crop`](../firmware/CM7/Core/Src/job_fsm.c#L48) | 10 + 4 KB | AXI | M7 | CNN activations, 64×64 face |
| [`stumps`](../firmware/Common/vision/cascade_frontalface.c#L61) | 114 KB | F1 | M7 | Haar cascade (read-only) |
| [`s_face_weights_array_u64`](../firmware/CM7/X-CUBE-AI/App/face_data_params.c#L32) | 4 KB | F1 | M7 | CNN weights (read-only) |
| stacks | 8 KB / rest of DTCM | S2 top / DTCM top | M4 / M7 | function calls, local variables |

**Peripherals: one owner each** (registers are memory addresses too):

| Peripheral | Address | Domain | Owner | Used for |
|---|---|---|---|---|
| USART3 (Universal Synchronous/Asynchronous Receiver-Transmitter 3) | 0x4000_4800 | D2 | M4 | serial link to the Mac (via the ST-LINK) |
| DMA1 (Direct Memory Access 1) stream 0 | 0x4002_0000 | D2 | M4 | UART bytes → `rx_ring` without the CPU |
| JPEG codec (hardware JPEG decoder) | 0x5200_3000 | D1 | M4 | decoding the photos |
| CRC unit (Cyclic Redundancy Check) | 0x5802_4C00 | D3 | M4 | CRC-32 of frames and files |
| GPIO B, C, E (General-Purpose Input/Output ports) | 0x5802_0400… | D3 | M4 | LEDs (PB0, PB14, PE1), blue button (PC13) |
| HSEM (Hardware SEMaphore) | 0x5802_6400 | D3 | **both** | the doorbells (IDs 0, 1, 2) |

---

## 3. Boot: from reset to READY

```
RESET ──┬─ M7: boot address 0x0800_0000 (F1) ── vector table word 0 = stack top (DTCM), word 1 = Reset_Handler
        └─ M4: boot address 0x0810_0000 (F2) ── vector table word 0 = stack top (SRAM2), word 1 = Reset_Handler
```

Both cores start at the same moment, each in its own copy of the startup code
([`Reset_Handler`](../firmware/CM7/Core/Startup/startup_stm32h755zitx.s#L60) on the M7, [`Reset_Handler`](../firmware/CM4/Core/Startup/startup_stm32h755zitx.s#L60) on the M4), which does the same three things:
[`SystemInit`](../firmware/Common/Src/system_stm32h7xx_dualcore_boot_cm4_cm7.c#L180) (basic chip setup; a `Common` file compiled into both),
copy initial values of variables (`.data`) from flash to RAM, zero all other variables (`.bss`),
then [`main`](../firmware/CM7/Core/Startup/startup_stm32h755zitx.s#L101).

**Boot sync** (the M7 sets up the shared things before the M4 may use them):

| Step | M4 ([`main`](../firmware/CM4/Core/Src/main.c#L110)) | M7 ([`main`](../firmware/CM7/Core/Src/main.c#L78)) |
|---|---|---|
| 1 | enable the HSEM 0 interrupt ([`HAL_HSEM_ActivateNotification`](../firmware/CM4/Core/Src/main.c#L122)), then sleep in STOP mode ([`HAL_PWREx_EnterSTOPMode`](../firmware/CM4/Core/Src/main.c#L128)) | wait until the M4 is asleep ([`RCC_FLAG_D2CKRDY`](../firmware/CM7/Core/Src/main.c#L102)) |
| 2 | (asleep) | [`HAL_Init`](../firmware/CM7/Core/Src/main.c#L112); MPU + caches ([`job_mpu_and_caches`](../firmware/CM7/Core/Src/main.c#L118)); clear the mailbox ([`memset`](../firmware/CM7/Core/Src/main.c#L122)`(SHARED_CTRL)`, then `magic`) |
| 3 | (asleep) | clocks to 400 / 200 MHz for the whole chip ([`SystemClock_Config`](../firmware/CM7/Core/Src/main.c#L128)) |
| 4 | wakes up | release HSEM 0 ([`HAL_HSEM_Release`](../firmware/CM7/Core/Src/main.c#L138)) → wakes the M4 |
| 5 | [`HAL_Init`](../firmware/CM4/Core/Src/main.c#L137); its peripherals ([`MX_GPIO_Init`](../firmware/CM4/Core/Src/main.c#L148), DMA, USART3, CRC, JPEG) | [`job_init`](../firmware/CM7/Core/Src/main.c#L156): cycle counter, SRAM1 clock, CNN created |
| 6 | [`parser_init`](../firmware/CM4/Core/Src/main.c#L165), [`button_init`](../firmware/CM4/Core/Src/main.c#L166), [`serial_init`](../firmware/CM4/Core/Src/main.c#L167) (DMA starts), [`led_init`](../firmware/CM4/Core/Src/main.c#L168), [`session_init`](../firmware/CM4/Core/Src/main.c#L169) (session 1, WAIT_CM7) | [`job_announce_ready`](../firmware/CM7/Core/Src/main.c#L157): `cm7_ready = 1`, ring HSEM 0 |
| 7 | `EV_CM7_READY` → `READY` to the Mac, green LED | sleeps in `job_poll` until a doorbell |

The order matters: the mailbox is cleared (step 2) **before** the M4 can run (step 4), so the
M4's first session number cannot be wiped, and the clocks are set once, by the M7, for both.

---

## 4. Overview

```
 Mac ──UART──► M4: receive, check, decode, shrink ──► slot i (SRAM1) ──► ring HSEM 1   ×6 photos
                                                        │                    │
                                                        │                    ▼
                                                        │   M7 (meanwhile): copy slot i, detect, crop, CNN,
                                                        │                   result i stamped with the session
               M4 ◄────────────── ring HSEM 2 ──────────┴── M7: all 6 done → vote (~0.15 s after the last photo)
 Mac ◄──UART── M4: FACE ×6, TIME ×6, RESULT; LEDs show the outcome
```

The M7 processes photo *i* while photo *i+1* is still being transferred ("pipelined",
[DESIGN.md 7.10](../DESIGN.md)). It never talks to the Mac: results wait in the mailbox and
the M4 sends them all at the end.

---

## 5. M4: one photo arrives (repeats for photos 0 to 5)

**Hardware, no CPU:** USART3 receives bytes and DMA copies them into the 16 KB ring buffer
[`rx_ring`](../firmware/CM4/Core/Src/serial.c#L23) **[S2]** (started in [`serial_init`](../firmware/CM4/Core/Src/serial.c#L41)). Interrupts only fire for
errors ([`HAL_UART_ErrorCallback`](../firmware/CM4/Core/Src/serial.c#L91)).

**M4 main loop** in [`main`](../firmware/CM4/Core/Src/main.c#L110), forever:

1. [`serial_poll`](../firmware/CM4/Core/Src/main.c#L182)`(parser_feed)`: hands every new byte from the ring ([`serial_poll`](../firmware/CM4/Core/Src/serial.c#L52)) to
   - [`parser_feed`](../firmware/CM4/Core/Src/parser_fsm.c#L83) (FSM-2, byte by byte, into [`payload`](../firmware/CM4/Core/Src/parser_fsm.c#L40) **[S2]**). When a frame with a good CRC is complete:
     - [`emit_frame`](../firmware/CM4/Core/Src/parser_fsm.c#L54) → `evq_push(EV_FRAME)` (queue [`q`](../firmware/CM4/Core/Src/evq.c#L17) **[S2]**)
2. Timers: [`parser_tick`](../firmware/CM4/Core/Src/main.c#L186), [`button_tick`](../firmware/CM4/Core/Src/main.c#L187), [`session_tick`](../firmware/CM4/Core/Src/main.c#L188) (frame gaps, debounce, 60 s / 5 s / 3 s timeouts).
3. [`evq_pop`](../firmware/CM4/Core/Src/main.c#L192) → [`dispatch`](../firmware/CM4/Core/Src/main.c#L83) → one handler per event:
   - **EV_FRAME** → [`session_on_event`](../firmware/CM4/Core/Src/session_fsm.c#L311) → [`on_frame`](../firmware/CM4/Core/Src/session_fsm.c#L171) → (only when ARMED) [`photo_rx_on_frame`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L451) (FSM-3):
     - START → [`on_start`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L322) → `START_OK n`
     - CHUNK → [`on_chunk`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L355) (copies the bytes into [`chunk_buf`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L49) **[S2]**) → [`feed_codec`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L193) (the first piece starts the decoder: [`HAL_JPEG_Decode_IT`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L213)) → [`send_ok`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L93) `OK n seq`
     - END → [`on_end`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L421): whole-file CRC; finish now or once the decoder is done
4. [`led_tick`](../firmware/CM4/Core/Src/main.c#L198) runs the current LED pattern ([`led_tick`](../firmware/CM4/Core/Src/led_fsm.c#L75)).

**JPEG decoder interrupts** ([`JPEG_IRQHandler`](../firmware/CM4/Core/Src/stm32h7xx_it.c#L248) → HAL → our callbacks; they only post events). The JPEG unit reads from `chunk_buf` **[S2]** and writes pixel blocks into [`out_buf`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L50) **[S3]**:

| Callback | Posts | Handled in [`photo_rx_on_codec_event`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L462) by |
|---|---|---|
| [`HAL_JPEG_GetDataCallback`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L233) (wants more input) | EV_JPEG_NEED_DATA | sending the delayed `OK` so the Mac sends the next chunk |
| [`HAL_JPEG_InfoReadyCallback`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L265) (header read) | EV_JPEG_INFO | [`shrink_begin`](../firmware/CM4/Core/Src/shrink.c#L41): size, 4:3 crop, lookup tables |
| [`HAL_JPEG_DataReadyCallback`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L276) (pixels ready) | EV_JPEG_DATA | [`shrink_feed`](../firmware/CM4/Core/Src/shrink.c#L85): add the pixels from `out_buf` **[S3]** to [`sum`](../firmware/CM4/Core/Src/shrink.c#L30) / [`cnt`](../firmware/CM4/Core/Src/shrink.c#L31) **[S2]** |
| [`HAL_JPEG_DecodeCpltCallback`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L295) (all decoded) | EV_JPEG_DONE | [`finalize`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L161) (below) |
| [`HAL_JPEG_ErrorCallback`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L301) | EV_JPEG_ERR | [`fail`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L150) → `NAK n - JPEG` |

**Photo complete:** [`finalize`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L161)
- [`shrink_finish`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L163)`(FRAME_STORE->px[n])`: `sum / cnt` **[S2]** → slot n **[S1, shared]**. **The only write to slot n**, all 19 200 pixels at once ([`shrink_finish`](../firmware/CM4/Core/Src/shrink.c#L125)). During decoding the slot is never touched.
- [`send_ack`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L171)`(n)` → `ACK n 1920x1080` to the Mac
- [`push_photo_event`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L172)`(EV_PHOTO_OK, n)` → event queue

**EV_PHOTO_OK** → [`on_photo_ok`](../firmware/CM4/Core/Src/session_fsm.c#L242) (FSM-1), after **every** photo:
- `__DMB()` (the slot pixels are written), set bit *n* in `slot_valid_mask` (mailbox **[S4, shared]**), `__DMB()`
- ring the doorbell [`HAL_HSEM_FastTake`](../firmware/CM4/Core/Src/session_fsm.c#L251)`(HSEM_JOB)` + `HAL_HSEM_Release` → **interrupt on the M7**, which starts on this photo while the Mac sends the next one
- `n++`; after photo 6 the session enters PROC_WAIT (LED yellow blinking, ~0.15 s)

---

## 6. M7: processing each photo as it arrives

**Waiting:** the M7 main loop ([`main`](../firmware/CM7/Core/Src/main.c#L78)) calls [`job_poll`](../firmware/CM7/Core/Src/main.c#L167) forever; with nothing to do, [`job_poll`](../firmware/CM7/Core/Src/job_fsm.c#L276) sleeps with [`__WFI`](../firmware/CM7/Core/Src/job_fsm.c#L285)`()` (wait for interrupt).

**Doorbell:** [`HSEM1_IRQHandler`](../firmware/CM7/Core/Src/stm32h7xx_it.c#L204) → `HAL_HSEM_IRQHandler` → [`HAL_HSEM_FreeCallback`](../firmware/CM7/Core/Src/main.c#L236) → [`job_on_hsem`](../firmware/CM7/Core/Src/job_fsm.c#L289): [`job_pending = 1`](../firmware/CM7/Core/Src/job_fsm.c#L293) and re-enable the notification. The interrupt only sets a flag; the work happens in the main loop.

**SCAN:** [`job_poll`](../firmware/CM7/Core/Src/job_fsm.c#L276) → [`run_jobs`](../firmware/CM7/Core/Src/job_fsm.c#L245). Doorbells are not counted (two while busy look like one); instead, on every wake-up:
- read `session_id` (= *s*) and `slot_valid_mask`
- a slot *i* that is stored and not yet done for *s* (`res_sid[i] != s`)? → [`process_slot`](../firmware/CM7/Core/Src/job_fsm.c#L165)`(i, s)`, then scan again
- none left: if all six are done for *s* and not yet published → [`publish`](../firmware/CM7/Core/Src/job_fsm.c#L222)`(s, JOB_DONE)`; then back to sleep

**PROCESS** [`process_slot`](../firmware/CM7/Core/Src/job_fsm.c#L165)`(i, s)`:
1. [`SCB_InvalidateDCache_by_Addr`](../firmware/CM7/Core/Src/job_fsm.c#L173)`(slot i)`: drop stale cache lines
2. [`memcpy`](../firmware/CM7/Core/Src/job_fsm.c#L174)`(frame ← slot i)`: slot **[S1]** → [`frame`](../firmware/CM7/Core/Src/job_fsm.c#L52) **[AXI]** (~20 µs). Everything after this works on the M7's own copy
3. `__DMB()`, then: still session *s* and bit *i* still set? If not, a new session may be writing the slot: [`m7_discards++`](../firmware/CM7/Core/Src/job_fsm.c#L178), return
4. [`detect_face`](../firmware/CM7/Core/Src/job_fsm.c#L82): [`vj_equalize`](../firmware/Common/vision/equalize.c#L20) → [`vj_detect`](../firmware/Common/vision/haar_detect.c#L162) (pyramid `level` + integral images `isum`/`isq` **[AXI]**, cascade [`stumps`](../firmware/Common/vision/cascade_frontalface.c#L61) **[F1]**; [`window_is_face`](../firmware/Common/vision/haar_detect.c#L53) per window, [`group`](../firmware/Common/vision/haar_detect.c#L104)) → largest box (~100 ms); if a face: [`vj_crop`](../firmware/Common/vision/crop.c#L42) (64×64, equalised, into `crop` **[AXI]**) → [`cnn_score`](../firmware/CM7/Core/Src/job_fsm.c#L71): `pixel − 128` into the input inside [`face_act`](../firmware/CM7/Core/Src/job_fsm.c#L47) **[AXI]** → [`ai_face_run`](../firmware/CM7/X-CUBE-AI/App/face.c#L1325) (weights **[F1]**, ~3 ms)
5. still session *s*? If not (cancelled meanwhile): [`m7_discards++`](../firmware/CM7/Core/Src/job_fsm.c#L197), return. Else box, score, cycles → mailbox **[S4]** → `__DMB()` → [`res_sid[i] = s`](../firmware/CM7/Core/Src/job_fsm.c#L210) (the stamp comes last)

**DECIDE + PUBLISH** [`publish`](../firmware/CM7/Core/Src/job_fsm.c#L222): votes (`score ≥ FACE_THRESHOLD_Q`) → `yes_votes`, `decision`, `status = DONE` → `__DMB()` → [`result_sid = s`](../firmware/CM7/Core/Src/job_fsm.c#L235) → [`HAL_HSEM_FastTake`](../firmware/CM7/Core/Src/job_fsm.c#L237)`(HSEM_RESULT)` + `HAL_HSEM_Release` → **interrupt on the M4**.

---

## 7. M4: results back to the Mac

[`HSEM2_IRQHandler`](../firmware/CM4/Core/Src/stm32h7xx_it.c#L262) → `HAL_HSEM_IRQHandler` → [`HAL_HSEM_FreeCallback`](../firmware/CM4/Core/Src/main.c#L210) → `evq_push(EV_RESULT)` (only an event again)

→ [`dispatch`](../firmware/CM4/Core/Src/main.c#L83) → [`session_on_event`](../firmware/CM4/Core/Src/session_fsm.c#L311) → [`on_result`](../firmware/CM4/Core/Src/session_fsm.c#L263):
- `result_sid != session_id`: a result of an older session, ignored
- `status == DONE`: read the results from the mailbox **[S4]**, then [`serial_send_line`](../firmware/CM4/Core/Src/serial.c#L70) `FACE …` ×6, `TIME …` ×6, `RESULT MATCH 6/6` (USART3, byte by byte)
- [`enter`](../firmware/CM4/Core/Src/session_fsm.c#L85)`(S_SHOW_RESULT)` → [`show`](../firmware/CM4/Core/Src/session_fsm.c#L69) → [`led_set`](../firmware/CM4/Core/Src/led_fsm.c#L60)`(PAT_MATCH or PAT_NOMATCH)`: blinking green or red until the next press

---

## 8. Other event sources

- **Blue button:** [`EXTI15_10_IRQHandler`](../firmware/CM4/Core/Src/stm32h7xx_it.c#L234) → [`HAL_GPIO_EXTI_Callback`](../firmware/CM4/Core/Src/button_fsm.c#L91) → `EV_BTN_EDGE` → [`button_on_edge`](../firmware/CM4/Core/Src/button_fsm.c#L37); after 20 ms of stable level [`button_tick`](../firmware/CM4/Core/Src/button_fsm.c#L47) pushes `EV_BTN` → [`on_button`](../firmware/CM4/Core/Src/session_fsm.c#L159) → [`arm`](../firmware/CM4/Core/Src/session_fsm.c#L132) → [`new_session`](../firmware/CM4/Core/Src/session_fsm.c#L124): `slot_valid_mask = 0` → `__DMB()` → `session_id++` (this order: the M7 never sees the new number with old slots), `ARMED`, yellow LED. Cancel, timeout and errors call [`new_session`](../firmware/CM4/Core/Src/session_fsm.c#L124) too ([`to_idle`](../firmware/CM4/Core/Src/session_fsm.c#L143), [`to_error`](../firmware/CM4/Core/Src/session_fsm.c#L151)), so results the M7 is still producing for the old session are dropped. At boot [`session_init`](../firmware/CM4/Core/Src/session_fsm.c#L112) starts session 1, so 0 always means "no session".
- **M7 ready at boot:** [`job_announce_ready`](../firmware/CM7/Core/Src/job_fsm.c#L150) rings HSEM 0 → M4 `EV_CM7_READY` → [`cm7_is_ready`](../firmware/CM4/Core/Src/session_fsm.c#L302) → `READY` to the Mac, green LED.
- **Timeouts:** [`session_tick`](../firmware/CM4/Core/Src/session_fsm.c#L326) (60 s armed without data, 5 s M7 result), [`photo_rx_tick`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L519) (10 s gap inside a photo), [`parser_tick`](../firmware/CM4/Core/Src/parser_fsm.c#L155) (100 ms gap inside a frame).

---

## 9. What the pipeline changed (tag `v2-pipeline`)

Before it (tag `v1-batch`) the M4 rang the M7 once, after photo 6, and the M7 processed all six
photos in one go: RESULT came 840 ms after the last ACK. Now:

| Where | Before | Now |
|---|---|---|
| [`arm`](../firmware/CM4/Core/Src/session_fsm.c#L132) | mask = 0, `job_id++` | [`new_session`](../firmware/CM4/Core/Src/session_fsm.c#L124): mask = 0 → `__DMB()` → `session_id++` |
| [`on_photo_ok`](../firmware/CM4/Core/Src/session_fsm.c#L242) | ring HSEM 1 after photo 6 | `__DMB()` → set bit n → `__DMB()` → ring HSEM 1 after **every** photo |
| cancel / timeout / error | back to IDLE / ERROR | also retire the session ([`new_session`](../firmware/CM4/Core/Src/session_fsm.c#L124)) |
| M7 job | one loop over all 6 slots | [`run_jobs`](../firmware/CM7/Core/Src/job_fsm.c#L245) scan → [`process_slot`](../firmware/CM7/Core/Src/job_fsm.c#L165) with copy-then-recheck → [`publish`](../firmware/CM7/Core/Src/job_fsm.c#L222) |
| [`on_result`](../firmware/CM4/Core/Src/session_fsm.c#L263) | trust the result | accept it only if `result_sid == session_id` |

```
time ──────────────────────────────────────────────────────────────────────────────►
M4  │ photo 0 …│fin│ photo 1 …│fin│ … │ photo 5 …│fin│wait│send lines, LED│
HSEM│            └─JOB─┐         └─JOB─┐           └─JOB─┐    ▲ RESULT
M7  │  sleep ........ │copy│detect+CNN 0│ sleep │copy│ 1 │ … │copy│ 5 │decide│
```

Measured: RESULT **150 ms** after the last ACK (840 ms before), the same boxes and scores;
cancelling while the M7 works on a photo drops that result (`m7_discards`). Details and the
list of race cases: [DESIGN.md 7.10](../DESIGN.md).
