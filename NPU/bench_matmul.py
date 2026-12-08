#!/usr/bin/env python3
"""Zhouyi Z3 NPU vs 12 核 CPU：不同尺寸 MatMul 的吞吐对比。

用法:
    export OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/
    /home/radxa/npu-env/bin/python bench_matmul.py

结果（2026-11，Orion O6 / CD8180，NPU 1.2GHz）:
    shape                  NPU            CPU
    1x512x512              0.31ms  1.7G   0.05ms 11.6G
    1x512x4096             1.37ms  3.1G   0.11ms 38.5G
    1x1024x8192            3.60ms  4.7G   4.19ms  4.0G
    512x512x2048          69.10ms 15.5G  27.65ms 38.8G
    1024x512x512          31.60ms 17.0G  18.02ms 29.8G
    1024x1024x1024       109.91ms 19.5G  44.46ms 48.3G
=> NPU 单算子吞吐峰值约 20 GFLOPS，每层算子固定开销 ~0.3-0.4ms；
   批量大时仍慢于 12 核 NEON CPU。精度 ~1e-3（int8/fp16 量化）。
"""
import time

import numpy as np
import onnx
import onnxruntime as ort
from onnx import TensorProto, helper, numpy_helper

rng = np.random.default_rng(0)


def build(shape_a, shape_b):
    w = rng.standard_normal(shape_b).astype(np.float32) / np.sqrt(shape_b[0])
    g = helper.make_graph(
        [helper.make_node("MatMul", ["x", "w"], ["y"])], "g",
        [helper.make_tensor_value_info("x", TensorProto.FLOAT, list(shape_a))],
        [helper.make_tensor_value_info("y", TensorProto.FLOAT, [shape_a[0], shape_b[1]])],
        [numpy_helper.from_array(w, "w")])
    m = helper.make_model(g, opset_imports=[helper.make_opsetid("", 17)])
    m.ir_version = 9
    return m


def run(prov, m, shape_a, iters=20):
    so = ort.SessionOptions()
    so.log_severity_level = 3
    so.graph_optimization_level = ort.GraphOptimizationLevel.ORT_DISABLE_ALL
    t0 = time.time()
    s = ort.InferenceSession(m.SerializeToString(), so, providers=prov)
    build_t = time.time() - t0
    x = rng.standard_normal(shape_a).astype(np.float32)
    out = s.run(None, {"x": x})[0]
    t = time.perf_counter()
    for _ in range(iters):
        s.run(None, {"x": x})
    return build_t, (time.perf_counter() - t) / iters, out, x


if __name__ == "__main__":
    for name, A, B in [
        ("1x512x512", (1, 512), (512, 512)),
        ("1x512x4096", (1, 512), (512, 4096)),
        ("1x1024x8192", (1, 1024), (1024, 8192)),
        ("512x512x2048", (512, 512), (512, 2048)),
        ("1024x512x512", (1024, 512), (512, 512)),
        ("1024x1024x1024", (1024, 1024), (1024, 1024)),
    ]:
        m = build(A, B)
        b1, t1, o1, x = run(["ZhouyiExecutionProvider"], m, A)
        b2, t2, o2, _ = run(["CPUExecutionProvider"], m, A)
        fl = 2 * A[0] * A[1] * B[1] / 1e9
        err = np.abs(o1 - o2).max()
        print(f"{name:16s} NPU {t1*1e3:7.2f}ms ({fl/t1:5.1f} GFLOPS, build {b1:4.1f}s) | "
              f"CPU {t2*1e3:7.2f}ms ({fl/t2:5.1f} GFLOPS) | maxerr {err:.5f}")
