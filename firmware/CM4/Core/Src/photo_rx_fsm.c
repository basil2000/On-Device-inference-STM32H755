/**
  ******************************************************************************
  * @file    photo_rx_fsm.c
  * @brief   FSM-3: receive one photo, decode it with the hardware JPEG codec
  *          and shrink it into its 160x120 slot (DESIGN.md 7.3).
  *
  *  States: NO_PHOTO -> WAIT_INFO -> DECODING -> DRAINING -> (FINALIZE) -> NO_PHOTO
  *          any failure -> (FAILED: abort codec, NAK n - reason) -> NO_PHOTO
  *
  *  Input side: each accepted chunk is copied into one of two chunk buffers
  *  and queued for the codec. The codec (interrupt mode) asks for more data
  *  through HAL_JPEG_GetDataCallback; if nothing is queued its input is
  *  paused until the next chunk arrives. "OK n seq" is only sent once a chunk
  *  buffer is free, so the Mac can never overrun us (flow control).
  *
  *  Output side: the codec fills two 12 KB output buffers in turn (SRAM3).
  *  A full buffer is handed to the main loop (EV_JPEG_DATA) for shrinking;
  *  if both are full the codec output is paused until one is returned.
  *
  *  HAL detail: the JPEG HAL feeds the codec 4 bytes at a time and trims any
  *  buffer it is handed (at start or in GetDataCallback) to a multiple of
  *  4 bytes; only a final piece of 1-3 bytes is sent whole. So every piece
  *  given to the codec is a multiple of 4 bytes, except the last 1-3 bytes of
  *  the file, which are queued as their own piece.
  ******************************************************************************
  */
#include "photo_rx_fsm.h"
#include "parser_fsm.h"     /* FT_PHOTO_* */
#include "serial.h"
#include "crc32.h"
#include "diag.h"
#include "shrink.h"
#include "jpeg.h"           /* hjpeg (CubeMX) */
#include "main.h"           /* HAL_GetTick */
#include "../../../Common/Inc/shared.h"
#include <stdio.h>
#include <string.h>

#define MAX_JPEG_BYTES   (4UL * 1024UL * 1024UL)  /* row 1: size <= 4 MB          */
#define GAP_TIMEOUT_MS   10000U                   /* row 10: 10 s without data    */
#define DRAIN_TIMEOUT_MS 3000U                    /* END received, codec stuck    */
#define OUT_BUF_SIZE     12288U   /* multiple of every MCU size: 64, 192, 256, 384 */

typedef enum { PR_NO_PHOTO, PR_WAIT_INFO, PR_DECODING, PR_DRAINING } prstate_t;

/* ---------------- shared with the JPEG interrupt ---------------- */
typedef struct { uint8_t *ptr; uint32_t len; uint8_t buf; uint8_t last_of_buf; } piece_t;

static uint8_t  chunk_buf[2][CHUNK_MAX];                                     /* SRAM2 */
static uint8_t  out_buf[2][OUT_BUF_SIZE] __attribute__((section(".sram3"), aligned(32)));

static volatile uint8_t  chunk_busy[2];   /* buffer holds data the codec has not finished */
static piece_t           pieces[4];       /* input queue; pieces[q_head] = being consumed */
static volatile uint8_t  q_head, q_count;
static volatile uint8_t  codec_running;
static volatile uint8_t  in_paused;
static volatile uint8_t  out_full[2];
static volatile uint8_t  out_paused;
static volatile uint16_t gen;             /* decode generation (tags codec events)        */
static volatile uint32_t info_w, info_h, info_cs, info_ss;

/* ---------------- main loop only ---------------- */
static prstate_t state;
static uint8_t   slot;
static uint32_t  total_size, received, file_crc;
static uint16_t  expected_seq;
static uint32_t  last_ms, start_ms, end_ms;
static uint8_t   end_ok, decode_done;
static uint8_t   ok_pending;              /* an OK is waiting for a free chunk buffer */
static uint16_t  ok_seq;
static uint16_t  img_w, img_h;

/* The JPEG interrupt must not run while the main loop changes the queue or
   the pause flags; masking just this interrupt keeps the rest running. */
static void jpeg_irq_off(void) { HAL_NVIC_DisableIRQ(JPEG_IRQn); __DSB(); __ISB(); }
static void jpeg_irq_on(void)  { HAL_NVIC_EnableIRQ(JPEG_IRQn); }

static void post(ev_type_t type, uint8_t idx, uint16_t len)
{
  event_t ev = {0};
  ev.type = (uint8_t)type;
  ev.slot = idx;
  ev.len  = len;
  ev.seq  = gen;
  (void)evq_push(&ev);
}

static uint32_t rd_u32le(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void send_ok(uint8_t s, uint16_t seq)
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

static int free_chunk_buf(void)
{
  if (!chunk_busy[0]) return 0;
  if (!chunk_busy[1]) return 1;
  return -1;
}

/* Stop the codec (if running) and forget all buffers. Events still in the
   queue from this decode are ignored because the generation changes. */
static void codec_stop(void)
{
  jpeg_irq_off();
  if (codec_running)
  {
    (void)HAL_JPEG_Abort(&hjpeg);
    codec_running = 0;
  }
  chunk_busy[0] = chunk_busy[1] = 0;
  out_full[0] = out_full[1] = 0;
  q_head = q_count = 0;
  in_paused = out_paused = 0;
  gen++;
  jpeg_irq_on();
}

/* FAILED (row 13): abort the codec, send NAK n - reason, emit EV_PHOTO_FAIL. */
static void fail(const char *reason)
{
  codec_stop();
  send_nak(slot, -1, reason);
  g_diag.photos_failed++;
  ok_pending = 0;
  state = PR_NO_PHOTO;
  push_photo_event(EV_PHOTO_FAIL, slot);
}

/* FINALIZE (row 12): slot = sum / count, send ACK n WxH, emit EV_PHOTO_OK. */
static void finalize(void)
{
  shrink_finish(FRAME_STORE->px[slot]);
  SHARED_CTRL->src_w[slot] = img_w;
  SHARED_CTRL->src_h[slot] = img_h;
  uint32_t now = HAL_GetTick();
  g_diag.last_photo_ms = now - start_ms;
  g_diag.last_tail_ms  = now - end_ms;
  g_diag.photos_ok++;
  state = PR_NO_PHOTO;
  send_ack(slot);
  push_photo_event(EV_PHOTO_OK, slot);
}

/* Is the JPEG progressive (SOF2)? The STM32 codec only decodes baseline. */
static int jpeg_is_progressive(const uint8_t *b, uint32_t len)
{
  if (len < 4U || b[0] != 0xFFU || b[1] != 0xD8U) return 0;
  uint32_t i = 2;
  while (i + 4U <= len && b[i] == 0xFFU)
  {
    uint8_t m = b[i + 1];
    if (m >= 0xC0U && m <= 0xCFU && m != 0xC4U && m != 0xC8U && m != 0xCCU)
    {
      return m == 0xC2U;           /* SOF2 = progressive */
    }
    i += 2U + (((uint32_t)b[i + 2] << 8) | b[i + 3]);
  }
  return 0;
}

/* Queue a stored chunk for the codec (main loop). */
static void feed_codec(uint8_t b, uint32_t len, int last_chunk_of_file)
{
  piece_t p[2];
  uint32_t n = 0;
  uint32_t tail = last_chunk_of_file ? (len % 4U) : 0U;

  if (len - tail > 0U) { p[n].ptr = chunk_buf[b]; p[n].len = len - tail; p[n].buf = b; p[n].last_of_buf = (tail == 0U); n++; }
  if (tail > 0U)       { p[n].ptr = chunk_buf[b] + len - tail; p[n].len = tail; p[n].buf = b; p[n].last_of_buf = 1; n++; }

  jpeg_irq_off();
  for (uint32_t i = 0; i < n; i++)
  {
    pieces[(q_head + q_count) % 4U] = p[i];
    q_count++;
  }
  piece_t *head = &pieces[q_head];

  if (!codec_running)
  {
    out_full[0] = out_full[1] = 0;
    if (HAL_JPEG_Decode_IT(&hjpeg, head->ptr, head->len, out_buf[0], OUT_BUF_SIZE) == HAL_OK)
    {
      codec_running = 1;
    }
    jpeg_irq_on();
    if (!codec_running) fail("JPEG");
    return;
  }
  if (in_paused)
  {
    in_paused = 0;
    HAL_JPEG_ConfigInputBuffer(&hjpeg, head->ptr, head->len);
    (void)HAL_JPEG_Resume(&hjpeg, JPEG_PAUSE_RESUME_INPUT);
  }
  jpeg_irq_on();
}

/* ================= JPEG codec callbacks (interrupt context) ================= */

/* "I finished this input piece, give me more" */
void HAL_JPEG_GetDataCallback(JPEG_HandleTypeDef *h, uint32_t nb_used)
{
  piece_t *cur = &pieces[q_head];

  if (q_count == 0U) { (void)HAL_JPEG_Pause(h, JPEG_PAUSE_RESUME_INPUT); in_paused = 1; return; }

  if (nb_used < cur->len)                       /* piece only partly used */
  {
    HAL_JPEG_ConfigInputBuffer(h, cur->ptr + nb_used, cur->len - nb_used);
    return;
  }

  if (cur->last_of_buf)                         /* whole chunk buffer consumed */
  {
    chunk_busy[cur->buf] = 0;
    post(EV_JPEG_NEED_DATA, cur->buf, 0);
  }
  q_head = (uint8_t)((q_head + 1U) % 4U);
  q_count--;

  if (q_count > 0U)
  {
    HAL_JPEG_ConfigInputBuffer(h, pieces[q_head].ptr, pieces[q_head].len);
  }
  else
  {
    (void)HAL_JPEG_Pause(h, JPEG_PAUSE_RESUME_INPUT);   /* wait for the next chunk */
    in_paused = 1;
  }
}

/* "I read the header" */
void HAL_JPEG_InfoReadyCallback(JPEG_HandleTypeDef *h, JPEG_ConfTypeDef *info)
{
  (void)h;
  info_w  = info->ImageWidth;
  info_h  = info->ImageHeight;
  info_cs = info->ColorSpace;
  info_ss = info->ChromaSubsampling;
  post(EV_JPEG_INFO, 0, 0);
}

/* "An output buffer is full of pixel blocks" */
void HAL_JPEG_DataReadyCallback(JPEG_HandleTypeDef *h, uint8_t *data, uint32_t len)
{
  uint8_t idx = (data == out_buf[1]) ? 1U : 0U;
  out_full[idx] = 1;
  post(EV_JPEG_DATA, idx, (uint16_t)len);

  uint8_t other = idx ^ 1U;
  if (!out_full[other])
  {
    HAL_JPEG_ConfigOutputBuffer(h, out_buf[other], OUT_BUF_SIZE);
  }
  else
  {
    (void)HAL_JPEG_Pause(h, JPEG_PAUSE_RESUME_OUTPUT);   /* main loop is behind */
    out_paused = 1;
    g_diag.out_pauses++;
  }
}

void HAL_JPEG_DecodeCpltCallback(JPEG_HandleTypeDef *h)
{
  (void)h;
  post(EV_JPEG_DONE, 0, 0);
}

void HAL_JPEG_ErrorCallback(JPEG_HandleTypeDef *h)
{
  (void)h;
  g_diag.jpeg_errors++;
  post(EV_JPEG_ERR, 0, 0);
}

/* ======================= main loop side ======================= */

void photo_rx_init(void)
{
  state = PR_NO_PHOTO;
}

void photo_rx_reset(void)
{
  codec_stop();
  ok_pending = 0;
  state = PR_NO_PHOTO;
}

static void on_start(const event_t *ev, uint8_t n)
{
  uint32_t size = rd_u32le(ev->data);
  char line[24];

  /* START_OK was lost and the Mac sent START again: just repeat it. */
  if (state != PR_NO_PHOTO && ev->slot == slot && expected_seq == 0U)
  {
    snprintf(line, sizeof(line), "START_OK %u", (unsigned)slot);
    serial_send_line(line);
    return;
  }
  if (ev->slot < n)  { send_ack(ev->slot);            return; }   /* row 2 */
  if (ev->slot > n)  { send_nak(ev->slot, -1, "SEQ"); return; }
  if (size == 0U || size > MAX_JPEG_BYTES) { send_nak(ev->slot, -1, "TOO_LARGE"); return; }

  /* row 1 (also restarts a photo in progress: whole-photo retry) */
  photo_rx_reset();
  state        = PR_WAIT_INFO;
  slot         = ev->slot;
  total_size   = size;
  received     = 0;
  file_crc     = 0;
  expected_seq = 0;
  end_ok       = 0;
  decode_done  = 0;
  img_w = img_h = 0;
  start_ms = last_ms = HAL_GetTick();

  snprintf(line, sizeof(line), "START_OK %u", (unsigned)slot);
  serial_send_line(line);
}

static void on_chunk(const event_t *ev)
{
  int receiving = (state == PR_WAIT_INFO || state == PR_DECODING);

  if (state == PR_NO_PHOTO || ev->slot != slot)
  {
    g_diag.chunks_nak++;
    send_nak(ev->slot, ev->seq, "SEQ");
    return;
  }
  last_ms = HAL_GetTick();

  if (receiving && ev->seq == expected_seq)                        /* row 3 */
  {
    int last_chunk = (received + ev->len == total_size);
    if (received + ev->len > total_size ||                 /* more than announced  */
        (!last_chunk && (ev->len % 4U) != 0U))             /* only the last chunk   */
    {                                                      /* may be odd-sized      */
      g_diag.chunks_nak++;
      send_nak(slot, ev->seq, "SEQ");
      return;
    }
    int b = free_chunk_buf();
    if (b < 0) return;                 /* cannot happen with stop-and-wait; Mac retries */

    if (ev->seq == 0U && jpeg_is_progressive(ev->data, ev->len))
    {
      fail("FORMAT");                  /* row 7: the codec only decodes baseline */
      return;
    }

    memcpy(chunk_buf[b], ev->data, ev->len);
    chunk_busy[b] = 1;
    file_crc = crc32_continue(file_crc, chunk_buf[b], ev->len);
    received += ev->len;
    expected_seq++;
    g_diag.chunks_ok++;

    feed_codec((uint8_t)b, ev->len, last_chunk);
    if (state == PR_NO_PHOTO) return;  /* codec failed to start */

    if (free_chunk_buf() >= 0)
    {
      send_ok(slot, ev->seq);
    }
    else
    {
      ok_pending = 1;                  /* sent when the codec frees a buffer */
      ok_seq = ev->seq;
      g_diag.ok_deferred++;
    }
  }
  else if ((uint16_t)(ev->seq + 1U) == expected_seq)              /* row 4 */
  {
    /* Duplicate: our OK was lost. Repeat it (unless it is still being held
       back for flow control); never feed the data twice. */
    g_diag.chunks_dup++;
    if (!(ok_pending && ok_seq == ev->seq)) send_ok(slot, ev->seq);
  }
  else                                                             /* row 5 */
  {
    g_diag.chunks_nak++;
    send_nak(slot, ev->seq, "SEQ");
  }
}

static void on_end(const event_t *ev, uint8_t n)
{
  if ((state == PR_WAIT_INFO || state == PR_DECODING) && ev->slot == slot)
  {
    if (received == total_size && rd_u32le(ev->data) == file_crc)   /* row 9 */
    {
      end_ok = 1;
      end_ms = HAL_GetTick();
      if (decode_done && state == PR_DECODING) finalize();
      else                                     state = PR_DRAINING;
    }
    else
    {
      fail("FILECRC");                                             /* row 10 */
    }
  }
  else if (state == PR_DRAINING && ev->slot == slot)
  {
    /* END resent while we are still finishing: the ACK will follow. */
  }
  else if (ev->slot < n)
  {
    send_ack(ev->slot);                 /* our ACK was lost and the Mac resent END */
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

void photo_rx_on_codec_event(const event_t *ev)
{
  if (ev->seq != gen || state == PR_NO_PHOTO) return;   /* from an aborted decode */

  switch (ev->type)
  {
    case EV_JPEG_NEED_DATA:
      if (ok_pending && free_chunk_buf() >= 0)
      {
        ok_pending = 0;
        send_ok(slot, ok_seq);
      }
      break;

    case EV_JPEG_INFO:                                             /* rows 6, 7 */
      if (state == PR_WAIT_INFO)
      {
        shrink_status_t st = shrink_begin(info_w, info_h, info_cs, info_ss);
        if (st != SHRINK_OK) { fail(st == SHRINK_FORMAT ? "FORMAT" : "TOO_LARGE"); return; }
        img_w = (uint16_t)info_w;
        img_h = (uint16_t)info_h;
        state = PR_DECODING;
      }
      break;

    case EV_JPEG_DATA:                                             /* row 8 */
      if (state == PR_DECODING || state == PR_DRAINING)
      {
        shrink_feed(out_buf[ev->slot], ev->len);
      }
      jpeg_irq_off();                  /* give the buffer back to the codec */
      out_full[ev->slot] = 0;
      if (out_paused)
      {
        out_paused = 0;
        HAL_JPEG_ConfigOutputBuffer(&hjpeg, out_buf[ev->slot], OUT_BUF_SIZE);
        (void)HAL_JPEG_Resume(&hjpeg, JPEG_PAUSE_RESUME_OUTPUT);
      }
      jpeg_irq_on();
      break;

    case EV_JPEG_DONE:                                             /* row 11 */
      codec_running = 0;
      decode_done = 1;
      if (state == PR_DRAINING) finalize();
      else if (state == PR_WAIT_INFO) fail("JPEG");   /* finished without a header */
      break;

    case EV_JPEG_ERR:                                              /* row 10 */
      fail("JPEG");
      break;

    default:
      break;
  }
}

void photo_rx_tick(uint32_t now_ms)
{
  int32_t gap = (int32_t)(now_ms - last_ms);
  if ((state == PR_WAIT_INFO || state == PR_DECODING) && gap > (int32_t)GAP_TIMEOUT_MS)
  {
    fail("TIMEOUT");                                               /* row 10 */
  }
  else if (state == PR_DRAINING && (int32_t)(now_ms - end_ms) > (int32_t)DRAIN_TIMEOUT_MS)
  {
    fail("JPEG");                       /* all data in, but the codec never finished */
  }
}
