/**
 * resize.c - bilinear resize with OpenCV's INTER_LINEAR pixel mapping:
 *   source x of destination pixel dx = (dx + 0.5) * (sw / dw) - 0.5,
 *   clamped at the borders, weights in 11-bit fixed point.
 * Used to build the image pyramid of the detector (and later the 64x64 crop).
 */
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

  for (int y = 0; y < dh; y++)
  {
    int y0, wy;
    map_axis(y, sh, sy, &y0, &wy);
    int y1 = (y0 + 1 < sh) ? y0 + 1 : y0;
    const uint8_t *r0 = src + y0 * sw;
    const uint8_t *r1 = src + y1 * sw;

    for (int x = 0; x < dw; x++)
    {
      int x0, wx;
      map_axis(x, sw, sx, &x0, &wx);
      int x1 = (x0 + 1 < sw) ? x0 + 1 : x0;

      int top = r0[x0] * (COEF_ONE - wx) + r0[x1] * wx;   /* 11-bit scaled */
      int bot = r1[x0] * (COEF_ONE - wx) + r1[x1] * wx;
      int v   = top * (COEF_ONE - wy) + bot * wy;         /* 22-bit scaled */
      dst[y * dw + x] = (uint8_t)((v + (1 << (2 * COEF_BITS - 1))) >> (2 * COEF_BITS));
    }
  }
}
