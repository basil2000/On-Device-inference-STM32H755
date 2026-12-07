/**
 * vision_cli.c - run the board's face detector (firmware/Common/vision) on the
 * Mac, on a grayscale PGM image (normally a 160x120 slot from tools/shrink.py).
 *
 * Usage: vision_cli image.pgm [scale_factor min_neighbors min_size] [--crop out.pgm]
 * Output (one line each):
 *   STATS <scales> <windows> <raw_hits> <microseconds>
 *   FACE <x> <y> <w> <h>        (zero or more, grouped)
 * --crop: also write the CNN input for the largest face (64x64, as the M7 makes
 *   it: vj_crop on the equalised image) as a PGM; nothing is written if there is
 *   no face.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "vision.h"

static uint8_t img[VJ_MAX_W * VJ_MAX_H];

static int read_pgm(const char *path, int *w, int *h)
{
  FILE *f = fopen(path, "rb");
  if (!f) return -1;
  int maxv;
  if (fscanf(f, "P5 %d %d %d", w, h, &maxv) != 3 || maxv != 255 ||
      *w > VJ_MAX_W || *h > VJ_MAX_H) { fclose(f); return -2; }
  fgetc(f);                                           /* the single whitespace */
  size_t n = (size_t)(*w) * (size_t)(*h);
  int ok = fread(img, 1, n, f) == n;
  fclose(f);
  return ok ? 0 : -3;
}

int main(int argc, char **argv)
{
  const char *crop_path = NULL;
  if (argc >= 3 && strcmp(argv[argc - 2], "--crop") == 0) { crop_path = argv[argc - 1]; argc -= 2; }
  if (argc < 2) { fprintf(stderr, "usage: %s image.pgm [scale min_neighbors min_size] [--crop out.pgm]\n", argv[0]); return 2; }
  vj_params_t p = { 1.1f, 3, 24, 0 };
  if (argc > 2) p.scale_factor  = (float)atof(argv[2]);
  if (argc > 3) p.min_neighbors = atoi(argv[3]);
  if (argc > 4) p.min_size      = atoi(argv[4]);

  int w, h;
  if (read_pgm(argv[1], &w, &h) != 0) { fprintf(stderr, "cannot read %s (P5, <= %dx%d)\n", argv[1], VJ_MAX_W, VJ_MAX_H); return 1; }

  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC, &t0);
  vj_equalize(img, img, w * h);
  vj_box_t boxes[64];
  vj_stats_t st;
  int n = vj_detect(&vj_frontalface, img, w, h, &p, boxes, 64, &st);
  clock_gettime(CLOCK_MONOTONIC, &t1);
  long us = (t1.tv_sec - t0.tv_sec) * 1000000L + (t1.tv_nsec - t0.tv_nsec) / 1000L;

  printf("STATS %d %d %d %ld\n", st.scales, st.windows, st.raw_hits, us);
  for (int i = 0; i < n; i++) printf("FACE %d %d %d %d\n", boxes[i].x, boxes[i].y, boxes[i].w, boxes[i].h);

  if (crop_path && n > 0)
  {
    int best = 0;                                     /* largest face, as on the M7 */
    for (int i = 1; i < n; i++) if (boxes[i].w * boxes[i].h > boxes[best].w * boxes[best].h) best = i;
    static uint8_t crop[VJ_CROP_SIZE * VJ_CROP_SIZE];
    vj_crop(img, w, h, &boxes[best], VJ_CROP_MARGIN, crop, VJ_CROP_SIZE);
    FILE *f = fopen(crop_path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", crop_path); return 1; }
    fprintf(f, "P5 %d %d 255\n", VJ_CROP_SIZE, VJ_CROP_SIZE);
    fwrite(crop, 1, sizeof(crop), f);
    fclose(f);
  }
  return 0;
}
