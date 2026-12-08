#!/usr/bin/env python3
"""探测 CIX Zhouyi Z3 NPU（onnxruntime_zhouyi EP）对各类算子的支持情况。

用法:
    export OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/
    /home/radxa/npu-env/bin/python probe_ops.py --all      # 每个 case 起子进程，崩溃不影响整体
    /home/radxa/npu-env/bin/python probe_ops.py matmul2    # 单测一个 case

结论（2026-11，ZhouyiOperators-x2 25.9.19 + onnxruntime_zhouyi 1.22.0）:
    OK    : Sigmoid/Tanh/Relu/Mul/Add/Sub/Div/Sqrt/Softmax/Reshape/Transpose/
            Squeeze/Split/Concat/Slice/Cast/ReduceMean/Erf, MatMul(rank-2),
            Gemm, LayerNormalization, Conv2d, ConvTranspose2d
            —— 前提是 graph_optimization_level = ORT_DISABLE_ALL
    ⚠️    : 开默认图优化后，MatMul+Add 被融成 Gemm，EP 在那种形态下会拒绝并把整图切成
            48 个 partition（96 节点只支持 48 个），所以务必关掉图优化
            MatMul rank-3/4（matmul checker 直接 segfault，attention 必须拍平成 rank-2）
            Conv1d（内部 layout perm 直接报错）
            标量广播算子链（gelu 的 0.5*x*(1+erf(x)) 写法会崩；单独 Erf 是好的）
    BUG   : Gather 输出数值不对（误差 ~2.3），不要用
    崩溃  : 图里混入多个不支持节点时，EP 在 Compile 阶段会 segfault（exit 11）
"""
import argparse
import math
import os
import subprocess
import sys

import numpy as np
import onnx
from onnx import TensorProto, helper, numpy_helper

import onnxruntime as ort

OPSET = 17
rng = np.random.default_rng(0)


def T(name, shape, dt=TensorProto.FLOAT):
    return helper.make_tensor_value_info(name, dt, shape)


def mk(nodes, inputs, outputs, inits=()):
    g = helper.make_graph(nodes, "g", inputs, outputs, list(inits))
    m = helper.make_model(g, opset_imports=[helper.make_opsetid("", OPSET)])
    m.ir_version = 9
    onnx.checker.check_model(m)
    return m


def W(name, a, b, scale=None):
    s = 1.0 / np.sqrt(a) if scale is None else scale
    return numpy_helper.from_array((rng.standard_normal((a, b)).astype(np.float32) * s), name)


def case_matmul2():
    w = rng.standard_normal((8, 4)).astype(np.float32)
    m = mk([helper.make_node("MatMul", ["x", "w"], ["y"])], [T("x", [4, 8])], [T("y", [4, 4])],
           [numpy_helper.from_array(w, "w")])
    x = rng.standard_normal((4, 8)).astype(np.float32)
    return m, {"x": x}, lambda d: d["x"] @ w


def case_matmul3():
    w = rng.standard_normal((8, 4)).astype(np.float32)
    m = mk([helper.make_node("MatMul", ["x", "w"], ["y"])], [T("x", [1, 4, 8])], [T("y", [1, 4, 4])],
           [numpy_helper.from_array(w, "w")])
    return m, {"x": rng.standard_normal((1, 4, 8)).astype(np.float32)}, lambda d: d["x"] @ w


def case_gemm():
    w = rng.standard_normal((4, 8)).astype(np.float32)
    b = rng.standard_normal((4,)).astype(np.float32)
    m = mk([helper.make_node("Gemm", ["x", "w", "b"], ["y"], transB=1)], [T("x", [4, 8])], [T("y", [4, 4])],
           [numpy_helper.from_array(w, "w"), numpy_helper.from_array(b, "b")])
    return m, {"x": rng.standard_normal((4, 8)).astype(np.float32)}, lambda d: d["x"] @ w.T + b


def case_layernorm():
    s = rng.standard_normal((8,)).astype(np.float32) * 0.1 + 1
    b = rng.standard_normal((8,)).astype(np.float32) * 0.1
    m = mk([helper.make_node("LayerNormalization", ["x", "s", "b"], ["y"], axis=-1, epsilon=1e-5)],
           [T("x", [1, 4, 8])], [T("y", [1, 4, 8])],
           [numpy_helper.from_array(s, "s"), numpy_helper.from_array(b, "b")])
    return m, {"x": rng.standard_normal((1, 4, 8)).astype(np.float32)}, None


def case_ln_decomp():
    eps = numpy_helper.from_array(np.array([1e-5], np.float32), "eps")
    nodes = [helper.make_node("ReduceMean", ["x"], ["mu"], axes=[-1], keepdims=1),
             helper.make_node("Sub", ["x", "mu"], ["xc"]),
             helper.make_node("Mul", ["xc", "xc"], ["xc2"]),
             helper.make_node("ReduceMean", ["xc2"], ["var"], axes=[-1], keepdims=1),
             helper.make_node("Add", ["var", "eps"], ["ve"]),
             helper.make_node("Sqrt", ["ve"], ["sd"]),
             helper.make_node("Div", ["xc", "sd"], ["y"])]
    m = mk(nodes, [T("x", [1, 4, 8])], [T("y", [1, 4, 8])], [eps])
    def ref(d):
        x = d["x"]; mu = x.mean(-1, keepdims=True); var = x.var(-1, keepdims=True)
        return (x - mu) / np.sqrt(var + 1e-5)
    return m, {"x": rng.standard_normal((1, 4, 8)).astype(np.float32)}, ref


def case_softmax():
    m = mk([helper.make_node("Softmax", ["x"], ["y"], axis=-1)], [T("x", [1, 4, 8])], [T("y", [1, 4, 8])])
    return m, {"x": rng.standard_normal((1, 4, 8)).astype(np.float32)}, \
        lambda d: np.exp(d["x"]) / np.exp(d["x"]).sum(-1, keepdims=True)


def case_gelu():
    one = numpy_helper.from_array(np.array([1.0], np.float32), "one")
    half = numpy_helper.from_array(np.array([0.5], np.float32), "half")
    m = mk([helper.make_node("Erf", ["x"], ["e"]),
            helper.make_node("Add", ["x", "one"], ["x1"]),
            helper.make_node("Mul", ["x", "half"], ["h"]),
            helper.make_node("Mul", ["e", "h"], ["eh"]),
            helper.make_node("Add", ["x", "eh"], ["y"])],
           [T("x", [1, 4, 8])], [T("y", [1, 4, 8])], [one, half])
    return m, {"x": rng.standard_normal((1, 4, 8)).astype(np.float32)}, None


def case_sigmoid():
    m = mk([helper.make_node("Sigmoid", ["x"], ["y"])], [T("x", [1, 4, 8])], [T("y", [1, 4, 8])])
    return m, {"x": rng.standard_normal((1, 4, 8)).astype(np.float32)}, lambda d: 1 / (1 + np.exp(-d["x"]))


def case_gather():
    emb = rng.standard_normal((10, 8)).astype(np.float32)
    m = mk([helper.make_node("Gather", ["emb", "ids"], ["y"], axis=0)],
           [helper.make_tensor_value_info("ids", TensorProto.INT64, [1, 4])], [T("y", [1, 4, 8])],
           [numpy_helper.from_array(emb, "emb")])
    return m, {"ids": np.array([[1, 2, 3, 4]], dtype=np.int64)}, lambda d: emb[d["ids"]]


def case_conv2d():
    w = rng.standard_normal((8, 3, 3, 3)).astype(np.float32) * 0.1
    b = rng.standard_normal((8,)).astype(np.float32) * 0.1
    m = mk([helper.make_node("Conv", ["x", "w", "b"], ["y"], pads=[1, 1, 1, 1])],
           [T("x", [1, 3, 8, 8])], [T("y", [1, 8, 8, 8])],
           [numpy_helper.from_array(w, "w"), numpy_helper.from_array(b, "b")])
    return m, {"x": rng.standard_normal((1, 3, 8, 8)).astype(np.float32)}, None


def case_conv1d():
    w = rng.standard_normal((8, 3, 3)).astype(np.float32) * 0.1
    b = rng.standard_normal((8,)).astype(np.float32) * 0.1
    m = mk([helper.make_node("Conv", ["x", "w", "b"], ["y"], pads=[1, 1])],
           [T("x", [1, 3, 8])], [T("y", [1, 8, 8])],
           [numpy_helper.from_array(w, "w"), numpy_helper.from_array(b, "b")])
    return m, {"x": rng.standard_normal((1, 3, 8)).astype(np.float32)}, None


def case_convT2d():
    w = rng.standard_normal((8, 8, 1, 4)).astype(np.float32) * 0.1
    b = np.zeros((8,), np.float32)
    m = mk([helper.make_node("ConvTranspose", ["x", "w", "b"], ["y"], strides=[1, 2])],
           [T("x", [1, 8, 1, 16])], [T("y", [1, 8, 1, 34])],
           [numpy_helper.from_array(w, "w"), numpy_helper.from_array(b, "b")])
    return m, {"x": rng.standard_normal((1, 8, 1, 16)).astype(np.float32)}, None


CASES = {
    "matmul2": case_matmul2, "matmul3": case_matmul3, "gemm": case_gemm,
    "layernorm": case_layernorm, "ln_decomp": case_ln_decomp, "softmax": case_softmax,
    "gelu_bcast": case_gelu, "sigmoid": case_sigmoid, "gather": case_gather,
    "conv2d": case_conv2d, "conv1d": case_conv1d, "convT2d": case_convT2d,
}


def run_one(name):
    m, feed, ref = CASES[name]()
    so = ort.SessionOptions()
    so.log_severity_level = 3
    so.graph_optimization_level = ort.GraphOptimizationLevel.ORT_DISABLE_ALL  # 防止 MatMul+Add 融成不支持的 Gemm
    try:
        s = ort.InferenceSession(m.SerializeToString(), so, providers=["ZhouyiExecutionProvider"])
        out = s.run(None, feed)[0]
        if ref is None:
            print(f"RESULT {name:10s} OK    out={out.shape}")
        else:
            err = np.abs(out.astype(np.float32) - np.asarray(ref(feed), np.float32)).max()
            print(f"RESULT {name:10s} OK    maxerr={err:.4f} out={out.shape}")
    except Exception as e:
        print(f"RESULT {name:10s} FAIL  {str(e).replace(chr(10), ' ')[:180]}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cases", nargs="*")
    ap.add_argument("--all", action="store_true")
    a = ap.parse_args()
    if a.all or not a.cases:
        for n in CASES:
            r = subprocess.run([sys.executable, __file__, n], capture_output=True, text=True, timeout=300)
            line = [l for l in r.stdout.splitlines() if l.startswith("RESULT")]
            if line:
                print(line[0])
            elif r.returncode < 0 or r.returncode == 11 or "?? ??:0" in (r.stderr or "") or "Total errors" in (r.stderr or ""):
                print(f"RESULT {n:10s} CRASH  EP 内部 segfault（exit={r.returncode}）")
            else:
                err = (r.stderr or "").strip().splitlines()
                print(f"RESULT {n:10s} FAIL   {(err[-1] if err else 'exit=' + str(r.returncode))[:150]}")
    else:
        for n in a.cases:
            run_one(n)


if __name__ == "__main__":
    main()
