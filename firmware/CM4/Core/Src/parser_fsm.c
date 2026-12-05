/**
  ******************************************************************************
  * @file    parser_fsm.c
  * @brief   FSM-2: frame parser (DESIGN.md 7.2).
  *
  *  Frame layout (DESIGN.md 6.1, all multi-byte fields little-endian):
  *    0 SOF1 0xA5 | 1 SOF2 0x5A | 2 TYPE | 3 SLOT | 4-5 SEQ | 6-7 LEN |
  *    8.. PAYLOAD (LEN bytes) | CRC32 over bytes 2 .. 7+LEN (4 bytes)
  *
  *  States: HUNT_SOF1 -> HUNT_SOF2 -> HEADER -> [PAYLOAD] -> CRC -> HUNT_SOF1
  *  Any problem sends the parser back to HUNT_SOF1, so it resyncs on the next
  *  A5 5A.
  ******************************************************************************
  */
#include "parser_fsm.h"
#include "evq.h"
#include "crc32.h"
#include "diag.h"
#include "main.h"                          /* HAL_GetTick */
#include "../../../Common/Inc/shared.h"    /* NUM_SLOTS, CHUNK_MAX */

#define SOF1            0xA5U
#define SOF2            0x5AU
#define HDR_LEN         6U      /* TYPE, SLOT, SEQ(2), LEN(2) */
#define GAP_TIMEOUT_MS  100U

typedef enum { P_HUNT_SOF1, P_HUNT_SOF2, P_HEADER, P_PAYLOAD, P_CRC } pstate_t;

static pstate_t state;
static uint8_t  hdr[HDR_LEN];
static uint8_t  crc_bytes[4];
static uint32_t count;          /* bytes collected in the current state */
static uint32_t last_byte_ms;

static uint8_t  f_type, f_slot;
static uint16_t f_seq, f_len;

/* Payload destination. One buffer is enough while the Mac waits for each
   reply (stop-and-wait); the photo step adds the second chunk buffer. */
static uint8_t  payload[CHUNK_MAX];

static void emit_bad(bad_reason_t reason, uint8_t has_hdr)
{
  event_t ev = {0};
  ev.type       = EV_FRAME_BAD;
  ev.reason     = (uint8_t)reason;
  ev.has_hdr    = has_hdr;
  ev.frame_type = f_type;
  ev.slot       = f_slot;
  ev.seq        = f_seq;
  (void)evq_push(&ev);
}

static void emit_frame(void)
{
  event_t ev = {0};
  ev.type       = EV_FRAME;
  ev.frame_type = f_type;
  ev.slot       = f_slot;
  ev.seq        = f_seq;
  ev.len        = f_len;
  ev.data       = payload;
  (void)evq_push(&ev);
}

/* Header check (DESIGN.md 7.2): TYPE in 1..6, SLOT < 6, LEN <= 4096,
   LEN == 4 for PHOTO_START and PHOTO_END. */
static int header_valid(void)
{
  if (f_type < FT_PHOTO_START || f_type > FT_DUMP) return 0;
  if (f_slot >= NUM_SLOTS)                         return 0;
  if (f_len > CHUNK_MAX)                           return 0;
  if ((f_type == FT_PHOTO_START || f_type == FT_PHOTO_END) && f_len != 4U) return 0;
  return 1;
}

void parser_init(void)
{
  state = P_HUNT_SOF1;
  count = 0;
}

void parser_feed(uint8_t b)
{
  last_byte_ms = HAL_GetTick();

  switch (state)
  {
    case P_HUNT_SOF1:
      if (b == SOF1) state = P_HUNT_SOF2;
      break;

    case P_HUNT_SOF2:
      if (b == SOF2)      { state = P_HEADER; count = 0; }
      else if (b == SOF1) { /* "A5 A5 5A": stay, this A5 may be the real start */ }
      else                { state = P_HUNT_SOF1; }
      break;

    case P_HEADER:
      hdr[count++] = b;
      if (count == HDR_LEN)
      {
        f_type = hdr[0];
        f_slot = hdr[1];
        f_seq  = (uint16_t)(hdr[2] | (hdr[3] << 8));
        f_len  = (uint16_t)(hdr[4] | (hdr[5] << 8));

        if (!header_valid())
        {
          g_diag.frames_bad_hdr++;
          emit_bad(BAD_HDR, 0);
          state = P_HUNT_SOF1;
        }
        else
        {
          count = 0;
          state = (f_len > 0U) ? P_PAYLOAD : P_CRC;
        }
      }
      break;

    case P_PAYLOAD:
      payload[count++] = b;
      if (count == f_len)
      {
        count = 0;
        state = P_CRC;
      }
      break;

    case P_CRC:
      crc_bytes[count++] = b;
      if (count == 4U)
      {
        uint32_t rx_crc = (uint32_t)crc_bytes[0]         | ((uint32_t)crc_bytes[1] << 8) |
                          ((uint32_t)crc_bytes[2] << 16) | ((uint32_t)crc_bytes[3] << 24);
        uint32_t calc   = crc32_two(hdr, HDR_LEN, payload, f_len);

        if (calc == rx_crc)
        {
          g_diag.frames_ok++;
          emit_frame();
        }
        else
        {
          g_diag.frames_bad_crc++;
          emit_bad(BAD_CRC, 1);
        }
        state = P_HUNT_SOF1;
      }
      break;
  }
}

void parser_tick(uint32_t now_ms)
{
  /* A frame that stops arriving half-way is dropped after 100 ms, so the
     parser cannot stay stuck waiting for bytes that will never come.
     The difference is compared as SIGNED: parser_feed() may have stored a
     time 1 ms newer than now_ms (the tick advanced in between), and as an
     unsigned number "-1 ms" would look like a 49-day gap. */
  int32_t gap_ms = (int32_t)(now_ms - last_byte_ms);
  if (state != P_HUNT_SOF1 && state != P_HUNT_SOF2 &&
      gap_ms > (int32_t)GAP_TIMEOUT_MS)
  {
    g_diag.frames_timeout++;
    emit_bad(BAD_TIMEOUT, (state == P_PAYLOAD || state == P_CRC) ? 1U : 0U);
    state = P_HUNT_SOF1;
  }
}
