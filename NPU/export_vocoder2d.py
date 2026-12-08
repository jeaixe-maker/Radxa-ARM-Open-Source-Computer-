#!/usr/bin/env python3
"""把 v5dev 的 HiFiGAN 声码器导出成 ONNX（改写成 2D 卷积），验证数值一致并尝试跑 NPU。

背景：Zhouyi EP 不支持 Conv1d（layout 转换直接报错），所以把 Conv1d/ConvTranspose1d
      等价改写成 Conv2d/ConvTranspose2d（H=1，W=T）。改写后 torch 与原模型逐位一致。

用法:
    export OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/
    /home/radxa/npu-env/bin/python export_vocoder2d.py --frames 500
    /home/radxa/npu-env/bin/python export_vocoder2d.py --frames 500 --dup-h   # 绕 H=1 的另一种尝试

结果（2026-11）:
    CPU EP : T=500 帧（5 秒 48kHz）3.5s，maxerr 2e-5（数值正确）
    NPU EP : 编译失败 —— 编译器 layout 优化 pass 把 [1,256,1,T] 当成 NHWC 转置，
             报 "Invalid shape: [1,1,5000,256](NHWC), expected: [1,256,1,5000](NHWC)"；
             用 --dup-h 把 H 变成 2 后，又栽在它自己生成的 tile/concat 子图上。
    => 声码器这条路也被 EP 的内部 pass 挡住了，不是模型本身的问题。
"""
import argparse
import os
import sys
import time

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F

ROOT = "/home/radxa/GPT-SoVITS-v5-20261005/GPT-SoVITS-v2pro-20261006"
sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.join(ROOT, "GPT_SoVITS"))
from GPT_SoVITS.module.models import Generator  # noqa: E402


class Conv1d2D(nn.Module):
    def __init__(self, src: nn.Conv1d):
        super().__init__()
        self.weight = nn.Parameter(src.weight.detach().unsqueeze(2).clone())  # [O,I,1,k]
        self.bias = None if src.bias is None else nn.Parameter(src.bias.detach().clone())
        self.pad = (0, src.padding[0])
        self.dil = (1, src.dilation[0])

    def forward(self, x):
        return F.conv2d(x, self.weight, self.bias, padding=self.pad, dilation=self.dil)


class ConvT1d2D(nn.Module):
    def __init__(self, src: nn.ConvTranspose1d):
        super().__init__()
        self.weight = nn.Parameter(src.weight.detach().unsqueeze(2).clone())
        self.bias = None if src.bias is None else nn.Parameter(src.bias.detach().clone())
        self.stride = (1, src.stride[0])
        self.padding = (0, src.padding[0])
        self.outpad = (0, src.output_padding[0])

    def forward(self, x):
        return F.conv_transpose2d(x, self.weight, self.bias, stride=self.stride,
                                  padding=self.padding, output_padding=self.outpad)


class ResBlock1_2D(nn.Module):
    def __init__(self, src):
        super().__init__()
        self.c1 = nn.ModuleList([Conv1d2D(c) for c in src.convs1])
        self.c2 = nn.ModuleList([Conv1d2D(c) for c in src.convs2])

    def forward(self, x):
        for c1, c2 in zip(self.c1, self.c2):
            xt = F.leaky_relu(x, 0.1)
            xt = c1(xt)
            xt = F.leaky_relu(xt, 0.1)
            xt = c2(xt)
            x = xt + x
        return x


class Generator2D(nn.Module):
    def __init__(self, g: Generator, dup_h=False):
        super().__init__()
        self.dup_h = dup_h
        self.conv_pre = Conv1d2D(g.conv_pre)
        self.ups = nn.ModuleList([ConvT1d2D(u) for u in g.ups])
        self.resblocks = nn.ModuleList([ResBlock1_2D(b) for b in g.resblocks])
        self.conv_post = Conv1d2D(g.conv_post)
        self.num_kernels = g.num_kernels
        self.num_upsamples = g.num_upsamples

    def forward(self, x):  # x: [B, C, 1, T]
        if self.dup_h:
            x = torch.cat([x, x], dim=2)
        x = self.conv_pre(x)
        for i in range(self.num_upsamples):
            x = F.leaky_relu(x, 0.1)
            x = self.ups[i](x)
            xs = None
            for j in range(self.num_kernels):
                r = self.resblocks[i * self.num_kernels + j](x)
                xs = r if xs is None else xs + r
            x = xs / self.num_kernels
        x = torch.tanh(self.conv_post(F.leaky_relu(x)))
        return x[:, :, :1]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--frames", type=int, default=500, help="mel 帧数，50 帧/秒，500≈10s")
    ap.add_argument("--dup-h", action="store_true")
    ap.add_argument("--out", default="/tmp/vocoder2d.onnx")
    a = ap.parse_args()

    torch.set_grad_enabled(False)
    g = Generator(initial_channel=100, resblock="1",
                  resblock_kernel_sizes=[3, 7, 11],
                  resblock_dilation_sizes=[[1, 3, 5], [1, 3, 5], [1, 3, 5]],
                  upsample_rates=[10, 6, 2, 2, 2],
                  upsample_initial_channel=512,
                  upsample_kernel_sizes=[20, 12, 4, 4, 4],
                  gin_channels=0, is_bias=True)
    g.remove_weight_norm()
    g.load_state_dict(torch.load(
        f"{ROOT}/GPT_SoVITS/pretrained_models/gsv-v5-pretrained/vocoder.pth",
        map_location="cpu", weights_only=False))
    g.eval()

    g2 = Generator2D(g, dup_h=a.dup_h).eval()
    mel = torch.randn(1, 100, a.frames)
    ref = g(mel)
    x4 = mel.unsqueeze(2)
    out = g2(x4)
    print(f"torch 1D vs 2D maxdiff = {(ref - out.squeeze(2)).abs().max().item():.2e}  "
          f"out={tuple(out.shape)}")
    torch.onnx.export(g2, (x4,), a.out, input_names=["mel"], output_names=["wav"],
                      opset_version=17, do_constant_folding=True)
    print(f"exported {a.out} ({os.path.getsize(a.out) // 1024 // 1024} MB)")

    import onnxruntime as ort
    so = ort.SessionOptions()
    so.log_severity_level = 2
    so.graph_optimization_level = ort.GraphOptimizationLevel.ORT_DISABLE_ALL
    for prov in (["CPUExecutionProvider"], ["ZhouyiExecutionProvider"]):
        try:
            t0 = time.time()
            s = ort.InferenceSession(a.out, so, providers=prov)
            bt = time.time() - t0
            o = s.run(None, {"mel": x4.numpy()})[0]
            err = np.abs(o.squeeze() - ref.numpy().squeeze()).max()
            t = time.perf_counter()
            for _ in range(3):
                s.run(None, {"mel": x4.numpy()})
            dt = (time.perf_counter() - t) / 3
            print(f"{prov[0]:24s} build={bt:5.1f}s infer={dt*1e3:7.0f}ms maxerr={err:.2e}")
        except Exception as e:
            print(f"{prov[0]:24s} FAIL {str(e).splitlines()[-1][:160]}")


if __name__ == "__main__":
    main()
