# Orion O6 NPU 折腾全记录（GPT-SoVITS / FunASR）

> ✅ **2026-11-29 现状更新：NPU 已重新启用。**
> 2026-11-15 机主要求重开：改 dkms 源码把 iova 限到 2 GB 后重编 `aipu.ko`，删黑名单、开机自加载；
> `npu-top` 与监控已恢复；**2026-11-29 起用于 Live2D 桌宠人脸检测**（`centerface.cix`，7.3 ms/帧）。
> 下面 11-06 的「已关闭」记录只作历史；ONNX 路线仍不可用，**`.cix` + libnoe 可用**。
> 现状口径以 `~/刻鱼鱼/Agent必读-这是ARM机器.md` §3.7 为准。
>
> ⛔ **（历史）本文件记录的是 2026-11-06 关闭时期的结论：**
> 本机的 NPU 曾按 Radxa 官方 FAQ 关闭（`rmmod aipu` + `/etc/modprobe.d/blacklist-aipu.conf`），
> 相关模型、虚拟环境、服务、监控命令（`npu-top`）曾全部删除。
> `.cix` 路线的结论仍然有效，日常转写请用 GPU 上的 Paraformer。

> 机器：Radxa Orion O6（CIX CD8180 / Sky1，kernel 6.6.89-6-sky1，12× Cortex-A720，LPDDR5 100GB/s）
> 目标：把本机的 GPT-SoVITS v5dev 和 FunASR 放到 NPU 上推理
> 日期：2026-11-04 ~ 11-05
> 结论：**NPU 硬件正常，但公开软件栈（onnxruntime_zhouyi EP / cixbuild）用不动它。
> 这套 TTS 和 FunASR 都不适合放 NPU，继续用 GPU / CPU。整合包没动。**
> 配套脚本：`/home/radxa/npu-tts/`（probe_ops / bench_matmul / bench_transformer_step / export_vocoder2d / timing_pipeline / npu_smoke）

---

## 0. TL;DR

| 项目 | 结果 |
|---|---|
| NPU 是否可用 | ✅ `/dev/aipu` 正常，1.2GHz 满频，中断计数随推理增长 |
| NPU 实测算力 | **5~20 GFLOPS**（batch 1 → 256），标称 45/60 TOPS，差 **3000 倍** |
| GPT-SoVITS v5dev | ❌ 跑不动：瓶颈 CFM DiT 约 **25 TFLOP/次**，NPU 要 20 分钟+，GPU 3.6 秒 |
| 声码器单独搬 NPU | ❌ 2D 改写数值正确，但 EP 编译崩（layout pass bug） |
| FunASR Paraformer | ❌ 不划算：CPU 已 0.73 秒，NPU 估算要 1.5 秒+，算子还卡 |
| 能跑的 | CIX 模型库预编译 `.cix`（YOLO/CLIP/Whisper/OCR/SAM2/超分），或大 batch CNN |

---

## 1. 机器与软件栈

```bash
uname -a
# Linux RadxaOrionO6 6.6.89-6-sky1 #6 SMP PREEMPT ... aarch64 GNU/Linux

lscpu | grep "Model name"
# Model name: Cortex-A720   （12 核）
```

| 项目 | 值 |
|---|---|
| SoC | CIX CD8180（Sky1），12× Cortex-A720@2.6GHz，Arm Immortalis-G720（cixgpu 驱动） |
| NPU | Arm China **Zhouyi Z3**（target `X2_1204MP3` / `Z3_1204`，3 core × 4 TEC） |
| 驱动 | `aipu` 内核模块（builtin），`/dev/aipu`，`/sys/class/devfreq/CIXH4000:00` = 1.2GHz |
| 用户态 | `/usr/share/cix/lib/onnxruntime/`（`libaipu_runtime.so`、`libaiputoolchain.so` …） |
| Python | `ZhouyiOperators-x2 25.9.19`、`onnxruntime_zhouyi-1.22.0`（`/usr/share/cix/pypi/`，cp311） |
| 其它 | `libnoe.so`（NOE C API，跑预编译 `.cix`）、`llama-cli` |
| 显存/GPU | NVIDIA TITAN V（CUDA 12.6，torch 2.6.0 自编译 sm_70） |

检查 NPU 设备：

```bash
ls /dev/aipu
cat /sys/class/devfreq/CIXH4000:00/cur_freq      # 1200000000
grep aipu /proc/interrupts                        # 有一行 aipu 中断
```

---

## 2. 环境隔离（没有动整合包）

整合包 venv：`/home/radxa/GPT-SoVITS-v5-20261005/venv`（torch 2.6.0 + CUDA，日常在用）。
NPU 的东西全部装在**新环境** `/home/radxa/npu-env`，用 `.pth` 只读复用整合包的 torch：

```bash
python3 -m venv /home/radxa/npu-env
SP=/home/radxa/npu-env/lib/python3.11/site-packages
echo "/home/radxa/GPT-SoVITS-v5-20261005/venv/lib/python3.11/site-packages" > "$SP/zz_shared_gptsovits.pth"

# 验证：torch 来自整合包，但 numpy/onnx/ort 来自 npu-env
/home/radxa/npu-env/bin/python -c "import torch; print(torch.__version__, torch.__file__)"
# 2.6.0 /home/radxa/GPT-SoVITS-v5-20261005/venv/lib/python3.11/site-packages/torch/__init__.py
```

装依赖（pypi 太慢，直接从 pip 缓存里的 wheel 装，`--no-deps`）：

```bash
# 从 ~/.cache/pip/http-v2 里挖出之前下载过的 wheel
cp <cache>/1a8fd8e6...body /tmp/wheels/onnx-1.23.2-cp311-cp311-linux_aarch64.whl
cp <cache>/836b5253...body /tmp/wheels/onnxsim-0.8.1-cp311-cp311-linux_aarch64.whl
cp <cache>/f82e31ed...body /tmp/wheels/protobuf-7.36.2-cp311-cp311-linux_aarch64.whl
cp <cache>/60738238...body /tmp/wheels/ml_dtypes-0.6.0-cp311-cp311-linux_aarch64.whl

/home/radxa/npu-env/bin/pip install --no-deps \
  /tmp/wheels/onnx-1.23.2-cp311-cp311-linux_aarch64.whl \
  /tmp/wheels/protobuf-7.36.2-cp311-cp311-linux_aarch64.whl \
  /tmp/wheels/ml_dtypes-0.6.0-cp311-cp311-linux_aarch64.whl \
  /tmp/wheels/onnxsim-0.8.1-cp311-cp311-linux_aarch64.whl \
  /usr/share/cix/pypi/onnxruntime_zhouyi-1.22.0-cp311-cp311-linux_aarch64.whl
```

关键环境变量（不设会报 `Cannot find layerlib under path: ./operator`）：

```bash
export OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/
```

**整合包还原**（中途装过 onnx，已卸掉）：

```bash
cd /home/radxa/GPT-SoVITS-v5-20261005
./venv/bin/pip uninstall -y onnx onnxsim ml_dtypes
./venv/bin/pip install numpy==1.26.4
./venv/bin/python -c "import numpy,torch;print(numpy.__version__,torch.__version__,torch.cuda.is_available())"
# 1.26.4 2.6.0 True
```

---

## 3. 操作步骤

### Step 1：证明 NPU 真的在算（`npu_smoke.py`）

```bash
cd /home/radxa/npu-tts
OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/ /home/radxa/npu-env/bin/python npu_smoke.py
```

输出：

```
provider: ['ZhouyiExecutionProvider', 'CPUExecutionProvider']
MatMul [1,256]x[256,256]: maxerr=1.14e-03  0.21 ms/次
aipu 中断计数 4776 -> 4818（增加说明真的走了 NPU）
```

> 第一次跑 sigmoid 时中断计数从 0 涨到 1（CPU7 上），确认走了硬件而不是 CPU 回退。

### Step 2：算子支持矩阵（`probe_ops.py`）

```bash
OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/ /home/radxa/npu-env/bin/python probe_ops.py --all
```

实测结果：

| 算子 | 结果 | 备注 |
|---|---|---|
| Sigmoid / Tanh / Relu / Mul / Add / Sub / Div / Sqrt | ✅ | 误差 ~1e-3 |
| Softmax / Reshape / Transpose / Squeeze / Split / Concat / Slice / Cast / ReduceMean / Erf | ✅ | |
| MatMul **rank-2** | ✅ | 误差 ~1e-3 |
| **MatMul rank-3/4** | 💥 | matmul checker 直接 segfault（attention 全是这种） |
| Gemm | ✅ | 必须 `ORT_DISABLE_ALL` |
| LayerNormalization | ✅ | 必须 `ORT_DISABLE_ALL`，拆成 ReduceMean 也行 |
| Conv2d / ConvTranspose2d | ✅ | 单独测都能跑 |
| **Conv1d** | ❌💥 | `transpose.cpp: perm size cannot match input shape: [1,3,8], perm: [0,2,3,1]`，然后 segfault |
| 标量广播算子链 | 💥 | `0.5*x*(1+erf(x))` 这种 GELU 写法会崩（单独 Erf 正常） |
| Gather | ⚠️ | 能跑但结果不对（误差 2.3），别用 |
| 混入多个不支持节点 | 💥 | Compile 阶段 segfault（exit 11） |

两条必须遵守的规则：

```python
import onnxruntime as ort
so = ort.SessionOptions()
so.log_severity_level = 3
# 关键：不关优化，ORT 会把 MatMul+Add 融成不支持的形态，96 节点只认 48 个，切成 48 个 partition
so.graph_optimization_level = ort.GraphOptimizationLevel.ORT_DISABLE_ALL
sess = ort.InferenceSession(model_or_path, so, providers=["ZhouyiExecutionProvider"])
```

### Step 3：性能基准

#### 3.1 单算子 MatMul（`bench_matmul.py`）

| shape | NPU | CPU（12 核） |
|---|---|---|
| 1×512×512 | 0.31 ms / 1.7 GFLOPS | 0.05 ms / 11.6 GFLOPS |
| 1×512×4096 | 1.37 ms / 3.1 | 0.11 ms / 38.5 |
| 1×1024×8192 | 3.60 ms / 4.7 | 4.19 ms / 4.0 |
| 512×512×2048 | 69.1 ms / 15.5 | 27.7 ms / 38.8 |
| 1024×1024×1024 | 109.9 ms / **19.5** | 44.5 ms / 48.3 |

结论：NPU 单算子固定开销 **0.3~0.4 ms**，峰值 ~20 GFLOPS，批量大时仍慢于 CPU。

#### 3.2 batch 放大（同一块 2048×2048 权重）

| batch | NPU | CPU |
|---|---|---|
| 1 | 1.6 ms / 5.2 GFLOPS | 0.1 ms |
| 16 | 9.1 ms / 14.8 | — |
| 64 | 28.6 ms / 18.8 | 7.4 ms / 72.1 GFLOPS |
| 256 | 110.7 ms / **19.4** | — |

=> batch 加到 256 也才 19.4 GFLOPS（0.03% 峰值），说明瓶颈是 **EP/驱动的调度效率**，不只是 batch 小。

#### 3.3 24 层 GPT 一步（`bench_transformer_step.py`，96 个 rank-2 MatMul）

| Provider | 时间 | 备注 |
|---|---|---|
| NPU（关优化） | **39.8 ms/step**（4.4 GFLOPS） | 1 个 partition，144/144 节点 |
| NPU（默认优化） | 56.6 ms/step | MatMul+Add 融成 Gemm 后只认 48/96 个节点，切成 48 个 partition |
| CPU | ~60 ms/step | |

#### 3.4 大卷积（8 层 64×128×128 k3）

```
[E] [IRChecker] [Cast_Checker_Plugin] ... Invalid shape: [1,128,128,64](NHWC), expected: [1,64,128,128](NHWC)
[E] [optimizer.cpp: 132] output tensor activation/RELU_6 is not in graph
onnxruntime.capi.onnxruntime_pybind11_state.Fail: Compile Session compile failed!
```

=> 连普通 CNN 都会踩到 EP 自己的 layout pass bug（不是模型问题）。

### Step 4：真实 TTS 链路拆分计时（`timing_pipeline.py`）

```bash
cd /home/radxa/GPT-SoVITS-v5-20261005
./venv/bin/python /home/radxa/npu-tts/timing_pipeline.py cuda
```

2.44 秒音频的分段耗时：

| 组件 | GPU（TITAN V fp16） | CPU（12 核） |
|---|---|---|
| BERT + 文本前端 | 0.10 s | ~0.3 s |
| GPT (t2s) 自回归 | ~5.3 s（53 token，~87 ms/token） | **15.1 s**（285 ms/token） |
| SoVITS encode (`decode_encp`) | 0.21 s | 2.7 s |
| **CFM DiT（32 步 × CFG2）** | **3.58 s** | **>16 分钟**（实测跑到 16 分钟没结束，中止） |
| HiFiGAN 声码器（48kHz） | 0.05 s | 3.5 s（T=500 帧） |
| **合计** | **9.25 s** | **>17 分钟** |

> CFM DiT：22 层 × dim 1024 × ~700 帧 × 32 步 × 2(CFG) ≈ **25 TFLOP/次**。
> 按 NPU 20 GFLOPS 算 = 1250 秒；就算按 77 GFLOPS 也要 325 秒；GPU 只要 3.58 秒。

### Step 5：只把声码器搬 NPU（`export_vocoder2d.py`）

思路：HiFiGAN 是纯卷积，把 `Conv1d/ConvTranspose1d` 等价改写成 `Conv2d/ConvTranspose2d`（H=1，W=T）。

```bash
OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/ \
  /home/radxa/npu-env/bin/python export_vocoder2d.py --frames 500
```

结果：

```
torch 1D vs 2D maxdiff = 0.00e+00  out=(1, 1, 1, 240000)
exported /tmp/vocoder2d.onnx (55 MB)
CPUExecutionProvider     build=  0.1s infer=   3544ms maxerr=2e-05
ZhouyiExecutionProvider  FAIL ... Compile Session compile failed!
```

EP 报错（layout 优化 pass 把 H=1 当 NHWC 转错）：

```
[Cast_Checker_Plugin] Invalid shape: [1,1,5000,256](NHWC), expected: [1,256,1,5000](NHWC)
```

用 `--dup-h`（H 变 2）绕开后又栽在它自己生成的子图上：

```
[subgraphop.cpp: 736] Unsupport node type: Concat  name:concat/tile/2 in subgraph ...
```

=> 声码器这条路也被 EP 内部 pass 挡住了。

### Step 6：FunASR（Paraformer-large）

```bash
cd /home/radxa/GPT-SoVITS-v5-20261005/GPT-SoVITS-v2pro-20261006
../venv/bin/python - <<'PY'
import time
from funasr import AutoModel
m = AutoModel(model="tools/asr/models/speech_paraformer-large_asr_nat-zh-cn-16k-common-vocab8404-pytorch",
              device="cpu", disable_update=True, disable_pbar=True)
print("params", sum(p.numel() for p in m.model.parameters())/1e6, "M")
t=time.time(); r=m.generate(input="output/keqing_demo.wav", batch_size_s=60)
print(f"{time.time()-t:.2f}s ->", r[0]["text"])
PY
```

输出：

```
params 220M
0.73s -> 你好我是克勤璃月七心中的玉恒星很高兴见到你今天也一起加油吧
```

模型结构（`config.yaml`）：encoder **50 层** SANM，d512 / ff2048 / 4 head；decoder 16 层；非自回归。
一次 5~6 秒音频约 **25~30 GFLOP**。

分析：

- CPU 实测 **0.73 秒**；
- NPU 按 20 GFLOPS 算要 **1.5 秒**（更慢），按最好 77 GFLOPS 也要 0.4 秒（勉强持平）；
- 还要面对 rank-3 MatMul（50 层 attention）、Conv1d（前端 conv subsampling / FSMN memory）、静态 shape 三个坑；
- 没有预编译 `.cix`，`cixbuild` 又编不了 transformer。

=> **FunASR 放 NPU 是负优化，不建议。**

### Step 7：清理

- 整合包 venv：numpy 1.26.4、torch 2.6.0、CUDA 可用、onnx 已卸（恢复原状）。
- `/home/radxa/npu-env` 保留（302MB），想删直接 `rm -rf /home/radxa/npu-env`。
- 唯一遗留：`GPT-SoVITS-v5-20261005/output/timing_cuda.wav`（测试音频，可删）。
- 交付脚本在 `/home/radxa/npu-tts/`。

---

## 4. 为什么 60 TOPS 只跑出 20 GFLOPS

官方页面写的是 “AI — Up to 45 TOPS Combined (NPU + CPU + GPU)”，INT4/INT8/INT16/FP16/TF32。

| 口径 | 实测 | 对比 60 TOPS |
|---|---|---|
| ORT EP，batch=1（TTS 的真实形态） | 5.2 GFLOPS | ~11500× |
| ORT EP，batch=256 | 19.4 GFLOPS | ~3100× |
| CIX 自己预编译 CLIP ViT-B/32（15 ms / 1.2 GFLOP） | ~77 GFLOPS | ~780× |
| 12 核 CPU（batch=64） | 72 GFLOPS | — |

四个原因：

1. **TTS 是 batch=1 串行负载**：GPT 一次一个 token，DiT 一步一个时间步（32 步 × 2 CFG 串行），
   每次前向只有 0.2~0.4 GFLOP，每个权重只用一次。算术强度 ≈ 1 MAC/byte，性能上限由带宽决定：
   100 GB/s × 1 MAC/byte = **0.2 TOPS**。60 TOPS 里 59.8 TOPS 在这种形态下本来就用不上。
2. **每算子 0.3~0.4 ms 固定开销**：24 层 GPT 一步 96 个算子 → 39.8 ms，即 0.41 ms/算子，时间几乎全在调度。
3. **ORT EP 没吃满硬件**：batch 256 也只有 19.4 GFLOPS（0.03% 峰值），说明没把 3 core × 4 TEC 并行起来，
   每次 run 还要重搬权重（batch=1 等效带宽 ~2.5 GB/s，是 100 GB/s 的 2.5%）。
4. **峰值前提一条都不满足**：INT8、全部 core、大 tile、权重常驻、batch 大、无 host 同步；
   而且 45 TOPS 还是 NPU+CPU+GPU 合并口径。

反过来说：**如果真能用到 60 TOPS 的 10%（6 TFLOPS），DiT 的 25 TFLOP 只要 4 秒，能和 TITAN V 打平。
所以卡住的不是硬件，是公开软件栈。**

---

## 5. 这个 NPU 能跑什么

### ✅ 适合

| 类别 | 具体 | 怎么跑 |
|---|---|---|
| 模型库预编译模型 | YOLOv8、ResNet/MobileNet、CLIP（文本/视觉）、Whisper、PP-OCRv4、SAM2、Real-ESRGAN、VSR | `libnoe` 加载 `.cix`，实测 CLIP/YOLO 约 15 ms |
| 自编 CNN | 分类/检测/分割/超分，静态输入 | 需要 x86 上的 `cixbuild` + int8 校准数据（本机没有） |
| 大 batch 矩阵乘 | batch ≥ 64 的 MatMul/GEMM | ORT EP，19 GFLOPS 封顶 |
| 单个大算子 | Sigmoid/Softmax/LayerNorm/Conv2d/ConvTranspose2d | 单算子可用，每算子 0.3~0.4 ms 开销 |

### ❌ 不适合

- LLM / TTS 逐 token 解码（batch=1，被调度开销吃死）
- attention 重的 transformer（rank-3 MatMul 直接崩）
- Conv1d / 一维卷积（音频前端、声码器、HuBERT）
- 实时低延迟小模型、动态 shape

### 判断标准

三个条件都满足才值得搬 NPU：
1. 批量够大（batch × 序列 ≥ 64）；
2. 算子干净（Conv2d / rank-2 MatMul，没有 Conv1d / rank-3 / 标量广播链）；
3. 单次推理算力 ≥ 几 GFLOP。

### 对这台机器的实际建议

- TTS 继续用 TITAN V；ASR 继续用 CPU（0.73 秒够快）。
- NPU 拿去干“常驻、吞吐大”的活：摄像头 YOLO 检测、批量 OCR、CLIP 检索、Whisper。
- 模型库：`GIT_LFS_SKIP_SMUDGE=1 git clone https://www.modelscope.cn/cix/ai_model_hub_25_Q3.git`
  或直接下载单个 `.cix`：
  ```bash
  curl -sL -o yolov8n.cix \
    "https://modelscope.cn/models/cix/ai_model_hub_25_Q3/resolve/master/models/ComputeVision/Object_Detection/onnx_yolov8_n/yolov8n.cix"
  ```

---

## 6. 复现命令速查

```bash
export OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/
cd /home/radxa/npu-tts

/home/radxa/npu-env/bin/python npu_smoke.py               # NPU 冒烟 + 中断计数
/home/radxa/npu-env/bin/python probe_ops.py --all         # 算子支持矩阵
/home/radxa/npu-env/bin/python bench_matmul.py            # MatMul 吞吐 NPU vs CPU
/home/radxa/npu-env/bin/python bench_transformer_step.py  # 24 层一步
/home/radxa/npu-env/bin/python export_vocoder2d.py --frames 500   # 声码器 2D 化 + NPU 尝试

cd /home/radxa/GPT-SoVITS-v5-20261005
./venv/bin/python /home/radxa/npu-tts/timing_pipeline.py cuda     # 链路分段计时
./venv/bin/python /home/radxa/npu-tts/timing_pipeline.py cpu      # （很慢，>17 分钟）
```

---

## 7. 参考

- Radxa Orion O6 产品页（45 TOPS combined、LPDDR5 100GB/s）：<https://radxa.com/products/orion/o6/>
- CIX AI Model Hub 文档：<https://docs.radxa.com/en/orion/o6/app-development/artificial-intelligence/ai-hub>
- Radxa 论坛 `OPERATOR_PATH` 用法：<https://forum.radxa.com/t/missing-onnx-library-for-zhouyiexecutionprovider/26918>
- Orange Pi 6 Plus（同 CD8180）Zhouyi Z3 实测（EP 限制、cixbuild 对 transformer 失败）：
  <https://github.com/visorcraft/orange-pi-6-plus-npu/blob/main/INFERENCE.md>


---

## 附：2026-11-15 NPU 重新启用（内存限制 2 GB）

之前为省内存把 `aipu` 拉黑（省 3 GB），11-15 按机主要求重新启用，并把上限压到 **2048 MB**：

- 驱动 `aipu_mm_add_iova_region()` 写死 `iova_region_size = 0xc0000000`（3 GB）；
- 先改 `0x80000000`（2 GB），后又按机主要求改 **`0x40000000`（1 GB）** 并重编模块
  （源码在 `/var/lib/dkms/cix-drivers-dkms/0.2.2-1/source/npu/driver/`）；
- 实测加载增量 **+1 055 MB ≈ 1 GB**，dmesg `init MEMORY region done: iova [0x780000000, 0x7bfffffff]`，
  `/dev/aipu` 正常，`AIPU detected: zhouyi-v3`；
- 自加载：`/etc/modules-load.d/aipu.conf`；黑名单已删；
- 驱动源码备份：`/root/aipu_mm.c.orig-3gb`（3 GB）、`/root/aipu_mm.c.2gb`、`/root/aipu_mm.c.1gb`（当前）。
- **动态负载已验证**：打开 `/dev/aipu` 期间 `占用` 显示 **100%**，关闭后回落到 **0%**
  （验证方法：`python3 -c "import os,time; fd=os.open('/dev/aipu',os.O_RDWR); time.sleep(6)"` 同时在另一个窗口跑 `npu-top --once`）。

完整命令见 `../2026-11-06-变更记录.md` 第 31 节。


## 附二：npu-top 监控命令与桌面快捷方式（2026-11-15 恢复）

NPU 重新启用后，把监控命令和桌面入口也恢复：

| 项 | 路径 |
|---|---|
| 命令 | `/usr/local/bin/npu-top`（`--once` 单次、`--gov <governor>` 切换调频器） |
| 桌面图标 | `~/Desktop/NPU 监控.desktop` |
| 应用菜单 | `~/.local/share/applications/npu-top.desktop` |
| 内存区记录 | `/usr/local/libexec/npu-region-write` + `npu-region.service` → `/run/npu-region` |

**使用率柱状图 + 实时刷新（2026-11-15 追加）**：

- **刷新**：每秒一次（原 2 秒）；
- **画法**：进入**备用屏**（`\033[?1049h`）+ 隐藏光标，每帧把光标归位到左上角、**逐行原位覆盖**（`\033[K` 擦行尾、帧尾 `\033[J` 清余行），不再整屏清空 —— 和 `nvidia-smi` / `watch` 的观感一致，不会一行行往下刷；退出（Ctrl+C）恢复原屏幕；
- **使用率** = NPU 运行时间占比 —— 采样 `/sys/devices/platform/CIXH4000:00/power/runtime_active_time` 的**增量 / 采样间隔**（NPU 空闲时会 runtime-suspend，所以空闲恒为 0%，跑模型时才涨）；
- **历史**：最近 20 次采样的火花线（`.`=0% … `@`=90%+），像 CPU 使用率曲线那样滚动；
- **频率条**：当前频率在 400~1200 MHz 区间里的位置；
- **中断**：`/proc/interrupts` 里 `aipu` 每秒中断次数（任务越密越高）。

**窄窗口适配（2026-11-15 修正）**：初版每行写死、比 Konsole 默认窗口（约 54 列）宽，
超宽部分折行后与下一行叠在一起，看起来"柱状图和文字重叠"。现在：
- 按 `COLUMNS` / `tput cols` 取终端宽度，逐行按**视觉宽度**（CJK 记 2 格）截断；
- 频率条改成纯 ASCII `=`/`-`，宽度随窗口自适应（`bw = 宽 - 19`）；
- 标签按视觉宽度补齐对齐；GM 策略显示成「共享/对半/固定」。

显示内容（每 2 秒刷新）：

```
实时输出（约 60 列窗口）：

```
═══ NPU 22:25:32 ═══
占用 [--------------------] 0%
历史 ...
频率 1200 MHz  [############################]
范围 400 ~ 1200 MHz
状态 suspended (空闲)
中断 0 次/秒
内存 2.0 GB 上限
调速 userspace  切换 0 次
GM   固定
Ctrl+C 退出   每秒刷新
```

（旧版输出对照）旧版示例：

```
状态     已加载 (/dev/aipu)
型号     zhouyi-v3（CIX P1 NPU，30 TOPS）
内存区   2.00 GB (iova 预留，dma_alloc)
当前频率 1200 MHz   范围 400 ~ 1200 MHz
调频器   userspace（可 npu-top --gov simple_ondemand 切换）
可选频率 400/600/800/1200 MHz
频率   1200 MHz [====================]   ← 纯 ASCII 条，宽度自适应
范围   400 ~ 1200 MHz
调速   userspace
可选   400/600/800/1200MHz
切换   0 次
GM     固定
```

> 为什么要有 `npu-region.service`：普通用户读不了 `dmesg`（`kernel.dmesg_restrict=1`），
> 而内存区大小只出现在驱动的 `init MEMORY region done` 日志里；
> 这个 oneshot 服务在开机时把那行解析成字节数写进 `/run/npu-region`
> （当前值 2147483648 = 2 GB），npu-top 直接读文件。


---

## 附三：工具链暂不安装（2026-11-15 机主决定）

npu-top 做好了（动态负载 + 原位刷新），但**不装 CIX Compass 工具链**：

- 没有工具链就没有 NPU 任务，所以「占用」会一直显示 0%（空闲时驱动 runtime-suspend，读数真实）；
- 驱动、`/dev/aipu`、2 GB 内存上限、监控命令都已就绪，将来要跑模型时再装工具链即可；
- 装的时候注意：之前清理掉的 `~/npu-env`、`~/.cix` 等可参考 `cix-实测补记.md` 的记录重建。


---

## 附四：调频器切到 simple_ondemand（2026-11-15）

机主指定使用动态调频。做法：

- `devfreq/CIXH4000:00/governor` 写入 **`simple_ondemand`**（polling 50 ms）；
- **持久化**：把设置放进 aipu 的加载后钩子 `/usr/local/libexec/npu-region-write`
  （它同时写 `/run/npu-region` 和设 governor），这样
  ① 开机由 `npu-region.service` 触发、② 模块重载由 udev 规则 `90-npu-region.rules` 触发，两种路径都会生效。
- 验证：`rmmod aipu; modprobe aipu` 后 `governor=simple_ondemand`。

**实测注意**：NPU 空闲时驱动处于 runtime-suspend，devfreq 拿不到负载，`cur_freq` 仍显示 1200 MHz；
真正跑推理时才会看到频率变化。想临时切回固定：`npu-top --gov userspace`（重启/重载后仍会回到 simple_ondemand）。


---

## 附五：调频的最终结论与决定（2026-11-15）

**结论**：频率**读数**实时（`cur_freq` 与 debugfs 的真实 `npu_sysclk` 一致，实测 400/800/1200 都对得上），
但这版 aipu 驱动**不向 devfreq 上报负载**（`/sys/class/devfreq/CIXH4000:00/` 无 `load` 字段），
所以 `simple_ondemand` 不会真的调频：

```
trans_stat:  *1200000000 ... 90504 ms
Total transition : 0        ← 从未切换过
```

**机主决定（A）**：保持现状 —— 频率固定 1200 MHz，`simple_ondemand` 留着无害；
`npu-top` 在「调速」行标注「(驱动未上报负载，实际不调频)」，避免以后误以为在动态变频。

要降压降频时可手动固定：`npu-top --gov userspace` + 写 `devfreq/.../userspace/set_freq`（重载驱动后恢复 simple_ondemand）。
