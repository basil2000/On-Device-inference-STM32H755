#!/usr/bin/env python3
"""
train.py - train the "me / not me" CNN (DESIGN.md 8.3) on the crops from make_crops.py.

  Input 64x64x1 (pixel / 255; the board feeds pixel - 128 to the int8 model)
  Conv 3x3, 8, stride 2 -> ReLU                       32x32x8
  DWConv 3x3 stride 2 + Conv 1x1, 16 (BN, ReLU)       16x16x16
  DWConv 3x3 stride 2 + Conv 1x1, 32                   8x8x32
  DWConv 3x3 stride 2 + Conv 1x1, 64                   4x4x64
  GlobalAvgPool -> Dropout -> Dense 1 -> sigmoid = P(me)

Split: whole groups go to validation (sessions of you, persons of LFW), so the
same moment or the same person is never on both sides.
Batches: about 1 "me" per 3 "not me", with augmentation (rotation, shift, scale,
flip, lighting, blur) applied to the crop and then the crop equalised again,
because the board equalises every crop.

Writes ml/out/face_cnn.keras and ml/out/split.json (used by export_tflite.py).

  .venv-ml/bin/python ml/train.py [--epochs 30]
"""
import argparse
import csv
import json
import os
import random

import cv2
import numpy as np

os.environ.setdefault("TF_CPP_MIN_LOG_LEVEL", "2")
import tensorflow as tf  # noqa: E402
from tensorflow import keras  # noqa: E402
from tensorflow.keras import layers  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
CROPS = os.path.join(HERE, "data", "crops")
OUT = os.path.join(HERE, "out")
SIZE = 64


def load_index():
    with open(os.path.join(CROPS, "index.csv")) as f:
        rows = list(csv.DictReader(f))
    imgs = np.stack([cv2.imread(os.path.join(CROPS, r["path"]), cv2.IMREAD_GRAYSCALE) for r in rows])
    labels = np.array([int(r["label"]) for r in rows], np.int32)
    groups = [r["group"] for r in rows]
    return rows, imgs, labels, groups


def split_groups(labels, groups, val_frac, seed, val_me=None):
    """Validation = whole groups, never part of one.
    not_me: ~val_frac of the LFW persons, at random.
    me: your largest sitting always stays in training; the next largest sittings go to
    validation until they hold ~val_frac of your photos (at least one sitting)."""
    rng = random.Random(seed)
    val = set()
    gs = sorted({g for g, l in zip(groups, labels) if l == 0})
    rng.shuffle(gs)
    val.update(gs[:max(1, int(round(len(gs) * val_frac)))])
    sizes = {}
    for g, l in zip(groups, labels):
        if l == 1:
            sizes[g] = sizes.get(g, 0) + 1
    if val_me:                                     # sittings chosen with --val-me
        missing = [g for g in val_me if g not in sizes]
        if missing:
            raise SystemExit(f"--val-me: no sitting {missing}; sittings: {sorted(sizes)}")
        val.update(val_me)
        is_val = np.array([g in val for g in groups])
        return np.where(~is_val)[0], np.where(is_val)[0], sorted(val)
    order = sorted(sizes, key=lambda g: (-sizes[g], g))
    total, n_val = sum(sizes.values()), 0
    for g in order[1:]:
        if n_val >= val_frac * total:
            break
        val.add(g)
        n_val += sizes[g]
    is_val = np.array([g in val for g in groups])
    return np.where(~is_val)[0], np.where(is_val)[0], sorted(val)


def augment(img, rng):
    """Random rotation / shift / scale / flip / lighting / blur, then equalise."""
    a = rng.uniform(-10, 10)
    s = rng.uniform(0.9, 1.1)
    tx, ty = rng.uniform(-3, 3), rng.uniform(-3, 3)
    m = cv2.getRotationMatrix2D((SIZE / 2 - 0.5, SIZE / 2 - 0.5), a, s)
    m[:, 2] += (tx, ty)
    out = cv2.warpAffine(img, m, (SIZE, SIZE), flags=cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)
    if rng.random() < 0.5:
        out = out[:, ::-1]
    if rng.random() < 0.7:                                       # light from one side
        t = rng.uniform(0, 2 * np.pi)
        yy, xx = np.mgrid[0:SIZE, 0:SIZE] / (SIZE - 1) - 0.5
        ramp = 1.0 + rng.uniform(0.2, 0.7) * (np.cos(t) * xx + np.sin(t) * yy) * 2
        out = np.clip(out * ramp, 0, 255).astype(np.uint8)
    g = rng.uniform(0.6, 1.6)                                    # lighting (gamma)
    out = (255.0 * (out / 255.0) ** g).astype(np.uint8)
    if rng.random() < 0.3:                                       # focus / motion softness
        out = cv2.GaussianBlur(out, (3, 3), rng.uniform(0.3, 1.0))
    if rng.random() < 0.3:                                       # sensor noise
        out = np.clip(out + rng.normal(0, 4, out.shape), 0, 255).astype(np.uint8)
    return cv2.equalizeHist(np.ascontiguousarray(out))           # = vj_equalize


class Batches(keras.utils.PyDataset):
    def __init__(self, imgs, labels, idx, batch, me_ratio, seed, **kw):
        super().__init__(**kw)
        self.imgs, self.labels, self.batch, self.seed = imgs, labels, batch, seed
        self.neg = idx[labels[idx] == 0]
        self.pos = idx[labels[idx] == 1]
        self.n_pos = int(len(self.neg) * me_ratio)      # oversample "me"
        self.epoch = 0
        self.on_epoch_end()

    def on_epoch_end(self):
        rng = np.random.default_rng(self.seed + self.epoch)
        self.epoch += 1
        order = np.concatenate([self.neg, rng.choice(self.pos, self.n_pos, replace=True)])
        rng.shuffle(order)
        self.order = order

    def __len__(self):
        return len(self.order) // self.batch

    def __getitem__(self, i):
        rng = np.random.default_rng((self.seed, self.epoch, i))
        ids = self.order[i * self.batch:(i + 1) * self.batch]
        x = np.stack([augment(self.imgs[k], rng) for k in ids]).astype(np.float32)[..., None] / 255.0
        return x, self.labels[ids].astype(np.float32)


def build_model():
    def dw_block(x, ch):
        x = layers.DepthwiseConv2D(3, strides=2, padding="same", use_bias=False)(x)
        x = layers.BatchNormalization()(x)
        x = layers.ReLU()(x)
        x = layers.Conv2D(ch, 1, use_bias=False)(x)
        x = layers.BatchNormalization()(x)
        return layers.ReLU()(x)

    inp = keras.Input((SIZE, SIZE, 1), name="crop")
    x = layers.Conv2D(8, 3, strides=2, padding="same", use_bias=False)(inp)
    x = layers.BatchNormalization()(x)
    x = layers.ReLU()(x)
    for ch in (16, 32, 64):
        x = dw_block(x, ch)
    x = layers.GlobalAveragePooling2D()(x)
    x = layers.Dropout(0.2)(x)
    out = layers.Dense(1, activation="sigmoid", name="p_me")(x)
    return keras.Model(inp, out, name="face_cnn")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--epochs", type=int, default=30)
    ap.add_argument("--batch", type=int, default=64)
    ap.add_argument("--me-ratio", type=float, default=1 / 3, help="'me' samples per 'not me' sample")
    ap.add_argument("--val-frac", type=float, default=0.2)
    ap.add_argument("--seed", type=int, default=615)
    ap.add_argument("--val-me", nargs="*", default=None,
                    help="your sittings to hold out for validation (default: chosen by size)")
    args = ap.parse_args()

    keras.utils.set_random_seed(args.seed)
    rows, imgs, labels, groups = load_index()
    tr, va, val_groups = split_groups(labels, groups, args.val_frac, args.seed, args.val_me)
    print(f"train: {int(labels[tr].sum())} me / {int((labels[tr] == 0).sum())} not me;  "
          f"val: {int(labels[va].sum())} me / {int((labels[va] == 0).sum())} not me")
    print("val sessions of 'me':", [g for g in val_groups if not g.startswith("lfw_")])

    model = build_model()
    model.summary(print_fn=lambda s: print(s) if "params" in s.lower() else None)
    model.compile(optimizer=keras.optimizers.Adam(1e-3), loss="binary_crossentropy",
                  metrics=[keras.metrics.AUC(name="auc"), keras.metrics.BinaryAccuracy(name="acc")])

    xv = imgs[va].astype(np.float32)[..., None] / 255.0
    yv = labels[va].astype(np.float32)
    w_val = np.where(yv == 1, (yv == 0).sum() / max(yv.sum(), 1), 1.0)   # balanced val loss
    train = Batches(imgs, labels, tr, args.batch, args.me_ratio, args.seed, workers=4, use_multiprocessing=False)
    os.makedirs(OUT, exist_ok=True)
    model.fit(train, epochs=args.epochs, validation_data=(xv, yv, w_val), verbose=2,
              callbacks=[keras.callbacks.ReduceLROnPlateau("val_loss", factor=0.5, patience=4),
                         keras.callbacks.EarlyStopping("val_loss", patience=8, restore_best_weights=True)])
    model.save(os.path.join(OUT, "face_cnn.keras"))

    p = model.predict(xv, verbose=0)[:, 0]
    me, nm = p[yv == 1], p[yv == 0]
    print(f"\nvalidation (float model): {len(me)} me, {len(nm)} not me")
    for t in (0.5, 0.7, 0.9):
        print(f"  threshold {t:.1f}: me accepted {np.mean(me >= t) * 100:5.1f} %, "
              f"others accepted {np.mean(nm >= t) * 100:5.2f} %")

    with open(os.path.join(OUT, "split.json"), "w") as f:
        json.dump({"train": [rows[i]["path"] for i in tr], "val": [rows[i]["path"] for i in va],
                   "val_groups": val_groups, "seed": args.seed}, f)
    print(f"-> {os.path.join(OUT, 'face_cnn.keras')}")


if __name__ == "__main__":
    main()
