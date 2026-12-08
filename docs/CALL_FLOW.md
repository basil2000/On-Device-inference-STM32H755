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
| **M7 cache** | The M7 may hold an old copy of memory the M4 changed | The M7 **invalidates** a slot's cache lines before reading it; the mailbox in SRAM4 is never cached (MPU, [`job_mpu_and_caches`](../firmware/CM7/Core/Src/job_fsm.c#L97)). |

Shared memory ([shared.h](../firmware/Common/Inc/shared.h)): the 6 photo slots `FRAME_STORE`
in SRAM1 (written by the M4, read by the M7) and the mailbox `SHARED_CTRL` in SRAM4 (session
state from the M4, results from the M7).

---

## 2. Overview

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
   - **EV_FRAME** → [`session_on_event`](../firmware/CM4/Core/Src/session_fsm.c#L311) → [`on_frame`](../firmware/CM4/Core/Src/session_fsm.c#L171) → (only when ARMED) [`photo_rx_on_frame`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L451) (FSM-3):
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

**EV_PHOTO_OK** → [`on_photo_ok`](../firmware/CM4/Core/Src/session_fsm.c#L242) (FSM-1), after **every** photo:
- `__DMB()` (the slot pixels are written), set bit *n* in `slot_valid_mask`, `__DMB()`
- ring the doorbell [`HAL_HSEM_FastTake`](../firmware/CM4/Core/Src/session_fsm.c#L251)`(HSEM_JOB)` + `HAL_HSEM_Release` → **interrupt on the M7**, which starts on this photo while the Mac sends the next one
- `n++`; after photo 6 the session enters PROC_WAIT (LED yellow blinking, ~0.15 s)

---

## 4. M7: processing each photo as it arrives

**Waiting:** the M7 main loop ([`main`](../firmware/CM7/Core/Src/main.c#L78)) calls [`job_poll`](../firmware/CM7/Core/Src/main.c#L167) forever; with nothing to do, [`job_poll`](../firmware/CM7/Core/Src/job_fsm.c#L276) sleeps with [`__WFI`](../firmware/CM7/Core/Src/job_fsm.c#L285)`()` (wait for interrupt).

**Doorbell:** [`HSEM1_IRQHandler`](../firmware/CM7/Core/Src/stm32h7xx_it.c#L204) → `HAL_HSEM_IRQHandler` → [`HAL_HSEM_FreeCallback`](../firmware/CM7/Core/Src/main.c#L236) → [`job_on_hsem`](../firmware/CM7/Core/Src/job_fsm.c#L289): [`job_pending = 1`](../firmware/CM7/Core/Src/job_fsm.c#L293) and re-enable the notification. The interrupt only sets a flag; the work happens in the main loop.

**SCAN:** [`job_poll`](../firmware/CM7/Core/Src/job_fsm.c#L276) → [`run_jobs`](../firmware/CM7/Core/Src/job_fsm.c#L245). Doorbells are not counted (two while busy look like one); instead, on every wake-up:
- read `session_id` (= *s*) and `slot_valid_mask`
- a slot *i* that is stored and not yet done for *s* (`res_sid[i] != s`)? → [`process_slot`](../firmware/CM7/Core/Src/job_fsm.c#L165)`(i, s)`, then scan again
- none left: if all six are done for *s* and not yet published → [`publish`](../firmware/CM7/Core/Src/job_fsm.c#L222)`(s, JOB_DONE)`; then back to sleep

**PROCESS** [`process_slot`](../firmware/CM7/Core/Src/job_fsm.c#L165)`(i, s)`:
1. [`SCB_InvalidateDCache_by_Addr`](../firmware/CM7/Core/Src/job_fsm.c#L173)`(slot i)`: drop stale cache lines
2. [`memcpy`](../firmware/CM7/Core/Src/job_fsm.c#L174)`(frame ← slot i)`: private copy in AXI SRAM (~20 µs)
3. `__DMB()`, then: still session *s* and bit *i* still set? If not, a new session may be writing the slot: [`m7_discards++`](../firmware/CM7/Core/Src/job_fsm.c#L178), return
4. [`detect_face`](../firmware/CM7/Core/Src/job_fsm.c#L82): [`vj_equalize`](../firmware/Common/vision/equalize.c#L20) → [`vj_detect`](../firmware/Common/vision/haar_detect.c#L162) (pyramid, [`window_is_face`](../firmware/Common/vision/haar_detect.c#L53) per window, [`group`](../firmware/Common/vision/haar_detect.c#L104)) → largest box (~100 ms); if a face: [`vj_crop`](../firmware/Common/vision/crop.c#L42) (64×64, equalised) → [`cnn_score`](../firmware/CM7/Core/Src/job_fsm.c#L71): `pixel − 128` → [`ai_face_run`](../firmware/CM7/X-CUBE-AI/App/face.c#L1325) (~3 ms)
5. still session *s*? If not (cancelled meanwhile): [`m7_discards++`](../firmware/CM7/Core/Src/job_fsm.c#L197), return. Else box, score, cycles → `__DMB()` → [`res_sid[i] = s`](../firmware/CM7/Core/Src/job_fsm.c#L210) (the stamp comes last)

**DECIDE + PUBLISH** [`publish`](../firmware/CM7/Core/Src/job_fsm.c#L222): votes (`score ≥ FACE_THRESHOLD_Q`) → `yes_votes`, `decision`, `status = DONE` → `__DMB()` → [`result_sid = s`](../firmware/CM7/Core/Src/job_fsm.c#L235) → [`HAL_HSEM_FastTake`](../firmware/CM7/Core/Src/job_fsm.c#L237)`(HSEM_RESULT)` + `HAL_HSEM_Release` → **interrupt on the M4**.

---

## 5. M4: results back to the Mac

[`HSEM2_IRQHandler`](../firmware/CM4/Core/Src/stm32h7xx_it.c#L262) → `HAL_HSEM_IRQHandler` → [`HAL_HSEM_FreeCallback`](../firmware/CM4/Core/Src/main.c#L210) → `evq_push(EV_RESULT)` (only an event again)

→ [`dispatch`](../firmware/CM4/Core/Src/main.c#L83) → [`session_on_event`](../firmware/CM4/Core/Src/session_fsm.c#L311) → [`on_result`](../firmware/CM4/Core/Src/session_fsm.c#L263):
- `result_sid != session_id`: a result of an older session, ignored
- `status == DONE`: [`serial_send_line`](../firmware/CM4/Core/Src/serial.c#L70) `FACE …` ×6, `TIME …` ×6, `RESULT MATCH 6/6`
- [`enter`](../firmware/CM4/Core/Src/session_fsm.c#L85)`(S_SHOW_RESULT)` → [`show`](../firmware/CM4/Core/Src/session_fsm.c#L69) → [`led_set`](../firmware/CM4/Core/Src/led_fsm.c#L60)`(PAT_MATCH or PAT_NOMATCH)`: blinking green or red until the next press

---

## 6. Other event sources

- **Blue button:** [`EXTI15_10_IRQHandler`](../firmware/CM4/Core/Src/stm32h7xx_it.c#L234) → [`HAL_GPIO_EXTI_Callback`](../firmware/CM4/Core/Src/button_fsm.c#L91) → `EV_BTN_EDGE` → [`button_on_edge`](../firmware/CM4/Core/Src/button_fsm.c#L37); after 20 ms of stable level [`button_tick`](../firmware/CM4/Core/Src/button_fsm.c#L47) pushes `EV_BTN` → [`on_button`](../firmware/CM4/Core/Src/session_fsm.c#L159) → [`arm`](../firmware/CM4/Core/Src/session_fsm.c#L132) → [`new_session`](../firmware/CM4/Core/Src/session_fsm.c#L124): `slot_valid_mask = 0` → `__DMB()` → `session_id++` (this order: the M7 never sees the new number with old slots), `ARMED`, yellow LED. Cancel, timeout and errors call [`new_session`](../firmware/CM4/Core/Src/session_fsm.c#L124) too ([`to_idle`](../firmware/CM4/Core/Src/session_fsm.c#L143), [`to_error`](../firmware/CM4/Core/Src/session_fsm.c#L151)), so results the M7 is still producing for the old session are dropped. At boot [`session_init`](../firmware/CM4/Core/Src/session_fsm.c#L112) starts session 1, so 0 always means "no session".
- **M7 ready at boot:** [`job_announce_ready`](../firmware/CM7/Core/Src/job_fsm.c#L150) rings HSEM 0 → M4 `EV_CM7_READY` → [`cm7_is_ready`](../firmware/CM4/Core/Src/session_fsm.c#L302) → `READY` to the Mac, green LED.
- **Timeouts:** [`session_tick`](../firmware/CM4/Core/Src/session_fsm.c#L326) (60 s armed without data, 5 s M7 result), [`photo_rx_tick`](../firmware/CM4/Core/Src/photo_rx_fsm.c#L519) (10 s gap inside a photo), [`parser_tick`](../firmware/CM4/Core/Src/parser_fsm.c#L155) (100 ms gap inside a frame).

---

## 7. What the pipeline changed (tag `v2-pipeline`)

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
