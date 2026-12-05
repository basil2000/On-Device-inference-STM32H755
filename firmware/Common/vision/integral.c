/**
 * integral.c - integral image ("summed-area table") and integral of squares.
 * After this, the sum of any rectangle is 4 reads: D - B - C + A.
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

void vj_integral(const uint8_t *img, int w, int h, int stride, uint32_t *sum, uint32_t *sqsum)
{
  for (int x = 0; x <= w; x++) { sum[x] = 0; sqsum[x] = 0; }

  for (int y = 1; y <= h; y++)
  {
    const uint8_t *row = img + (y - 1) * w;
    uint32_t s = 0, sq = 0;                   /* running sums of this row */
    sum[y * stride] = 0;
    sqsum[y * stride] = 0;
    for (int x = 1; x <= w; x++)
    {
      uint32_t v = row[x - 1];
      s  += v;
      sq += v * v;
      sum[y * stride + x]   = sum[(y - 1) * stride + x]   + s;
      sqsum[y * stride + x] = sqsum[(y - 1) * stride + x] + sq;
    }
  }
}

#endif /* !CORE_CM4 */
