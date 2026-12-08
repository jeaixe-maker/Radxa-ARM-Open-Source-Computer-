#!/usr/bin/env python3
"""最小 NPU 冒烟测试：确认 /dev/aipu 可用、NPU 真的被调用（看 aipu 中断计数）、MatMul 数值正确。

用法:
    export OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/
    /home/radxa/npu-env/bin/python npu_smoke.py
"""
import os
import time

import numpy as np
import onnx
import onnxruntime as ort
from onnx import TensorProto, helper, numpy_helper


def aipu_irqs():
    for line in open("/proc/interrupts"):
        if " aipu" in line:
            return sum(int(c) for c in line.split()[1:] if c.isdigit())
    return None


def main():
    print("provider:", ort.get_available_providers())
    if not os.path.exists("/dev/aipu"):
        raise SystemExit("没有 /dev/aipu：NPU 驱动没起来")

    n = 256
    rng = np.random.default_rng(0)
    w = (rng.standard_normal((n, n)).astype(np.float32) / np.sqrt(n))
    g = helper.make_graph(
        [helper.make_node("MatMul", ["x", "w"], ["y"])], "g",
        [helper.make_tensor_value_info("x", TensorProto.FLOAT, [1, n])],
        [helper.make_tensor_value_info("y", TensorProto.FLOAT, [1, n])],
        [numpy_helper.from_array(w, "w")])
    m = helper.make_model(g, opset_imports=[helper.make_opsetid("", 17)])
    m.ir_version = 9

    so = ort.SessionOptions()
    so.log_severity_level = 3
    so.graph_optimization_level = ort.GraphOptimizationLevel.ORT_DISABLE_ALL
    s = ort.InferenceSession(m.SerializeToString(), so, providers=["ZhouyiExecutionProvider"])

    x = rng.standard_normal((1, n)).astype(np.float32)
    irq0 = aipu_irqs()
    out = s.run(None, {"x": x})[0]
    t = time.perf_counter()
    for _ in range(20):
        s.run(None, {"x": x})
    dt = (time.perf_counter() - t) / 20
    irq1 = aipu_irqs()

    print(f"MatMul [1,{n}]x[{n},{n}]: maxerr={np.abs(out - x @ w).max():.2e}  {dt*1e3:.2f} ms/次")
    print(f"aipu 中断计数 {irq0} -> {irq1}（增加说明真的走了 NPU）")


if __name__ == "__main__":
    main()
