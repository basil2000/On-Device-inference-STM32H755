/**
 * equalize.c - histogram equalisation, the same algorithm as cv::equalizeHist,
 * so the detector sees the same image as the OpenCV reference.
 * Evens out lighting: the darkest used grey level becomes 0, the rest are
 * spread over 0..255 by their cumulative count.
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

void vj_equalize(const uint8_t *src, uint8_t *dst, int n)
{
  uint32_t hist[256] = {0};
  uint8_t  lut[256];

  for (int i = 0; i < n; i++) hist[src[i]]++;

  int i = 0;
  while (hist[i] == 0) i++;                 /* first grey level that occurs */

  if ((int)hist[i] == n)                    /* flat image: one grey level only */
  {
    for (int k = 0; k < n; k++) dst[k] = (uint8_t)i;
    return;
  }

  float scale = 255.0f / (float)(n - (int)hist[i]);
  uint32_t sum = 0;
  for (int k = 0; k < i; k++) lut[k] = 0;
  lut[i++] = 0;
  for (; i < 256; i++)
  {
    sum += hist[i];
    float v = (float)sum * scale;
    int r = (int)(v + 0.5f);                /* cv::saturate_cast<uchar> rounds */
    lut[i] = (uint8_t)(r > 255 ? 255 : r);
  }

  for (int k = 0; k < n; k++) dst[k] = lut[src[k]];
}

#endif /* !CORE_CM4 */
