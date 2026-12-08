# NPU 补记：`.cix` 预编译这条路是通的（2026-11-05 深夜实测）

> ⛔ **本文件是历史记录（2026-11-06 起）。**
> 本机的 NPU 已按 Radxa 官方 FAQ 关闭（`rmmod aipu` + `/etc/modprobe.d/blacklist-aipu.conf`），
> 相关模型、虚拟环境、服务、监控命令（`npu-top`）已全部删除。
> `.cix` 路线的结论仍然有效，但**要重新启用需要重新下载模型与 `.cix`**，日常转写请用 GPU 上的 Paraformer。

> 这份补记**修正** `NPU.MD` 的结论。NPU.MD 试的是 **ONNX → onnxruntime_zhouyi EP** 这条路，
> 那条确实废（rank-3 MatMul 崩、每算子 0.4 ms 开销、20 GFLOPS 封顶）。
>
> 但板子还自带另一条路：**CIX 预编译好的 `.cix` 模型 + `libnoe` 运行时**。
> 之前没跑起来，只是缺一个库的符号链接。补上之后：**YOLOv8n 640×640 跑 14.4 ms / 69.6 FPS**。

---

## 1. 为什么之前跑不动：一个缺的符号链接

`libnoe.so` 运行时 `dlopen()` 的是 **`libaipudrv.so`**（ArmChina AIPU UMD 的经典库名），
但 CIX 打包时只提供了 `libaipu_driver.so`（在 `cix-npu-onnxruntime` 包里），名字对不上：

```
aipu_adapter.cpp ERROR:152 - load_aipu_library: Failed to load backend:
libaipudrv.so: cannot open shared object file: No such file or directory
noe_api.cpp ERROR:184 - noe_init_context: Failed to initialize adapter
```

两个库导出的 `aipu_*` 符号完全一致（45 个），做个别名即可：

```bash
sudo ln -sf /usr/share/cix/lib/onnxruntime/libaipu_driver.so /usr/local/lib/libaipudrv.so
export AIPU_LIB_PATH=/usr/local/lib/libaipudrv.so     # 注意：它要的是「文件路径」，不是目录
export LD_LIBRARY_PATH=/usr/share/cix/lib
```

> `AIPU_LIB_PATH` 指向目录会报 `cannot read file data: Is a directory`——必须给文件名。

## 2. Python API 的三个坑

`import libnoe` → `libnoe.NPU()` 类，方法就是 C 接口的直译。实测踩到的：

| 坑 | 现象 | 正确做法 |
|---|---|---|
| `noe_create_job(gid)` 不传 cfg | 进程直接死（SIGSEGV） | 必须传 `libnoe.noe_create_job_cfg_t()` |
| 退出时不 deinit | `pure virtual method called` / `terminate` | 结尾显式 `npu.noe_deinit_context()` |
| 输入怎么给 | — | `noe_load_tensor(job, 0, numpy数组)` 直接收 ndarray |

## 3. 实测数据（本机，2026-11-05 23:3x）

```bash
LD_LIBRARY_PATH=/usr/share/cix/lib python3 NPU/cix_demo.py /tmp/yolov8n.cix 100
```

| 模型 | 输入/输出 | 延迟 | 吞吐 | NPU 中断/次 |
|---|---|---|---|---|
| **YOLOv8n** 640×640 | 1.23 MB → 1.41 MB | **14.4 ms** | **69.6 FPS** | 265 |
| **Real-ESRGAN** 224×224→448×448 | 150 KB → 2.4 MB | 1880 ms | 0.5 FPS | 3165 |

- 频率全程 **1.20 GHz** 满频，`aipu` 中断次数随推理线性增长 → **确认走的是硬件，不是 CPU 回退**
- YOLOv8n ≈ 8.7 GFLOP / 14.4 ms ≈ **≈600 GFLOPS 量级**
- 对比：同一条 ORT EP，24 层 GPT 一步只有 4.4 GFLOPS —— **差了两个数量级，问题在 EP 不在硬件**

## 4. 官方模型库：76 个现成 `.cix`

`modelscope.cn/models/cix/ai_model_hub_25_Q3`，覆盖：

| 类别 | 代表模型 |
|---|---|
| 目标检测 | YOLOv8n/l、YOLOv12n/m、YOLOX s/m/l、SSD300、RetinaNet、yolov8l-worldv2 |
| 分割 | SAM2 hiera-tiny、YOLOv8-seg、DeepLabv3(+)、BiSeNet、FCN、人像分割 |
| OCR | **PP-OCRv4**（det 72.9 MB + cls 0.8 MB + rec 20 MB） |
| 语音识别 | **Whisper** tiny/small/medium（中英多语） |
| 超分 | Real-ESRGAN、VDSR、super_resolution |
| 分类 | ResNet50/101、MobileNetV2、VGG16、ViT-B/16、Inception-v3 |
| 检索/多模态 | CLIP（visual+txt）、中文 CLIP、SigLIP、BGE-small-zh |
| 其它 | 人脸检测/识别、姿态（HRNet/OpenPose/yolov8s-pose）、深度估计（MiDaS/DepthAnythingV2）、车道线、BEV、图像增强 |

## 5. 结论怎么改

| 说法 | 修正后 |
|---|---|
| ~~NPU 跑不动，别再试~~ | **`.cix` 路线可用**：检测类 70 FPS，OCR/Whisper 有官方模型 |
| ~~实测算力 5~20 GFLOPS~~ | ORT EP 的账；`.cix` 路线实测 **≈600 GFLOPS** 量级 |
| TTS 放 NPU | **仍然不要**——不是算力问题，是没有 `.cix` 模型，而且自编 transformer 会踩 rank-3/Conv1d 的坑 |
| LLM 放 NPU | 仍不推荐；板子另有 `cix-llama-cpp`（`llama-cli-vulkan` 走 GPU）和 MNN 的 `libllm`/`libdiffusion` |

**一句话**：这个 NPU 适合「**离线、固定 shape、CNN 类**」的活——摄像头目标检测、批量 OCR、
语音转写、照片超分、图像检索；不适合「**逐 token / 动态 shape / attention 重**」的活。

## 6. 怎么监控 NPU 实时占用

**先说结论：这颗 NPU 没有暴露标准的 busy/utilization 计数器。** 实测排查过：

| 接口 | 有没有 | 说明 |
|---|---|---|
| `/sys/class/devfreq/CIXH4000:00/load` | ❌ | 该文件不存在（别的 SoC 有这个） |
| devfreq 频率 | ⚠️ 无用 | governor=**userspace**，频率被钉死在 1.2 GHz，空闲也是 1.2 |
| `/sys/kernel/debug/aipu*` | ❌ | debugfs 没挂出 AIPU 节点 |
| `/proc/cix_sky1/` | ⚠️ | 只有 `auto_clock_gating`，无占用信息 |
| `perf` / PMU | ❌ | AIPU 不在 CPU PMU 体系里 |
| **`/proc/interrupts` 的 `aipu` 行** | ✅ | **唯一可靠的实时活动指标** |

所以用**中断率**当占用率。已封装成 `npu-top`：

```bash
npu-top                 # 实时刷新（1 秒）
npu-top -i 0.5          # 0.5 秒
npu-top --ps            # 谁在占用 /dev/aipu
npu-top --once          # 采样一次，机器可读：irq_per_sec=… freq_ghz=…
npu-top --log npu.csv   # 追加 CSV，方便画利用率曲线
npu-top --reset-peak    # 清空峰值标定
```

实测效果（跑 YOLOv8n 时）：

```
00:06:20      18547 irq/s  1.20 GHz  [████████████████████] 100.0%  忙碌
00:06:23      18236 irq/s  1.20 GHz  [████████████████████]  97.9%  忙碌
（停止后）
00:05:18          0 irq/s  1.20 GHz  [····················]   0.0%  空闲
```

标定依据：YOLOv8n 每次推理 **265 次中断**、14.4 ms 一次 → 满负荷约 **1.85 万 irq/s**。
峰值会存到 `~/.cache/npu-top/peak`，之后百分比就有稳定基准。

> ⚠️ 百分比是**相对本机实测峰值**的，不是厂商定义的 SM 利用率。换更重的模型（比如
> Real-ESRGAN，3165 次中断/帧）中断率会更高，`npu-top` 会自动抬高峰值基准。
> 要精确到「每个算子占多少周期」，只能用 `libnoe` 的 profile dump
> （`NOE_JOB_CONFIG_TYPE_DUMP_PROFILE`），那是事后分析不是实时监控。

脚本：`~/.local/bin/npu-top`（纯 Python，无依赖，读 `/proc/interrupts`）。

## 7. 相关文件

| 路径 | 说明 |
|---|---|
| `NPU/cix_demo.py` | 加载任意 `.cix`、跑基准、打印中断计数 |
| `/usr/local/lib/libaipudrv.so` | 本次补的符号链接（指向 `libaipu_driver.so`） |
| `/usr/share/cix/include/npu/cix_noe_standard_api.h` | 完整 C API 头文件 |
| `/usr/share/cix/lib/libnoe.so` | `libnoe` 运行时 |
| `~/.cache/modelscope` | 下载的 `.cix` 模型默认落这里 |
