/**
 * haar_detect.c - Viola-Jones face detection (DESIGN.md 7.7), following
 * OpenCV 4 CascadeClassifier::detectMultiScale + groupRectangles.
 *
 * For each scale factor f = 1, sf, sf^2, ...:
 *   window = round(24 f); skip if < min_size, stop if > max_size
 *   shrink the image to round(W/f) x round(H/f), build integral images
 *   slide the 24x24 window (step 2, or 1 once f >= 2); for each position:
 *     norm = 1 / sqrt(484 * sumsq - sum^2) over the inner 22x22
 *     for each stage: total = sum of stumps, each stump:
 *         value = (sum of weight * rectangle sum) * norm
 *         total += value < threshold ? left : right
 *       if total < stage threshold: not a face, next position
 *     all stages passed: a hit at (round(x f), round(y f), window, window)
 * Then hits that overlap are merged (groupRectangles, eps = 0.2) and groups
 * with more than min_neighbors hits are kept.
 */
#include "vision.h"
#include <math.h>

/* Work buffers (no malloc): pyramid level + its integral images + hits. */
static uint8_t  level[VJ_MAX_W * VJ_MAX_H];
static uint32_t isum[(VJ_MAX_W + 1) * (VJ_MAX_H + 1)];
static uint32_t isq [(VJ_MAX_W + 1) * (VJ_MAX_H + 1)];
static vj_box_t hits[VJ_MAX_HITS];
static int      label[VJ_MAX_HITS];

static int iround(double v) { return (int)(v >= 0 ? v + 0.5 : v - 0.5); }

/* Sum of a rectangle in an integral image with row stride s. */
static inline uint32_t rect_sum(const uint32_t *ii, int s, int x, int y, int w, int h)
{
  return ii[(y + h) * s + (x + w)] - ii[y * s + (x + w)] - ii[(y + h) * s + x] + ii[y * s + x];
}

/* Run the cascade on the window at (x, y) of the current level. */
static int window_is_face(const vj_cascade_t *c, int x, int y, int stride)
{
  /* Lighting normalisation over the inner (win-2) x (win-2) rectangle. */
  const int nw = c->win_w - 2, nh = c->win_h - 2;
  const double area = (double)nw * nh;
  double s  = rect_sum(isum, stride, x + 1, y + 1, nw, nh);
  double sq = rect_sum(isq,  stride, x + 1, y + 1, nw, nh);
  double nf = area * sq - s * s;
  nf = (nf > 0.0) ? sqrt(nf) : 1.0;
  const double norm = 1.0 / nf;

  for (int si = 0; si < c->n_stages; si++)
  {
    const vj_stage_t *st = &c->stages[si];
    float total = 0.0f;
    for (int k = 0; k < st->n_stumps; k++)
    {
      const vj_stump_t   *sp = &c->stumps[st->first_stump + k];
      const vj_feature_t *ft = &c->features[sp->feature];
      float v = 0.0f;
      for (int r = 0; r < ft->n_rects; r++)
      {
        const vj_rect_t *rc = &c->rects[ft->first_rect + r];
        v += rc->weight * (float)rect_sum(isum, stride, x + rc->x, y + rc->y, rc->w, rc->h);
      }
      total += ((double)v * norm < sp->threshold) ? sp->left : sp->right;
    }
    if (total < st->threshold) return 0;      /* rejected by this stage */
  }
  return 1;
}

/* cv::SimilarRects with eps. */
static int similar(const vj_box_t *a, const vj_box_t *b, double eps)
{
  int mw = a->w < b->w ? a->w : b->w;
  int mh = a->h < b->h ? a->h : b->h;
  double delta = eps * (mw + mh) * 0.5;
  return fabs((double)a->x - b->x) <= delta &&
         fabs((double)a->y - b->y) <= delta &&
         fabs((double)(a->x + a->w) - (b->x + b->w)) <= delta &&
         fabs((double)(a->y + a->h) - (b->y + b->h)) <= delta;
}

static int find_root(int i) { while (label[i] != i) i = label[i] = label[label[i]]; return i; }

/* cv::groupRectangles(hits, min_neighbors, eps). Returns the number kept. */
static int group(int n, int min_neighbors, double eps, vj_box_t *out, int max_out)
{
  /* 1) partition into classes of mutually similar boxes (union-find) */
  for (int i = 0; i < n; i++) label[i] = i;
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++)
      if (similar(&hits[i], &hits[j], eps))
      {
        int a = find_root(i), b = find_root(j);
        if (a != b) label[b] = a;
      }

  /* 2) average box and count per class (classes numbered in first-seen order) */
  static int     cls_of_root[VJ_MAX_HITS];
  static int64_t ax[VJ_MAX_HITS], ay[VJ_MAX_HITS], aw[VJ_MAX_HITS], ah[VJ_MAX_HITS];
  static int     cnt[VJ_MAX_HITS];
  static vj_box_t avg[VJ_MAX_HITS];
  int ncls = 0;
  for (int i = 0; i < n; i++) cls_of_root[i] = -1;
  for (int i = 0; i < n; i++)
  {
    int r = find_root(i);
    if (cls_of_root[r] < 0) { cls_of_root[r] = ncls; ax[ncls] = ay[ncls] = aw[ncls] = ah[ncls] = 0; cnt[ncls] = 0; ncls++; }
    int k = cls_of_root[r];
    ax[k] += hits[i].x; ay[k] += hits[i].y; aw[k] += hits[i].w; ah[k] += hits[i].h; cnt[k]++;
  }
  for (int k = 0; k < ncls; k++)
  {
    float s = 1.0f / (float)cnt[k];
    avg[k].x = (int16_t)iround(ax[k] * s); avg[k].y = (int16_t)iround(ay[k] * s);
    avg[k].w = (int16_t)iround(aw[k] * s); avg[k].h = (int16_t)iround(ah[k] * s);
  }

  /* 3) keep classes with more than min_neighbors hits, and drop a small box
        that lies inside a bigger, better-supported one */
  int nout = 0;
  for (int i = 0; i < ncls; i++)
  {
    int n1 = cnt[i];
    if (n1 <= min_neighbors) continue;
    const vj_box_t *r1 = &avg[i];
    int j;
    for (j = 0; j < ncls; j++)
    {
      int n2 = cnt[j];
      if (j == i || n2 <= min_neighbors) continue;
      const vj_box_t *r2 = &avg[j];
      int dx = iround(r2->w * eps), dy = iround(r2->h * eps);
      if (r1->x >= r2->x - dx && r1->y >= r2->y - dy &&
          r1->x + r1->w <= r2->x + r2->w + dx && r1->y + r1->h <= r2->y + r2->h + dy &&
          (n2 > (n1 > 3 ? n1 : 3) || n1 < 3))
        break;
    }
    if (j == ncls && nout < max_out) out[nout++] = *r1;
  }
  return nout;
}

int vj_detect(const vj_cascade_t *c, const uint8_t *img, int w, int h,
              const vj_params_t *p, vj_box_t *out, int max_out, vj_stats_t *stats)
{
  int nhits = 0, windows = 0, scales = 0;
  /* cv: maxSize defaults to the image size (width and height separately) */
  int max_w = p->max_size > 0 ? p->max_size : w;
  int max_h = p->max_size > 0 ? p->max_size : h;

  if (w > VJ_MAX_W || h > VJ_MAX_H) return 0;

  for (double f = 1.0; ; f *= p->scale_factor)
  {
    int win_w = iround(c->win_w * f), win_h = iround(c->win_h * f);
    int lw = iround(w / f), lh = iround(h / f);
    if (lw < c->win_w || lh < c->win_h) break;          /* level smaller than the window */
    if (win_w > max_w || win_h > max_h) break;
    if (win_w < p->min_size || win_h < p->min_size) continue;

    vj_resize(img, w, h, level, lw, lh);
    vj_integral(level, lw, lh, isum, isq);
    scales++;

    const int step = (f >= 2.0) ? 1 : 2;
    const int stride = lw + 1;
    for (int y = 0; y + c->win_h <= lh; y += step)
      for (int x = 0; x + c->win_w <= lw; x += step)
      {
        windows++;
        if (window_is_face(c, x, y, stride) && nhits < VJ_MAX_HITS)
        {
          hits[nhits].x = (int16_t)iround(x * f);
          hits[nhits].y = (int16_t)iround(y * f);
          hits[nhits].w = (int16_t)win_w;
          hits[nhits].h = (int16_t)win_h;
          nhits++;
        }
      }
  }

  if (stats) { stats->raw_hits = nhits; stats->windows = windows; stats->scales = scales; }
  return group(nhits, p->min_neighbors, 0.2, out, max_out);
}
