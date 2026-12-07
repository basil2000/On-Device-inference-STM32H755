/**
 * crop.c - CROP + NORMALIZE of the vision pipeline (DESIGN.md 7.7): cut a square
 * around the detected face, with a margin, resize it to n x n (bilinear) and
 * equalise it. This is the CNN's input, so the Mac (training data, tools/vision_cli)
 * and the M7 must produce the same bytes: integer maths only, no floats.
 *
 *   side = box side + 2 * round(box side * margin_pct / 100)
 *   the square has the same centre as the box (left/top = box x/y - margin)
 *   source x of output pixel dx = left + (dx + 0.5) * side / n - 0.5
 *     (the OpenCV INTER_LINEAR mapping, as in resize.c), 11-bit fixed point
 *   pixels outside the image repeat the nearest edge pixel
 */
/* The face detector runs on the Cortex-M7 (and on the Mac for tests). Both CubeIDE
   projects compile everything under Common/, so skip this file on the Cortex-M4. */
#if !defined(CORE_CM4)

/* CubeIDE's Debug build compiles everything at -O0 (DESIGN.md 7.7). */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2", "fp-contract=off")
#endif

#include "vision.h"

#define COEF_BITS  11
#define COEF_ONE   (1 << COEF_BITS)

static int floor_div(int a, int b) { return (a >= 0) ? a / b : -((-a + b - 1) / b); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* Source position of output pixel d along one axis: index i0 (clamped), the next
   index i1 (clamped) and the weight of i1 in 11-bit fixed point. */
static void map_crop_axis(int d, int n, int start, int side, int size, int *i0, int *i1, int *wt)
{
  /* s = start + (2d + 1) * side / (2n) - 0.5, times COEF_ONE */
  int s = start * COEF_ONE + ((2 * d + 1) * side * COEF_ONE) / (2 * n) - COEF_ONE / 2;
  int i = floor_div(s, COEF_ONE);
  *wt = s - i * COEF_ONE;
  *i0 = clampi(i, 0, size - 1);
  *i1 = clampi(i + 1, 0, size - 1);
}

void vj_crop(const uint8_t *src, int w, int h, const vj_box_t *box, int margin_pct,
             uint8_t *dst, int n)
{
  const int m     = (box->w * margin_pct + 50) / 100;
  const int side  = box->w + 2 * m;
  const int left  = box->x - m;
  const int top   = box->y - m;

  for (int y = 0; y < n; y++)
  {
    int y0, y1, wy;
    map_crop_axis(y, n, top, side, h, &y0, &y1, &wy);
    const uint8_t *r0 = src + y0 * w;
    const uint8_t *r1 = src + y1 * w;
    for (int x = 0; x < n; x++)
    {
      int x0, x1, wx;
      map_crop_axis(x, n, left, side, w, &x0, &x1, &wx);
      int t = r0[x0] * (COEF_ONE - wx) + r0[x1] * wx;   /* 11-bit scaled */
      int b = r1[x0] * (COEF_ONE - wx) + r1[x1] * wx;
      int v = t * (COEF_ONE - wy) + b * wy;             /* 22-bit scaled */
      dst[y * n + x] = (uint8_t)((v + (1 << (2 * COEF_BITS - 1))) >> (2 * COEF_BITS));
    }
  }
  vj_equalize(dst, dst, n * n);
}

#endif /* !CORE_CM4 */
