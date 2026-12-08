#!/usr/bin/env python3
"""GPT-SoVITS v5dev 推理分段计时（GPU 或 CPU），用于和 NPU 对比。

用法（必须用整合包自己的 venv，脚本只读不写）:
    cd /home/radxa/GPT-SoVITS-v5-20261005
    ./venv/bin/python /home/radxa/npu-tts/timing_pipeline.py cuda
    ./venv/bin/python /home/radxa/npu-tts/timing_pipeline.py cpu

输出示例（2.44 秒音频，TITAN V）:
    LOAD 6.0s
    bert 0.10s | sovits_enc 0.21s | cfm 3.58s | vocoder 0.05s | total 9.25s
    => GPT 自回归约 5.3s

注意：GPT 的 infer_panel 是实例属性（加载模型时绑定的 bound method），
      monkeypatch 类方法不一定生效，所以这里用“总时间 - 其它分段”倒推。
"""
import functools
import os
import sys
import time

ROOT = "/home/radxa/GPT-SoVITS-v5-20261005/GPT-SoVITS-v2pro-20261006"
os.chdir(ROOT)
sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.join(ROOT, "GPT_SoVITS"))

import soundfile as sf  # noqa: E402
from GPT_SoVITS.TTS_infer_pack.TTS import TTS, TTS_Config  # noqa: E402

dev = sys.argv[1] if len(sys.argv) > 1 else "cuda"
half = (dev == "cuda")

cfg = TTS_Config({"custom": {
    "device": dev, "is_half": half, "version": "v5dev",
    "t2s_weights_path": "GPT_weights_v5dev/keqing-e15.ckpt",
    "vits_weights_path": "SoVITS_weights_v5dev/keqing_e8_s816_l32.pth",
    "bert_base_path": "GPT_SoVITS/pretrained_models/chinese-roberta-wwm-ext-large",
    "cnhuhbert_base_path": "GPT_SoVITS/pretrained_models/chinese-hubert-base",
}})

t0 = time.time()
tts = TTS(cfg)
print(f"LOAD {time.time() - t0:.2f}s", flush=True)

TIMES = {}


def wrap(obj, name, label):
    orig = getattr(obj, name)

    @functools.wraps(orig)
    def f(*a, **k):
        t = time.perf_counter()
        r = orig(*a, **k)
        TIMES[label] = TIMES.get(label, 0) + time.perf_counter() - t
        return r

    setattr(obj, name, f)


wrap(tts.text_preprocessor, "segment_and_extract_feature_for_text", "bert")
if hasattr(tts.vits_model, "decode_encp"):
    wrap(tts.vits_model, "decode_encp", "sovits_enc")
if getattr(tts.vits_model, "cfm", None) is not None:
    wrap(tts.vits_model.cfm, "inference", "cfm")
if tts.vocoder is not None:
    wrap(tts.vocoder, "forward", "vocoder")

inputs = {
    "text": "你好，这里是猎户座六号。", "text_lang": "zh",
    "ref_audio_path": "refs/keqing_ref.wav",
    "prompt_text": "在其位，谋其政，这些只是我的分内事而已。", "prompt_lang": "zh",
    "top_k": 15, "top_p": 1, "temperature": 1, "text_split_method": "cut5",
    "batch_size": 1, "speed_factor": 1.0, "fragment_interval": 0.3,
    "seed": 42, "parallel_infer": False, "repetition_penalty": 1.35,
    "sample_steps": 32, "streaming_mode": False,
}

t = time.time()
sr = audio = None
for _sr, _a in tts.run(inputs):
    sr, audio = _sr, _a
total = time.time() - t

parts = " | ".join(f"{k} {v:.2f}s" for k, v in TIMES.items())
other = total - sum(TIMES.values())
print(f"{parts} | total {total:.2f}s")
print(f"=> GPT 自回归（含文本前端之外的其它开销）约 {other:.2f}s，音频 {len(audio)/sr:.2f}s @ {sr}Hz")
sf.write(f"/home/radxa/GPT-SoVITS-v5-20261005/output/timing_{dev}.wav", audio, sr)
