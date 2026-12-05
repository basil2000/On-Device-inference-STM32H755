/**
  ******************************************************************************
  * @file    photo_rx_fsm.c
  * @brief   FSM-3: receive one photo in chunks (DESIGN.md 7.3), without the
  *          JPEG decoder yet. Its WAIT_INFO/DECODING states are one RECEIVING
  *          state here; the bytes are checked and counted, then dropped.
  *
  *  Rows of the DESIGN.md 7.3 table implemented here:
  *    #1  NO_PHOTO  START [slot==n, size ok] -> reset file CRC, expected=0,
  *                                              send START_OK n
  *    #2  NO_PHOTO  START [slot<n]           -> send ACK slot again
  *        NO_PHOTO  START [slot>n]           -> NAK slot - SEQ
  *    #3  RECEIVING CHUNK [seq==expected]    -> update file CRC, expected++, OK
  *    #4  RECEIVING CHUNK [seq==expected-1]  -> OK only (duplicate)
  *    #5  RECEIVING CHUNK [other seq]        -> NAK n seq SEQ
  *    #9  RECEIVING END   [file CRC ok]      -> ACK n WxH, EV_PHOTO_OK
  *    #10 RECEIVING END   [CRC bad] / 10 s gap -> NAK n - FILECRC/TIMEOUT
  ******************************************************************************
  */
#include "photo_rx_fsm.h"
#include "parser_fsm.h"     /* FT_PHOTO_* */
#include "serial.h"
#include "crc32.h"
#include "diag.h"
#include "main.h"           /* HAL_GetTick */
#include "../../../Common/Inc/shared.h"
#include <stdio.h>

#define MAX_JPEG_BYTES (4UL * 1024UL * 1024UL)   /* DESIGN.md 7.3 row 1: size <= 4 MB */
#define GAP_TIMEOUT_MS 10000U                    /* DESIGN.md 7.3 row 10: 10 s gap   */

typedef enum { PR_NO_PHOTO, PR_RECEIVING } prstate_t;

static prstate_t state;
static uint8_t   slot;          /* slot being received                       */
static uint32_t  total_size;    /* from PHOTO_START                          */
static uint32_t  received;      /* bytes accepted so far                     */
static uint32_t  file_crc;      /* running zlib-style CRC of the whole file  */
static uint16_t  expected_seq;  /* next chunk number we accept               */
static uint32_t  last_ms;       /* time of the last frame for this photo     */
static uint16_t  jpeg_w, jpeg_h;

static uint32_t rd_u32le(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void send_fmt_ok(uint8_t s, uint16_t seq)
{
  char line[32];
  snprintf(line, sizeof(line), "OK %u %u", (unsigned)s, (unsigned)seq);
  serial_send_line(line);
}

static void send_nak(uint8_t s, int seq, const char *reason)
{
  char line[40];
  if (seq < 0) snprintf(line, sizeof(line), "NAK %u - %s", (unsigned)s, reason);
  else         snprintf(line, sizeof(line), "NAK %u %d %s", (unsigned)s, seq, reason);
  serial_send_line(line);
}

static void send_ack(uint8_t s)
{
  char line[40];
  snprintf(line, sizeof(line), "ACK %u %ux%u", (unsigned)s,
           (unsigned)SHARED_CTRL->src_w[s], (unsigned)SHARED_CTRL->src_h[s]);
  serial_send_line(line);
}

static void push_photo_event(ev_type_t type, uint8_t s)
{
  event_t ev = {0};
  ev.type = (uint8_t)type;
  ev.slot = s;
  (void)evq_push(&ev);
}

/* FAILED (DESIGN.md 7.3 row 13): send NAK n - reason, emit EV_PHOTO_FAIL. */
static void fail(const char *reason)
{
  send_nak(slot, -1, reason);
  g_diag.photos_failed++;
  state = PR_NO_PHOTO;
  push_photo_event(EV_PHOTO_FAIL, slot);
}

/* Read width x height from the JPEG's SOF (start of frame) header, if it is
   inside the first chunk. A JPEG is a list of segments: FF <marker> <len16>. */
static void scan_jpeg_size(const uint8_t *b, uint32_t len)
{
  if (len < 4U || b[0] != 0xFFU || b[1] != 0xD8U) return;   /* not a JPEG (no SOI) */
  uint32_t i = 2;
  while (i + 9U <= len)
  {
    if (b[i] != 0xFFU) return;
    uint8_t  m   = b[i + 1];
    uint32_t seg = ((uint32_t)b[i + 2] << 8) | b[i + 3];
    /* SOF0..SOF15, except DHT (C4), JPG (C8) and DAC (CC) */
    if (m >= 0xC0U && m <= 0xCFU && m != 0xC4U && m != 0xC8U && m != 0xCCU)
    {
      jpeg_h = (uint16_t)((b[i + 5] << 8) | b[i + 6]);
      jpeg_w = (uint16_t)((b[i + 7] << 8) | b[i + 8]);
      return;
    }
    i += 2U + seg;
  }
}

void photo_rx_init(void)
{
  state = PR_NO_PHOTO;
}

void photo_rx_reset(void)
{
  state = PR_NO_PHOTO;
}

static void on_start(const event_t *ev, uint8_t n)
{
  uint32_t size = rd_u32le(ev->data);

  /* START_OK was lost and the Mac sent START again: just repeat it. */
  if (state == PR_RECEIVING && ev->slot == slot && expected_seq == 0U)
  {
    char line[24];
    snprintf(line, sizeof(line), "START_OK %u", (unsigned)slot);
    serial_send_line(line);
    return;
  }

  if (ev->slot < n)  { send_ack(ev->slot);                return; }  /* row 2 */
  if (ev->slot > n)  { send_nak(ev->slot, -1, "SEQ");     return; }
  if (size == 0U || size > MAX_JPEG_BYTES)
  {
    send_nak(ev->slot, -1, "TOO_LARGE");
    return;
  }

  /* row 1 (also restarts a photo that was in progress: whole-photo retry) */
  state        = PR_RECEIVING;
  slot         = ev->slot;
  total_size   = size;
  received     = 0;
  file_crc     = 0;
  expected_seq = 0;
  jpeg_w = jpeg_h = 0;
  last_ms      = HAL_GetTick();

  char line[24];
  snprintf(line, sizeof(line), "START_OK %u", (unsigned)slot);
  serial_send_line(line);
}

static void on_chunk(const event_t *ev)
{
  if (state != PR_RECEIVING || ev->slot != slot)
  {
    send_nak(ev->slot, ev->seq, "SEQ");
    g_diag.chunks_nak++;
    return;
  }
  last_ms = HAL_GetTick();

  if (ev->seq == expected_seq)                                     /* row 3 */
  {
    if (received + ev->len > total_size)        /* more data than announced */
    {
      send_nak(slot, ev->seq, "SEQ");
      g_diag.chunks_nak++;
      return;
    }
    if (ev->seq == 0U)
    {
      scan_jpeg_size(ev->data, ev->len);
    }
    file_crc = crc32_continue(file_crc, ev->data, ev->len);
    received += ev->len;
    expected_seq++;
    g_diag.chunks_ok++;
    send_fmt_ok(slot, ev->seq);
  }
  else if ((uint16_t)(ev->seq + 1U) == expected_seq)              /* row 4 */
  {
    /* Our OK was lost and the Mac resent the chunk. Reply OK again but do
       NOT add the data a second time (later: the decoder cannot undo data). */
    g_diag.chunks_dup++;
    send_fmt_ok(slot, ev->seq);
  }
  else                                                             /* row 5 */
  {
    g_diag.chunks_nak++;
    send_nak(slot, ev->seq, "SEQ");
  }
}

static void on_end(const event_t *ev, uint8_t n)
{
  if (state == PR_RECEIVING && ev->slot == slot)
  {
    uint32_t mac_crc = rd_u32le(ev->data);
    if (received == total_size && mac_crc == file_crc)             /* row 9 */
    {
      SHARED_CTRL->src_w[slot] = jpeg_w;
      SHARED_CTRL->src_h[slot] = jpeg_h;
      state = PR_NO_PHOTO;
      g_diag.photos_ok++;
      send_ack(slot);
      push_photo_event(EV_PHOTO_OK, slot);
    }
    else                                                           /* row 10 */
    {
      fail("FILECRC");
    }
  }
  else if (ev->slot < n)
  {
    send_ack(ev->slot);     /* our ACK was lost and the Mac resent END */
  }
  else
  {
    send_nak(ev->slot, -1, "SEQ");
  }
}

void photo_rx_on_frame(const event_t *ev, uint8_t n)
{
  switch (ev->frame_type)
  {
    case FT_PHOTO_START: on_start(ev, n); break;
    case FT_PHOTO_CHUNK: on_chunk(ev);    break;
    case FT_PHOTO_END:   on_end(ev, n);   break;
    default:                              break;
  }
}

void photo_rx_tick(uint32_t now_ms)
{
  if (state == PR_RECEIVING && (int32_t)(now_ms - last_ms) > (int32_t)GAP_TIMEOUT_MS)
  {
    fail("TIMEOUT");                                               /* row 10 */
  }
}
