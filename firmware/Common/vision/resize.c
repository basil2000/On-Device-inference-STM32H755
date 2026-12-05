/**
 * resize.c - bilinear resize with OpenCV's INTER_LINEAR pixel mapping:
 *   source x of destination pixel dx = (dx + 0.5) * (sw / dw) - 0.5,
 *   clamped at the borders, weights in 11-bit fixed point.
 * Used to build the image pyramid of the detector (and later the 64x64 crop).
 */
/* The face detector runs on the Cortex-M7 (and on the Mac for tests). Both CubeIDE
   projects compile everything under Common/, so skip this file on the Cortex-M4. */
#if !defined(CORE_CM4)

/* CubeIDE's Debug build compiles everything at -O0, which made the detector ~4x
   too slow (DESIGN.md 7.7). Optimise just the vision code; fp-contract=off keeps
   a*b+c as two rounded steps, the same as the Mac build (tools/vision_cli). */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2", "fp-contract=off")
#endif

#include "vision.h"

#define COEF_BITS  11
#define COEF_ONE   (1 << COEF_BITS)

static void map_axis(int d, int sn, float scale, int *i0, int *w1)
{
  float s = ((float)d + 0.5f) * scale - 0.5f;
  int   i = (int)s;
  if (s < (float)i) i--;                 /* floor for negative values */
  float f = s - (float)i;
  if (i < 0)        { i = 0;      f = 0.0f; }
  if (i >= sn - 1)  { i = sn - 1; f = 0.0f; }
  *i0 = i;
  *w1 = (int)(f * COEF_ONE + 0.5f);      /* weight of the next pixel */
}

void vj_resize(const uint8_t *src, int sw, int sh, uint8_t *dst, int dw, int dh)
{
  if (sw == dw && sh == dh)
  {
    for (int i = 0; i < sw * sh; i++) dst[i] = src[i];
    return;
  }
  const float sx = (float)sw / (float)dw;
  const float sy = (float)sh / (float)dh;

  /* The column mapping is the same for every row: work it out once. */
  static int xs0[VJ_MAX_W], xs1[VJ_MAX_W], xw[VJ_MAX_W];
  if (dw > VJ_MAX_W) return;
  for (int x = 0; x < dw; x++)
  {
    map_axis(x, sw, sx, &xs0[x], &xw[x]);
    xs1[x] = (xs0[x] + 1 < sw) ? xs0[x] + 1 : xs0[x];
  }

  for (int y = 0; y < dh; y++)
  {
    int y0, wy;
    map_axis(y, sh, sy, &y0, &wy);
    int y1 = (y0 + 1 < sh) ? y0 + 1 : y0;
    const uint8_t *r0 = src + y0 * sw;
    const uint8_t *r1 = src + y1 * sw;

    for (int x = 0; x < dw; x++)
    {
      const int x0 = xs0[x], x1 = xs1[x], wx = xw[x];
      int top = r0[x0] * (COEF_ONE - wx) + r0[x1] * wx;   /* 11-bit scaled */
      int bot = r1[x0] * (COEF_ONE - wx) + r1[x1] * wx;
      int v   = top * (COEF_ONE - wy) + bot * wy;         /* 22-bit scaled */
      dst[y * dw + x] = (uint8_t)((v + (1 << (2 * COEF_BITS - 1))) >> (2 * COEF_BITS));
    }
  }
}

#endif /* !CORE_CM4 */
