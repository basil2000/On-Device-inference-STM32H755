/**
  ******************************************************************************
  * @file    shrink.c
  * @brief   Y-block walk + area averaging (DESIGN.md 7.3, "The shrink math").
  *
  *  4:3 centre crop: if W*3 >= H*4: ch = H, cw = H*4/3, x0 = (W-cw)/2, y0 = 0
  *                   else:          cw = W, ch = W*3/4, y0 = (H-ch)/2, x0 = 0
  *  xmap[x] = (x - x0) * 160 / cw  (or SKIP outside the crop), ymap likewise.
  *  Every decoded Y pixel p at (x, y): sum[ymap[y]][xmap[x]] += p; count++.
  *  Finally out = (sum + count/2) / count.
  *
  *  Codec output comes in MCUs (minimum coded units), left to right, top to
  *  bottom. A 4:2:0 MCU is 16x16 pixels = Y00 Y01 Y10 Y11 (8x8 each:
  *  top-left, top-right, bottom-left, bottom-right) + Cb + Cr = 384 bytes.
  *  Only the Y blocks are read. MCUs on the right / bottom edge are padded
  *  beyond the image size; those pixels are skipped.
  ******************************************************************************
  */
#include "shrink.h"
#include "stm32h7xx_hal.h"                 /* JPEG_*_COLORSPACE / _SUBSAMPLING */
#include "../../../Common/Inc/shared.h"    /* FRAME_W, FRAME_H, FRAME_BYTES    */

#define MAX_DIM   4096U      /* largest width / height accepted */
#define MIN_CROP_H 120U      /* DESIGN.md 7.3 row 6: 4:3 crop height 120..1800 */
#define MAX_CROP_H 1800U     /* keeps count <= 15x15 = 225 (u8), sum <= 57375 (u16) */
#define SKIP      0xFFU

static uint8_t  xmap[MAX_DIM];
static uint8_t  ymap[MAX_DIM];
static uint16_t sum[FRAME_BYTES];   /* DESIGN.md 5.2: accumulators, 57.6 KB in SRAM2 */
static uint8_t  cnt[FRAME_BYTES];

static uint32_t img_w, img_h;
static uint32_t mcu_w, mcu_h;       /* MCU size in pixels             */
static uint32_t y_blocks_x;         /* Y blocks per MCU, horizontally */
static uint32_t y_blocks;           /* Y blocks per MCU               */
static uint32_t mcu_bytes;          /* bytes per MCU in codec output  */
static uint32_t mcus_per_row;
static uint32_t mcu_index;          /* MCUs processed so far          */

shrink_status_t shrink_begin(uint32_t w, uint32_t h, uint32_t colorspace, uint32_t subsampling)
{
  if (colorspace == JPEG_GRAYSCALE_COLORSPACE)
  {
    mcu_w = 8; mcu_h = 8; y_blocks_x = 1; y_blocks = 1; mcu_bytes = 64;
  }
  else if (colorspace == JPEG_YCBCR_COLORSPACE)
  {
    switch (subsampling)
    {
      case JPEG_420_SUBSAMPLING: mcu_w = 16; mcu_h = 16; y_blocks_x = 2; y_blocks = 4; mcu_bytes = 384; break;
      case JPEG_422_SUBSAMPLING: mcu_w = 16; mcu_h = 8;  y_blocks_x = 2; y_blocks = 2; mcu_bytes = 256; break;
      case JPEG_444_SUBSAMPLING: mcu_w = 8;  mcu_h = 8;  y_blocks_x = 1; y_blocks = 1; mcu_bytes = 192; break;
      default: return SHRINK_FORMAT;
    }
  }
  else
  {
    return SHRINK_FORMAT;                       /* CMYK etc. */
  }
  if (w == 0U || h == 0U || w > MAX_DIM || h > MAX_DIM) return SHRINK_TOO_LARGE;

  /* 4:3 centre crop */
  uint32_t x0, y0, cw, ch;
  if (w * 3U >= h * 4U) { ch = h; cw = h * 4U / 3U; x0 = (w - cw) / 2U; y0 = 0; }
  else                  { cw = w; ch = w * 3U / 4U; y0 = (h - ch) / 2U; x0 = 0; }

  if (ch < MIN_CROP_H) return SHRINK_FORMAT;
  if (ch > MAX_CROP_H) return SHRINK_TOO_LARGE;

  for (uint32_t x = 0; x < w; x++)
    xmap[x] = (x >= x0 && x < x0 + cw) ? (uint8_t)((x - x0) * FRAME_W / cw) : SKIP;
  for (uint32_t y = 0; y < h; y++)
    ymap[y] = (y >= y0 && y < y0 + ch) ? (uint8_t)((y - y0) * FRAME_H / ch) : SKIP;

  for (uint32_t i = 0; i < FRAME_BYTES; i++) { sum[i] = 0; cnt[i] = 0; }

  img_w = w;
  img_h = h;
  mcus_per_row = (w + mcu_w - 1U) / mcu_w;
  mcu_index = 0;
  return SHRINK_OK;
}

void shrink_feed(const uint8_t *buf, uint32_t len)
{
  uint32_t n_mcus = len / mcu_bytes;   /* buffers always hold whole MCUs */

  for (uint32_t m = 0; m < n_mcus; m++, mcu_index++)
  {
    const uint8_t *mcu = buf + m * mcu_bytes;
    uint32_t px0 = (mcu_index % mcus_per_row) * mcu_w;   /* MCU's top-left pixel */
    uint32_t py0 = (mcu_index / mcus_per_row) * mcu_h;
    if (py0 >= img_h) continue;                          /* padding MCU row */

    for (uint32_t b = 0; b < y_blocks; b++)              /* Y blocks come first */
    {
      const uint8_t *blk = mcu + b * 64U;
      uint32_t bx = px0 + (b % y_blocks_x) * 8U;
      uint32_t by = py0 + (b / y_blocks_x) * 8U;

      for (uint32_t r = 0; r < 8U; r++)
      {
        uint32_t y = by + r;
        if (y >= img_h) break;                           /* below the image */
        uint8_t oy = ymap[y];
        if (oy == SKIP) continue;                        /* outside the crop */
        uint32_t row = (uint32_t)oy * FRAME_W;
        const uint8_t *p = blk + r * 8U;

        for (uint32_t c = 0; c < 8U; c++)
        {
          uint32_t x = bx + c;
          if (x >= img_w) break;                         /* right of the image */
          uint8_t ox = xmap[x];
          if (ox == SKIP) continue;
          sum[row + ox] = (uint16_t)(sum[row + ox] + p[c]);
          cnt[row + ox]++;
        }
      }
    }
  }
}

void shrink_finish(uint8_t *dst)
{
  for (uint32_t i = 0; i < FRAME_BYTES; i++)
  {
    uint32_t c = cnt[i];
    dst[i] = (c != 0U) ? (uint8_t)((sum[i] + c / 2U) / c) : 0U;
  }
}
