# NPU 离线转写机（不占显卡）

> ✅ **2026-11-29 现状更新：NPU 已重新启用（2026-11-15 重开，2 GB 上限）。**
> 但**这台 NPU 转写机没有恢复**：NPU 现在只用于 Live2D 桌宠人脸检测（`centerface.cix`，7.3 ms/帧），
> 日常转写仍走 GPU 上的 Paraformer。现状口径见 `~/刻鱼鱼/Agent必读-这是ARM机器.md` §3.7。
>
> ⛔ **（历史）本文件记录的是 2026-11-06 关闭时期的结论：**
> 本机的 NPU 曾按 Radxa 官方 FAQ 关闭（`rmmod aipu` + `/etc/modprobe.d/blacklist-aipu.conf`），
> 相关模型、虚拟环境、服务、监控命令（`npu-top`）曾全部删除。

> 2026-11-06 建。目标：**完全不碰 TITAN V**，把长音频丢进收件箱就自动出稿。

---

## 1. 设计：为什么 NPU 只干编码器

Whisper 是「编码器 + 自回归解码器」：

| 部分 | 计算特征 | 放哪 |
|---|---|---|
| **编码器** | 1500 帧一次性前向，算力密集、shape 固定 | ✅ **NPU**（`.cix`，307 ms/次） |
| **解码器** | 逐 token 自回归，几十步串行 | CPU（KV cache，几十毫秒/步） |

NPU 擅长「大而整」的计算，自回归解码那种「每次只算一个 token、还要等上一步」的活，
放 NPU 反而被调度开销吃死（这就是 `NPU.MD` 里测出 20 GFLOPS 的原因）。
**所以：编码器上 NPU，解码器留 CPU，显卡全程不参与。**

```
收件箱/*.wav
   │
   ├─ 时长探测 → 28s 窗口切分（重叠 2s）
   │
   ├─ 每段：log-mel 80×3000 → int8 量化
   │        └─▶ NPU：whisper_*_encoder.cix  ── 307 ms
   │              └─▶ 1500×384/1024 fp16
   │
   ├─ CPU：Whisper 解码器（beam/greedy）→ 文本
   │
   └─ 繁体→简体 → 去重叠 → 成品/{txt,srt,json}
```

## 2. 目录

| 路径 | 作用 |
|---|---|
| `~/转写/收件箱/` | **丢文件进来的地方**（wav/flac/mp3/m4a/ogg/opus/aac/wma） |
| `~/转写/成品/` | 输出：`.txt` 纯文本、`.srt` 字幕、`.json` 带分段与耗时 |
| `~/转写/已处理/` | 转完的原始音频自动挪走 |
| `~/转写/state.json` | 已处理清单（重复丢同一文件不会重跑） |
| `~/转写/asr.log` | 日志 |
| `~/asr/npu_asr.py` | 主程序 |
| `/usr/local/bin/npu-asr` | 命令入口 |

## 3. 用法

```bash
npu-asr status                 # 看队列/成品数量
npu-asr once                   # 扫一遍收件箱就退出
npu-asr once 某个文件.wav       # 直接转指定文件
npu-asr once 某个目录/          # 转整个目录
npu-asr watch                  # 常驻看门（每 3 秒扫一次）
npu-asr selftest               # 检查模型是否就位
```

可选参数：

```bash
--engine tiny|medium   # 默认 medium
--window 28            # 窗口秒数，长音频按这个切
--lang zh              # 语言
--beam 3               # beam search（默认 1=greedy，CPU 上快）
--vad                  # 用 VAD 切分（默认不用，见限制）
```

**常驻**（登录自启）：

```bash
systemctl --user enable --now npu-asr
systemctl --user status npu-asr
journalctl --user -u npu-asr -f
```

## 4. 实测（tiny，已验证）

| 项目 | 结果 |
|---|---|
| 5.5 s 音频 | 2.4 s 出稿（**2.3× 实时**） |
| 18.5 s 音频（3 段窗口） | 11.7 s 出稿（**1.6× 实时**） |
| NPU 编码器 | 307 ms/次，593 次中断/次 |
| 显卡 | **全程 0 使用**（代码里 `CUDA_VISIBLE_DEVICES=""`） |
| 输出 | txt / srt（真实时间戳）/ json 全部正确 |
| 繁简 | 自动转简体（Whisper 中文默认出繁体） |

**medium 版**（769M，准确率可用档）权重下载中（约 3 GB）。程序带**自动升级**：
每 5 分钟检查一次，`medium` 权重下全了就自动切过去，不用人工干预、不用重启。

引擎选择逻辑（`--engine auto`，默认）：
```
medium 权重 ≥2.9GB 且 .cix 在 → 用 medium
否则                          → 用 tiny
```

## 5. 已知限制

| 限制 | 说明 / 对策 |
|---|---|
| **中文准确率** | Whisper 中文本来就弱于国内模型；tiny 会错字（「达摩院」→「打摩院」）。**要准还是 FireRedASR2（GPU）**，这台机器的定位是「不占显卡」 |
| **解码在 CPU** | medium 会比 tiny 慢 3~5 倍；批量离线场景可接受 |
| **VAD 不可用** | 模型库里那个 `FireRedVAD` 变体在这台机器上判不出语音（概率全 ≤0.03），所以默认用固定窗口。要精确切句得换 funasr 的 FSMN-VAD |
| **窗口切断** | 28s 硬切可能把词切两半，靠 2s 重叠 + 文本去重缓解，不是完美 |
| ~~模型在 /tmp~~ | 已挪到 `~/models/whisper-cix/`，重启不丢 |
| **删 state.json 不生效** | 服务把已处理清单读在内存里；改完要 `systemctl --user restart npu-asr` 才生效 |

## 6. 和 GPU 方案怎么选

| 场景 | 选择 |
|---|---|
| 要**准确率**（做数据集、字幕） | FireRedASR2（GPU），CER 3.05% |
| 要**不占显卡**（边渲染边转写、省电） | **本机（NPU+CPU）** |
| 要**最快** | Whisper tiny on NPU（2.3× 实时） |
| 整夜批量跑几百小时音频 | 本机，NPU 只忙 10%，CPU 也吃得下 |
