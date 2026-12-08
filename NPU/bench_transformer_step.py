#!/usr/bin/env python3
"""模拟 GPT-SoVITS 的 t2s GPT 一步解码：24 层 × (QKV / out / FFN) 纯 rank-2 MatMul。

（真实一步还含 attention 的 2 个 MatMul + Softmax，这里略去，量级足够说明问题）

用法:
    export OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/
    /home/radxa/npu-env/bin/python bench_transformer_step.py

结果:
    96 个 MatMul 的 24 层前向：NPU 39.8ms / 4.4 GFLOPS；CPU 约 60ms。
    注意：必须 ORT_DISABLE_ALL，否则 ORT 把 MatMul+Add 融成 Gemm（EP 不支持），
          图会被切成 48 个 partition，NPU 反而更慢（56.6ms）。
    GPT 在 GPU(TITAN V) 上每 token 约 87ms（Python/launch 开销主导），单看这一步 NPU 反而略快；
    但真实的 GPT 一步还有 attention：EP 不支持 rank-3 MatMul，QK^T 要按 head 拆成 16×2 个
    rank-2 小 MatMul，算子数从 4/层 涨到 36/层，一步 ~260ms，优势就没了。
    另外整条链路的瓶颈是 CFM DiT（~25 TFLOP），那一段 NPU 完全没戏。
"""
import time

import numpy as np
import onnx
import onnxruntime as ort
from onnx import TensorProto, helper, numpy_helper

rng = np.random.default_rng(0)
d, ff, L = 512, 2048, 24


def build():
    inits, nodes, x = [], [], "x"

    def add_w(name, a, b):
        inits.append(numpy_helper.from_array(
            rng.standard_normal((a, b)).astype(np.float32) / np.sqrt(a), name))
        return name

    for i in range(L):
        nodes += [helper.make_node("MatMul", [x, add_w(f"wq{i}", d, 3 * d)], [f"t_qkv{i}"]),
                  helper.make_node("MatMul", [f"t_qkv{i}", add_w(f"wo{i}", 3 * d, d)], [f"t_a{i}"]),
                  helper.make_node("Add", [f"t_a{i}", x], [f"t_r{i}"]),
                  helper.make_node("MatMul", [f"t_r{i}", add_w(f"wf{i}", d, ff)], [f"t_h{i}"]),
                  helper.make_node("MatMul", [f"t_h{i}", add_w(f"wg{i}", ff, d)], [f"t_o{i}"]),
                  helper.make_node("Add", [f"t_o{i}", f"t_r{i}"], [f"t_y{i}"])]
        x = f"t_y{i}"
    g = helper.make_graph(nodes, "g", [helper.make_tensor_value_info("x", TensorProto.FLOAT, [1, d])],
                          [helper.make_tensor_value_info(x, TensorProto.FLOAT, [1, d])], inits)
    m = helper.make_model(g, opset_imports=[helper.make_opsetid("", 17)])
    m.ir_version = 9
    return m


if __name__ == "__main__":
    m = build()
    xf = rng.standard_normal((1, d)).astype(np.float32)
    fl = 2 * L * (d * 3 * d + 3 * d * d + d * ff + ff * d) / 1e9
    for prov in (["ZhouyiExecutionProvider"], ["CPUExecutionProvider"]):
        so = ort.SessionOptions()
        so.log_severity_level = 1
        so.graph_optimization_level = ort.GraphOptimizationLevel.ORT_DISABLE_ALL
        t = time.time()
        s = ort.InferenceSession(m.SerializeToString(), so, providers=prov)
        b = time.time() - t
        s.run(None, {"x": xf})
        t = time.perf_counter()
        for _ in range(20):
            s.run(None, {"x": xf})
        dt = (time.perf_counter() - t) / 20
        print(f"{prov[0]:24s} {dt*1e3:6.1f} ms/step  {fl/dt:5.1f} GFLOPS  build={b:.1f}s")
