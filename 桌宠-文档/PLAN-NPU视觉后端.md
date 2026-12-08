# NPU 视觉后端 · 实施计划（待评审）

> 📌 **已实现**。实现说明见下「实现记录」；文档索引 [docs/INDEX.md](docs/INDEX.md)。

> 版本：v0.2（2026-11-29）｜状态：**已实现**（NPU centerface 接入视觉，CPU 自动回退）
> 关联：`HANDOFF-桌宠实施方案.md` §4.5、§10
> 目标：给 `server/vision.py` 增加一个 **NPU（SCRFD）后端**，与现有 CPU（YuNet）后端可切换、可自动降级。

---

## 1. 目标与非目标

**要做的**

- 人脸检测可以跑在 NPU 上（SCRFD `.cix`，带 5 关键点），对外输出的信号格式**完全不变**。
- 通过 `config.json` 切换：`cpu` / `npu` / `auto`。
- NPU 进程崩了，主服务**不受影响**，自动退回 CPU，并尝试重启 worker。

**不做的**

- 不改动基于人脸的语义（yaw/pitch/smile/距离/存在感算法原样保留）。
- 不做手部关键点（C 组本来就不在范围）。
- 不动摄像头所有权（仍由主进程读 `/dev/video3`）。
- 不引入新的 Python 包到主 venv（NPU 依赖只在 worker 子进程里）。

---

## 2. 为什么要隔离子进程

| 事实 | 影响 |
|---|---|
| `libnoe` 是 C++ 库，官方文档也说退出时会 `pure virtual method called` | 异常会带崩整个进程 → 必须子进程隔离 |
| `libnoe` **非线程安全** | 单 worker、串行处理，不并发 |
| 首次 `load_graph` 约 40 ms，之后 4.2 ms | 进程常驻，不要每帧新起 |
| 崩溃后重启只要 ~50 ms | 重启代价可接受 |

**结论**：主进程（vision）负责抓帧 + 皮肤/运动分析；worker 只做人脸检测。

---

## 3. 架构

```
┌──────────────────── server 主进程（python） ────────────────────┐
│  CameraThread ──帧──► Tracker._process()                        │
│                          │                                      │
│                          ├─ 皮肤/运动分析（CPU，原样）            │
│                          └─ FaceBackend.detect(frame)           │
│                                   │                             │
│                     ┌─────────────┴─────────────┐               │
│                     │                           │               │
│               CpuBackend(YuNet)          NpuBackend(客户端)      │
│                     │                           │               │
└─────────────────────┼───────────────────────────┼───────────────┘
                      │                           │ Unix socket
                      │                    ┌──────▼──────────────┐
                      │                    │ npu_worker.py        │
                      │                    │  libnoe + scrfd.cix  │
                      │                    │  （独立进程，崩了重启）│
                      │                    └──────────────────────┘
```

**帧怎么传**：Unix domain socket，**裸 BGR 字节**（1280×720×3 = 2.7 MB/帧）。
不压缩：JPEG 编解码要 3~5 ms，反而比 memcpy 贵；15fps × 2.7MB ≈ 40 MB/s，本地 socket 毫无压力。
letterbox / 归一化放在 worker 里做（那是 CPU 活，正好一起搬走）。

---

## 4. 协议（请求/响应，单连接串行）

**请求**（主 → worker）

```
[u32 magic=0x50455431][u32 seq][u32 w][u32 h][w*h*3 字节 BGR]
```

**响应**（worker → 主）

```
[u32 len][JSON utf-8]
{"seq":12,"ok":true,"ms":12.6,
 "faces":[{"box":[x1,y1,x2,y2],"score":0.71,
           "kps":[[x,y],[x,y],[x,y],[x,y],[x,y]]}]}
```

- 坐标一律返回**原始帧像素坐标**，与后端无关；主进程再归一化。
- `seq` 不匹配 → 丢弃该响应（防止串帧）。
- 主进程超时 300 ms → 判定 worker 挂了。

**为什么不用 multiprocessing.Queue**：跨进程大对象要走 pickle + 管道，2.7MB 每帧开销不稳定；socket 能单独跑起来用 `socat`/小脚本调试，也方便以后换成别的语言实现。

---

## 5. 接口抽象（改哪些代码）

```python
# server/backends.py（新）
class FaceBackend:                     # 统一接口
    def detect(self, bgr) -> list[Face]      # Face: box(x,y,w,h) + kps(5x2) + score
    def health(self) -> dict                 # {"ok":bool,"backend":"cpu","ms":..}

class CpuBackend(FaceBackend):         # 包现有 YuNet，逻辑照搬
class NpuBackend(FaceBackend):         # socket 客户端 + 自动重启 + 降级
```

`vision.py` 的改动控制在三处：

1. `Tracker.__init__` 增加 `backend=` 参数（默认 `"cpu"`）；
2. `_process()` 里把 `self.det.detect(...)` 换成 `self.backend.detect(frame)`；
3. `state` 增加两个诊断字段：`backend`、`backend_ms`（页面不显示，`/api/debug` 用）。

> 关键点：**下游的 yaw/pitch/smile/距离计算一行不改**，因为 `Face` 结构和 YuNet 输出一一对应。

---

## 6. 文件改动清单

| 文件 | 动作 | 说明 |
|---|---|---|
| `server/backends.py` | 新增 | `FaceBackend` / `CpuBackend` / `NpuBackend`（约 220 行） |
| `server/npu_worker.py` | 新增 | 独立进程入口，`--sock/--model/--conf`（约 160 行） |
| `server/vision.py` | 改 | 接入 backend、加诊断字段、`--backend` 参数（约 30 行改动） |
| `config.json` | 改 | 新增 `vision` 段（见下） |
| `run.sh` | 改 | 启动 worker（带 `LD_LIBRARY_PATH`）、等 socket ready、失败不阻塞主服务 |
| `~/.config/systemd/user/live2d-pet.service` | 改 | `Environment=LD_LIBRARY_PATH=...`（P6 阶段一起做） |
| `tools/npu_bench.py` | 新增 | CPU vs NPU 的 A/B 对比（帧、耗时、框的 IoU） |
| `tools/npu_scrfd_demo.py` | 保留 | 已验证的 demo，不动 |

`config.json` 新增段：

```json
"vision": {
  "backend": "auto",
  "npu": {
    "socket": "/tmp/live2d-pet-npu.sock",
    "model": "assets/npu/scrfd/scrfd.cix",
    "conf": 0.48,
    "iou": 0.4,
    "timeout_ms": 300
  }
}
```

`auto` 的语义：**启动时探测 NPU，可用就用；运行中崩了退回 CPU，60 秒后再试一次；连续 3 次失败就长期用 CPU，直到下次重启。**

---

## 7. 分步实施（每步都能单独验收）

| 步骤 | 内容 | 产出 | 验收 |
|---|---|---|---|
| **S1** | worker 独立可跑 | `npu_worker.py` + 一个 20 行的测试客户端 | `python npu_worker.py` 起 socket；客户端发 1 帧，收到框和 kps，**12~15 ms** |
| **S2** | 接入 backend 抽象 | `backends.py`、`vision.py` 改动 | `--backend cpu` 行为与现在**完全一致**（同一帧输出逐字节 diff） |
| **S3** | NPU 通路 | `NpuBackend` + 降级/重启 | `--backend npu` 能出 state；`kill -9` worker 后主服务不断、1 帧内回 CPU、5 秒内 worker 自动回来 |
| **S4** | A/B 与压测 | `tools/npu_bench.py` | 20 张录制帧：两后端框 IoU ≥ 0.8；连续跑 30 分钟，RSS 稳定、无僵尸进程 |
| **S5** | 接线与文档 | `run.sh`、`config.json`、文档 §4.5/§10 更新 | 重启服务自动带起 worker；文档写明怎么切回 cpu |

**预估**：S1 半小时，S2 一小时，S3 一小时，S4 一小时，S5 半小时。**半天内能收工。**

---

## 8. 降级与失败矩阵

| 故障 | 现象 | 处理 |
|---|---|---|
| worker 启动失败（缺 so / 模型） | socket 连不上 | 记录日志，用 CPU 跑，不阻塞启动 |
| worker 推理中超时 | 300 ms 无响应 | 断开连接、杀进程、重启，本帧回 CPU |
| worker 崩溃（segfault） | 连接 reset | 同上；同分钟最多重启 3 次 |
| NPU 被别的进程占用 | `noe_load_graph` 失败 | 用 CPU，60 秒后重试一次 |
| 相机分辨率变化 | 帧尺寸变了 | 协议里带 w/h，worker 动态 letterbox |
| 主进程关闭 | — | `SIGTERM` → 先关 socket，再 `kill` worker（等 1 s 后 `SIGKILL`） |

---

## 9. 资源预算

| 项 | 预估 | 备注 |
|---|---|---|
| worker RSS | 120~180 MB | Python + libnoe + 4.9MB 模型 |
| NPU iova | < 64 MB | 模型 4.9MB + 张量，远低于 1 GB 上限 |
| socket 流量 | ~40 MB/s | 本地环回，忽略 |
| 主进程新增 CPU | ≈0 | 只是 memcpy + 解析 JSON |

---

## 10. 风险与对策

| 风险 | 影响 | 对策 |
|---|---|---|
| `libaipudrv.so` 依赖软链 | 换机/重装后失效 | `run.sh` 启动前检查，缺了自动补软链并打日志 |
| `LD_LIBRARY_PATH` 在 systemd 下不生效 | worker 起不来 | unit 里显式 `Environment=`，worker 启动时自检并打印 |
| libnoe 退出时的 abort 噪音 | 日志里像崩溃 | worker 正常路径用 `os._exit(0)`，避免 `pure virtual` |
| SCRFD 侧脸关键点会挤在一起 | yaw/pitch 抖动 | 用现有 EMA 平滑 + 置信度加权；必要时对 kps 做有效性检查（两点距离过近则降权） |
| 两个后端结果不一致 | 行为差异 | S4 的 A/B 报告量化（IoU、关键点 L2），不一致的地方记录在案 |

**明确不做**：不做动态分辨率切换、不做多 worker 并行、不做 NPU 加速皮肤/运动分析（那部分是 OpenCV 的简单运算，搬过去反而更慢）。

---

## 11. 验收标准（最终）

```bash
cd /home/radxa/刻鱼鱼/live2d-pet

# 1) 独立跑 worker
LD_LIBRARY_PATH=$PWD/assets/npu/lib:/usr/share/cix/lib \
  .venv/bin/python server/npu_worker.py --sock /tmp/pet-npu.sock &
.venv/bin/python tools/npu_bench.py --frames 20 --compare cpu,npu
# 期望：两后端 IoU ≥ 0.8；npu 周期 12~16ms；cpu 6~9ms

# 2) 主服务切后端
.venv/bin/python server/vision.py --backend npu --seconds 30
# 期望：state JSON 里 backend="npu"，present/size/yaw 正常，fps ≥ 13

# 3) 崩溃恢复
kill -9 $(pgrep -f npu_worker.py)
sleep 3 && curl -s localhost:8123/api/debug
# 期望：backend 变 "cpu"，几秒后自动回 "npu"（auto 模式）

# 4) 30 分钟压测
.venv/bin/python server/vision.py --backend npu --seconds 1800
# 期望：RSS 波动 < 20MB，无僵尸进程，无 worker 重启日志
```

---

## 12. 需要你拍板

1. **默认值**：`backend` 默认 `auto` 还是 `cpu`？（我建议 `auto`：能用就用，坏了自动退）
2. **是否保留 CPU 路径**：保留（可配置）还是彻底切 NPU？（我建议保留，CPU 是兜底）
3. **A/B 报告**：要不要生成一份 `docs/npu-vs-cpu.md` 并附对比图？
4. **开工时机**：现在做，还是等 P0 骨架（渲染 + 全屏窗口）跑通后再做？（我建议**现在做**——它独立于前端，不和任何人抢文件）

---

## 13. 与主线的依赖关系

- 本计划**不阻塞** P0~P8，只动 `server/` 和 `tools/`。
- 唯一交集：`server/vision.py` 的 `_process()`。如果 P1/P2 同期也在改这个文件，需要错开或约定先后。
- 建议：本计划在 P0 之前做（现在），因为 NPU 可行性是本轮刚验证的，趁热。


---

## 实现记录（2026-11-29）

**已完成**，与计划略有差异（更简单）：

| 计划 | 实际 |
|---|---|
| worker 子进程 | ✅ `server/npu_detect_worker.py`（`.venv-npu` + `libnoe` + `centerface.cix`） |
| IPC | Unix socket `/tmp/pet_npu_detect.sock`，协议 `>III(w,h,len)+BGR` → `>I+JSON` |
| 配置切换 | `PET_DETECTOR=auto\|npu\|cpu`（默认 auto，NPU 失败自动回退 CPU） |
| 输出格式 | 与 YuNet 一致（15 列：x,y,w,h + 5 关键点 + score），下游零改动 |
| 崩了自动回退 | ✅ 检测异常时切 CPU 并记录日志 |
| 父进程看门狗 | ✅ worker 每 2s 检查父进程，父死即退出 |

**踩坑**：
- `.cix` 的 heat 输出是 **uint8 概率（q/255）**，但运行时按描述符 scale（1192）除了一次，
  导致置信度只有 0.21 → worker 里乘回 `scale/255` 后恢复（Lena score 0.8）。
- 模型输入必须是 **uint8 0-255、RGB、NCHW**；用 `blobFromImage` 归一化会喂进 0/1 垃圾。
- 空检测时 `postprocess` 会 `vstack` 空列表崩溃 → 捕获返回 []。
- NPU 运行时析构会 `pure virtual method called` 崩溃 → 必须隔离子进程（已隔离）。

**实测**（Lena 512×288，无摄像头时用图测试）：

```
NPU  worker：初始化 0.4s，热身后 25ms/帧，人脸 1 张（score 0.8）
CPU  YuNet ：30ms/帧，人脸 1 张
```

自测脚本：`.venv/bin/python tools/test_npu_vision.py`（ALL PASS）
