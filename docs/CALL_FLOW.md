# Call flow: one session through both cores

How a session moves through the firmware, function by function, and how the two cores and
the interrupts stay in step. **Every function name is a link to its line in the code.**

- **VS Code:** open this file, press **Cmd+Shift+V** (Markdown preview), click a name. In the
  editor itself, **Cmd+click** the link.
- **GitHub:** the links work in the repository view too.
- Line numbers move when code changes. `python3 tools/check_doc_links.py` checks every link
  (`--fix` repairs them). Run it after editing the firmware. A link written as a bare name
  points at the function's definition; a link followed by `(...)` points at that call.

The design behind it is in [DESIGN.md](../DESIGN.md): state machines in section 7, shared
memory in 5.4, signalling in 5.5.

---

## 1. The three kinds of synchronisation

| Level | Problem | How it is solved |
|---|---|---|
| **Inside the M4** | Interrupts (UART DMA, JPEG decoder, button, HSEM) can fire at any time | Interrupt handlers never run state-machine logic. They push a small **event** into a queue ([`evq_push`](../firmware/CM4/Core/Src/evq.c#L21)). The main loop takes events out one at a time ([`evq_pop`](../firmware/CM4/Core/Src/evq.c#L47)) and runs each to completion, so two handlers never interleave and no locks are needed. |
| **Between the cores** | Two CPUs use the same memory | Data is written to shared memory, then `__DMB()` (all earlier writes finish first), then an **HSEM doorbell**: releasing a hardware semaphore interrupts the other core ("go and look"). |
| **M7 cache** | The M7 may hold an old copy of memory the M4 changed | The M7 **invalidates** a slot's cache lines before reading it; the mailbox in SRAM4 is never cached (MPU, [`job_mpu_and_caches`](../firmware/CM7/Core/Src/job_fsm.c#L108)). |

Shared memory ([shared.h](../firmware/Common/Inc/shared.h)): the 6 photo slots `FRAME_STORE`
in SRAM1 (written by the M4, read by the M7) and the mailbox `SHARED_CTRL` in SRAM4 (session
state from the M4, results from the M7).

---

## 2. Overview

```
 Mac ──UART──► M4: receive, check, decode, shrink ──► slot i (SRAM1)        ×6 photos
                                                        │
               M4: after photo 6: __DMB, ring HSEM 1 ───┼──────► M7 wakes up
                                                        │        for each slot: copy, detect, crop, CNN
               M4 ◄────────────────── ring HSEM 2 ──────┼─────── results + decision in SHARED_CTRL (SRAM4)
 Mac ◄──UART── M4: FACE ×6, TIME ×6, RESULT; LEDs show the outcome
```

---

## 3. M4: one photo arrives (repeats for photos 0 to 5)

**Hardware, no CPU:** USART3 receives bytes and DMA copies them into a 16 KB ring buffer
(started in [`serial_init`](../firmware/CM4/Core/Src/serial.c#L41)). Interrupts only fire for
errors ([`HAL_UART_ErrorCallback`](../firmware/CM4/Core/Src/serial.c#L91)).

**M4 main loop** in [`main`](../firmware/CM4/Core/Src/main.c#L110), forever:

1. [`serial_poll`](../firmware/CM4/Core/Src/main.c#L182)`(parser_feed)`: hands every new byte from the ring ([`serial_poll`](../firmware/CM4/Core/Src/serial.c#L52)) to
   - [`parser_feed`](../firmware/CM4/Core/Src/parser_fsm.c#L83) (FSM-2, byte by byte). When a frame with a good CRC is complete:
     - [`emit_frame`](../firmware/CM4/Core/Src/parser_fsm.c#L54) → `evq_push(EV_FRAME)`
2. Timers: [`parser_tick`](../firmware/CM4/Core/Src/main.c#L186), [`button_tick`](../firmware/CM4/Core/Src/main.c#L187), [`session_tick`](../firmware/CM4/Core/Src/main.c#L188) (frame gaps, debounce, 60 s / 5 s / 3 s timeouts).
3. [`evq_pop`](../firmware/CM4/Core/Src/main.c#L192) → [`dispatch`](../firmware/CM4/Core/Src/main.c#L83) → one handler per event:
   - **EV_FRAME** → [`session_on_event`](../firmware/CM4/Core/Src/session_fsm.c#L286) → [`on_frame`](../firmware/CM4/Core/Src/session_fsm.c#L150) → (only when ARMED) [`photo_rx_on_frame`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L451) (FSM-3):
     - START → [`on_start`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L322) → `START_OK n`
     - CHUNK → [`on_chunk`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L355) → [`feed_codec`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L193) (the first piece starts the decoder: [`HAL_JPEG_Decode_IT`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L213)) → [`send_ok`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L93) `OK n seq`
     - END → [`on_end`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L421): whole-file CRC; finish now or once the decoder is done
4. [`led_tick`](../firmware/CM4/Core/Src/main.c#L198) runs the current LED pattern ([`led_tick`](../firmware/CM4/Core/Src/led_fsm.c#L75)).

**JPEG decoder interrupts** ([`JPEG_IRQHandler`](../firmware/CM4/Core/Src/stm32h7xx_it.c#L248) → HAL → our callbacks; they only post events):

| Callback | Posts | Handled in [`photo_rx_on_codec_event`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L462) by |
|---|---|---|
| [`HAL_JPEG_GetDataCallback`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L233) (wants more input) | EV_JPEG_NEED_DATA | sending the delayed `OK` so the Mac sends the next chunk |
| [`HAL_JPEG_InfoReadyCallback`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L265) (header read) | EV_JPEG_INFO | [`shrink_begin`](../firmware/CM4/Core/Src/shrink.c#L41): size, 4:3 crop, lookup tables |
| [`HAL_JPEG_DataReadyCallback`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L276) (pixels ready) | EV_JPEG_DATA | [`shrink_feed`](../firmware/CM4/Core/Src/shrink.c#L85): add the pixels to the per-output-pixel sums (SRAM2) |
| [`HAL_JPEG_DecodeCpltCallback`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L295) (all decoded) | EV_JPEG_DONE | [`finalize`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L161) (below) |
| [`HAL_JPEG_ErrorCallback`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L301) | EV_JPEG_ERR | [`fail`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L150) → `NAK n - JPEG` |

**Photo complete:** [`finalize`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L161)
- [`shrink_finish`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L163)`(FRAME_STORE->px[n])`: **the only write to slot n**, all 19 200 pixels at once ([`shrink_finish`](../firmware/CM4/Core/Src/shrink.c#L125)). During decoding the slot is never touched.
- [`send_ack`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L171)`(n)` → `ACK n 1920x1080` to the Mac
- [`push_photo_event`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L172)`(EV_PHOTO_OK, n)` → event queue

**EV_PHOTO_OK** → [`on_photo_ok`](../firmware/CM4/Core/Src/session_fsm.c#L221) (FSM-1):
- [`slot_valid_mask`](../firmware/CM4/Core/Src/session_fsm.c#L225)` |= bit n`, `n++`
- photos 1 to 5: nothing else. **Photo 6:** `status = PENDING`, [`__DMB`](../firmware/CM4/Core/Src/session_fsm.c#L231)`()`, then ring the doorbell [`HAL_HSEM_FastTake`](../firmware/CM4/Core/Src/session_fsm.c#L232)`(HSEM_JOB)` + `HAL_HSEM_Release` → **interrupt on the M7**; the session enters PROC_WAIT (LED yellow blinking).

---

## 4. M7: processing the job

**Waiting:** the M7 main loop ([`main`](../firmware/CM7/Core/Src/main.c#L78)) calls [`job_poll`](../firmware/CM7/Core/Src/main.c#L167) forever; with nothing to do, [`job_poll`](../firmware/CM7/Core/Src/job_fsm.c#L215) sleeps with [`__WFI`](../firmware/CM7/Core/Src/job_fsm.c#L224)`()` (wait for interrupt).

**Doorbell:** [`HSEM1_IRQHandler`](../firmware/CM7/Core/Src/stm32h7xx_it.c#L204) → `HAL_HSEM_IRQHandler` → [`HAL_HSEM_FreeCallback`](../firmware/CM7/Core/Src/main.c#L236) → [`job_on_hsem`](../firmware/CM7/Core/Src/job_fsm.c#L228): [`job_pending = 1`](../firmware/CM7/Core/Src/job_fsm.c#L232) and re-enable the notification. The interrupt only sets a flag; the work happens in the main loop.

**Work:** [`job_poll`](../firmware/CM7/Core/Src/job_fsm.c#L215) → [`run_job`](../firmware/CM7/Core/Src/job_fsm.c#L173): check `magic` and `slot_valid_mask == 0x3F`, then for each slot i = 0 to 5:
1. [`SCB_InvalidateDCache_by_Addr`](../firmware/CM7/Core/Src/job_fsm.c#L188)`(slot i)`: drop stale cache lines
2. [`detect_slot`](../firmware/CM7/Core/Src/job_fsm.c#L76) (~100 ms):
   - [`memcpy`](../firmware/CM7/Core/Src/job_fsm.c#L80)`(frame ← slot i)`: private copy in AXI SRAM
   - [`vj_equalize`](../firmware/Common/vision/equalize.c#L20) → [`vj_detect`](../firmware/Common/vision/haar_detect.c#L162) (pyramid, [`window_is_face`](../firmware/Common/vision/haar_detect.c#L53) per window, [`group`](../firmware/Common/vision/haar_detect.c#L104)) → largest box → `SHARED_CTRL->box[i]`
3. if a face: [`vj_crop`](../firmware/Common/vision/crop.c#L42) (64×64, equalised) → [`cnn_score`](../firmware/CM7/Core/Src/job_fsm.c#L65): `pixel − 128` → [`ai_face_run`](../firmware/CM7/X-CUBE-AI/App/face.c#L1325) (X-CUBE-AI, ~3 ms) → `score_q[i]`
4. detect / classify cycles from the DWT counter

Then DECIDE: votes (`score ≥ FACE_THRESHOLD_Q`) → `decision`, `status = DONE`, `__DMB()`, ring [`HAL_HSEM_FastTake`](../firmware/CM7/Core/Src/job_fsm.c#L209)`(HSEM_RESULT)` + `HAL_HSEM_Release` → **interrupt on the M4**.

---

## 5. M4: results back to the Mac

[`HSEM2_IRQHandler`](../firmware/CM4/Core/Src/stm32h7xx_it.c#L262) → `HAL_HSEM_IRQHandler` → [`HAL_HSEM_FreeCallback`](../firmware/CM4/Core/Src/main.c#L210) → `evq_push(EV_RESULT)` (only an event again)

→ [`dispatch`](../firmware/CM4/Core/Src/main.c#L83) → [`session_on_event`](../firmware/CM4/Core/Src/session_fsm.c#L286) → [`on_result`](../firmware/CM4/Core/Src/session_fsm.c#L240):
- `status == DONE`: [`serial_send_line`](../firmware/CM4/Core/Src/serial.c#L70) `FACE …` ×6, `TIME …` ×6, `RESULT MATCH 6/6`
- [`enter`](../firmware/CM4/Core/Src/session_fsm.c#L81)`(S_SHOW_RESULT)` → [`show`](../firmware/CM4/Core/Src/session_fsm.c#L65) → [`led_set`](../firmware/CM4/Core/Src/led_fsm.c#L60)`(PAT_MATCH or PAT_NOMATCH)`: blinking green or red until the next press

---

## 6. Other event sources

- **Blue button:** [`EXTI15_10_IRQHandler`](../firmware/CM4/Core/Src/stm32h7xx_it.c#L234) → [`HAL_GPIO_EXTI_Callback`](../firmware/CM4/Core/Src/button_fsm.c#L91) → `EV_BTN_EDGE` → [`button_on_edge`](../firmware/CM4/Core/Src/button_fsm.c#L37); after 20 ms of stable level [`button_tick`](../firmware/CM4/Core/Src/button_fsm.c#L47) pushes `EV_BTN` → [`on_button`](../firmware/CM4/Core/Src/session_fsm.c#L138) → [`arm`](../firmware/CM4/Core/Src/session_fsm.c#L112): `slot_valid_mask = 0`, `job_id++`, `ARMED`, yellow LED.
- **M7 ready at boot:** [`job_announce_ready`](../firmware/CM7/Core/Src/job_fsm.c#L161) rings HSEM 0 → M4 `EV_CM7_READY` → [`cm7_is_ready`](../firmware/CM4/Core/Src/session_fsm.c#L277) → `READY` to the Mac, green LED.
- **Timeouts:** [`session_tick`](../firmware/CM4/Core/Src/session_fsm.c#L301) (60 s armed without data, 5 s M7 result), [`photo_rx_tick`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L519) (10 s gap inside a photo), [`parser_tick`](../firmware/CM4/Core/Src/parser_fsm.c#L155) (100 ms gap inside a frame).

---

## 7. Planned: processing each photo while the next one arrives (not implemented yet)

Only five places change; everything else in sections 3 to 6 stays.

| Where | Today | Pipelined |
|---|---|---|
| [`arm`](../firmware/CM4/Core/Src/session_fsm.c#L112) | mask = 0, `job_id++` | mask = 0 → `__DMB()` → `session_id++` (this order: the M7 never sees the new number with old slots) |
| [`on_photo_ok`](../firmware/CM4/Core/Src/session_fsm.c#L221) | ring HSEM 1 after photo 6 | `__DMB()` → set bit n → `__DMB()` → ring HSEM 1 after **every** photo |
| cancel / timeout / error ([`to_idle`](../firmware/CM4/Core/Src/session_fsm.c#L124), [`to_error`](../firmware/CM4/Core/Src/session_fsm.c#L131)) | back to IDLE / ERROR | also "retire" the session: mask = 0 → `__DMB()` → `session_id++` |
| [`run_job`](../firmware/CM7/Core/Src/job_fsm.c#L173) | all 6 slots once | a **scan loop**: process every slot that is valid and not done for the current session; copy, then re-check the session number and throw the copy away if it changed; stamp each result with the session number; decide when all 6 are done |
| [`on_result`](../firmware/CM4/Core/Src/session_fsm.c#L240) | trust the result | accept it only if its session number is the current one |

```
time ──────────────────────────────────────────────────────────────────────────────►
M4  │ photo 0 …│fin│ photo 1 …│fin│ … │ photo 5 …│fin│wait│send lines, LED│
HSEM│            └─JOB─┐         └─JOB─┐           └─JOB─┐    ▲ RESULT
M7  │  sleep ........ │copy│detect+CNN 0│ sleep │copy│ 1 │ … │copy│ 5 │decide│
```
