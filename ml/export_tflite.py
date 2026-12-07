#!/usr/bin/env python3
"""
export_tflite.py - turn the trained Keras model into the int8 model for the board
(DESIGN.md 8.3, 8.4) and check it.

  - full-integer quantisation: int8 weights and activations, int8 input and output.
    Input: the Keras model takes pixel / 255, so the int8 input is pixel - 128
    (scale 1/255, zero point -128); the M7 feeds exactly that.
  - runs the int8 model (TFLite reference kernels, no CPU speed-ups) on the
    validation crops and picks the threshold with the fewest errors on both classes
    (your crops rejected % + other people accepted %); when a range of thresholds
    is equally good it takes the middle of the range. Prints the confusion matrix.
  - writes golden vectors: a few validation crops with the int8 output they must
    give on the board (checked by the M7 SELF_TEST in M10).

Outputs in ml/out/: face_cnn_int8.tflite, model_info.json, golden.npz, and the
board's header firmware/CM7/Core/Inc/face_model.h (threshold + input offset).
After a retrain, regenerate the X-CUBE-AI code from the new .tflite
(DESIGN.md 8.4) and rebuild the M7.

  .venv-ml/bin/python ml/export_tflite.py [--max-far 0.01]
"""
import argparse
import json
import os

import cv2
import numpy as np

os.environ.setdefault("TF_CPP_MIN_LOG_LEVEL", "2")
import tensorflow as tf  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
HEADER = os.path.join(os.path.dirname(HERE), "firmware", "CM7", "Core", "Inc", "face_model.h")
CROPS = os.path.join(HERE, "data", "crops")
OUT = os.path.join(HERE, "out")


def load(paths):
    return np.stack([cv2.imread(os.path.join(CROPS, p), cv2.IMREAD_GRAYSCALE) for p in paths])


def label_of(path):
    return 1 if path.startswith("me" + os.sep) or path.startswith("me/") else 0


def run_int8(interp, imgs):
    """Scores of the int8 model: raw int8 output and the float it stands for."""
    inp, out = interp.get_input_details()[0], interp.get_output_details()[0]
    s_in, z_in = inp["quantization"]
    s_out, z_out = out["quantization"]
    q, f = [], []
    for img in imgs:
        x = np.round(img.astype(np.float32) / 255.0 / s_in + z_in).clip(-128, 127).astype(np.int8)
        interp.set_tensor(inp["index"], x[None, ..., None])
        interp.invoke()
        y = int(interp.get_tensor(out["index"])[0, 0])
        q.append(y)
        f.append((y - z_out) * s_out)
    return np.array(q), np.array(f)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.parse_args()

    split = json.load(open(os.path.join(OUT, "split.json")))
    model = tf.keras.models.load_model(os.path.join(OUT, "face_cnn.keras"))
    rng = np.random.default_rng(split["seed"])

    # Representative data for the quantiser: training crops of both classes.
    tr = split["train"]
    rep_paths = [tr[i] for i in rng.choice(len(tr), min(500, len(tr)), replace=False)]
    rep_paths += [p for p in tr if label_of(p) == 1][:100]
    rep = load(rep_paths).astype(np.float32)[..., None] / 255.0

    def rep_data():
        for x in rep:
            yield [x[None]]

    conv = tf.lite.TFLiteConverter.from_keras_model(model)
    conv.optimizations = [tf.lite.Optimize.DEFAULT]
    conv.representative_dataset = rep_data
    conv.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
    conv.inference_input_type = tf.int8
    conv.inference_output_type = tf.int8
    tfl = conv.convert()
    path = os.path.join(OUT, "face_cnn_int8.tflite")
    open(path, "wb").write(tfl)

    interp = tf.lite.Interpreter(model_content=tfl,   # reference kernels, closest to the MCU
                                 experimental_op_resolver_type=tf.lite.experimental.OpResolverType.BUILTIN_REF)
    interp.allocate_tensors()
    inp, out = interp.get_input_details()[0], interp.get_output_details()[0]
    ops = sorted({d["op_name"] for d in interp._get_ops_details()})
    print(f"{path}: {len(tfl) / 1024:.1f} KB, {model.count_params()} parameters")
    print(f"  input  int8 {list(inp['shape'])} scale {inp['quantization'][0]:.6f} zero {inp['quantization'][1]}")
    print(f"  output int8 {list(out['shape'])} scale {out['quantization'][0]:.6f} zero {out['quantization'][1]}")
    print(f"  ops: {', '.join(ops)}")

    va = split["val"]
    y = np.array([label_of(p) for p in va])
    xv = load(va)
    q, f = run_int8(interp, xv)
    pf = model.predict(xv.astype(np.float32)[..., None] / 255.0, verbose=0)[:, 0]
    print(f"  int8 vs float score: mean |diff| {np.mean(np.abs(f - pf)):.4f}, max {np.max(np.abs(f - pf)):.4f}")

    # Threshold in the int8 output domain (P(me) >= t): fewest errors, middle of ties.
    nm_q, me_q = q[y == 0], q[y == 1]
    err = {t: (np.mean(me_q < t) if len(me_q) else 0) + np.mean(nm_q >= t) for t in range(-127, 128)}
    best = min(err.values())
    ties = [t for t in err if err[t] <= best + 1e-12]
    t = ties[len(ties) // 2]
    far = np.mean(nm_q >= t)
    frr = np.mean(me_q < t) if len(me_q) else float("nan")
    tp, fn = int(np.sum(me_q >= t)), int(np.sum(me_q < t))
    fp, tn = int(np.sum(nm_q >= t)), int(np.sum(nm_q < t))
    print(f"\nvalidation, int8 model, threshold {t} (P(me) >= {(t - out['quantization'][1]) * out['quantization'][0]:.3f}):")
    print(f"                 predicted me   predicted not me")
    print(f"  actually me      {tp:8d}       {fn:8d}")
    print(f"  actually not me  {fp:8d}       {tn:8d}")
    print(f"  your crops accepted: {100 * (1 - frr):.1f} %   other people accepted (FAR): {100 * far:.2f} %")
    print(f"  balanced accuracy: {100 * (0.5 * (1 - frr) + 0.5 * (1 - far)):.1f} %")

    # Golden vectors: 4 of each class (or fewer), with the int8 output they must give.
    pick = list(np.where(y == 1)[0][:4]) + list(np.where(y == 0)[0][:4])
    np.savez(os.path.join(OUT, "golden.npz"), crops=xv[pick], expected_q=q[pick],
             paths=np.array([va[i] for i in pick]))
    info = {"tflite": os.path.basename(path), "bytes": len(tfl), "params": int(model.count_params()),
            "input_scale": float(inp["quantization"][0]), "input_zero": int(inp["quantization"][1]),
            "output_scale": float(out["quantization"][0]), "output_zero": int(out["quantization"][1]),
            "threshold_q": int(t), "val_far": float(far), "val_frr": float(frr),
            "val_me": int(len(me_q)), "val_not_me": int(len(nm_q)), "val_groups_me":
            [g for g in split["val_groups"] if not g.startswith("lfw_")], "ops": ops}
    json.dump(info, open(os.path.join(OUT, "model_info.json"), "w"), indent=2)

    # The board converts a crop pixel p to the int8 input as p - 128: exact only
    # if the input scale is 1/255 and the zero point -128.
    if abs(inp["quantization"][0] * 255 - 1) > 1e-6 or inp["quantization"][1] != -128:
        raise SystemExit("unexpected input quantisation; the board's p - 128 would be wrong")
    with open(HEADER, "w") as h:
        h.write(f"""/* face_model.h - GENERATED by ml/export_tflite.py, do not edit.
 * Model {os.path.basename(path)}: {model.count_params()} parameters, {len(tfl)} bytes.
 * Validation: {len(me_q)} me / {len(nm_q)} not me crops, FAR {100 * far:.2f} %, FRR {100 * frr:.2f} %.
 */
#ifndef FACE_MODEL_H
#define FACE_MODEL_H

/* int8 input = crop pixel - FACE_INPUT_OFFSET (input scale 1/255, zero point -128) */
#define FACE_INPUT_OFFSET   128

/* A photo votes "me" if the int8 output q >= FACE_THRESHOLD_Q.
   P(me) = (q + 128) / 256, so this is P(me) >= {(t + 128) / 256:.3f}. */
#define FACE_THRESHOLD_Q    ({int(t)})

#endif /* FACE_MODEL_H */
""")
    print(f"-> {OUT}/face_cnn_int8.tflite, model_info.json, golden.npz, {os.path.relpath(HEADER, os.path.dirname(HERE))}")


if __name__ == "__main__":
    main()
