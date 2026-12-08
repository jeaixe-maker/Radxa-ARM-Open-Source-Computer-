# 刻鱼鱼 · Linux / ARM64 迁移说明

> **本文是 2026-11-06 的迁移过程记录**（Windows → Debian arm64）。
> 迁移完成后又有多项更新：识别加了 **VAD + 标点 + 正则纠错**、TTS 上限 4000 字、注意逐句高亮、
> 音频 HTTP Range、总结顺序调整、合成双实例定稿（三实例实测后回退）、**登录桌面后自启**。
> **当下实况以 `Agent必读-这是ARM机器.md` 与 `刻鱼鱼-改动记录.md` §36.9~§36.19 为准**；
> 本文 §5 的"识别引擎对比"是当时 NPU vs CPU 的实测，NPU 已于 11-06 晚随 NPU 一起删除。

> 机器：Radxa Orion O6（CIX P1，12×A720，Mali-G720）+ NVIDIA TITAN V 12 GB
> 系统：Debian 12 arm64，内核 6.6.89-6-sky1
> 迁移日期：2026-11-06

## 1. 一句话

Windows 那套 `.vbs` / `start_server.exe` / `runtime\python.exe` 在 ARM Linux 上跑不了，
已经换成等价实现；**除 CapsWriter 换成本地 Paraformer 服务外，功能链路完全一致**。

## 2. 启动

```bash
cd /home/radxa/刻鱼鱼
./启动刻鱼鱼.sh                 # 默认：GPU 转写(:6017) + TITAN V 双实例合成(:9880/:9881)
./启动刻鱼鱼.sh --restart       # 先停再起（改完配置用这个）
./启动刻鱼鱼.sh --status        # 只看状态和入口地址
./启动刻鱼鱼.sh --stop          # 全停
./启动刻鱼鱼.sh --asr paraformer  # 现在只有这一种引擎（GPU Paraformer），参数保留但无切换效果
```

脚本会自己做的四件事：

1. **预检**：`nvidia-smi` 与显存余量、keqing 权重、`node_modules`、原生 addon（flock）；
2. **权限修正**：`.credentials.yaml` 自动 `chmod 600`（否则 DSH 拒绝启动）；
3. **幂等**：已在跑的服务跳过，只补缺的；
4. **自动改插件指向**：把 `settings.json` 的 `asrBase` 写成 `http://127.0.0.1:6017/v1`（GPU 识别，唯一引擎）。

启动后终端会打印带 token 的入口地址（`http://127.0.0.1:19487/?token=...`）。

## 3. 三个服务（端口与 Windows 版对照）

| 服务 | Windows | Linux | 说明 |
|---|---|---|---|
| 识别 | CapsWriter `start_server.exe` :6016 | **`scripts/keyuyu-asr.py` :6017** | Paraformer-large + VAD + 标点 + 正则纠错，**跑 GPU**，约 73× 实时（原 NPU 版 :6018 已随 NPU 一起删除） |
| 合成 | `runtime\python.exe api_v2.py` :9882/9883 | **GPT-SoVITS venv + api_v2.py :9880 + :9881** | keqing2026 权重，TITAN V **双实例并行** |
| 界面 | `node apps/cli/src/bin.ts` :19487 | 同一条命令 | 源码版，插件全在 |

## 4. 改了什么

| 文件 | 改动 |
|---|---|
| `keqing2026/tts_infer_keqing2026.linux.yaml` | 新增。权重路径从 `D:\刻鱼鱼\...` 改成 `/home/radxa/刻鱼鱼/...` |
| `.dsh-src-run/keyuyu/settings.json` | `asrProvider: api`；`asrBase: http://127.0.0.1:6017/v1`；`ttsBase: http://127.0.0.1:9880`；`ttsRefAudio` 改 Linux 路径；`apiKey: local`（接口模式要求非空）；`capsDir` 清空 |
| `.dsh-src-run/.credentials.yaml` | **权限 777 → 600**（否则 DSH 拒绝启动：`readable beyond its owner`） |
| `deepseek-harness-master/node_modules` | 重新 `pnpm install`（11 分钟，388 个 workspace）。Windows 拷来的软链接全断了 |
| `scripts/keyuyu-asr.py` | 新增，OpenAI 兼容转写服务（`/v1/audio/transcriptions`） |
| ~~`scripts/keyuyu-asr-npu.py` + `scripts/npu_asr.py`~~ | ~~NPU 版转写~~ —— **2026-11-06 晚随 NPU 一起删除** |
| `启动刻鱼鱼.sh` / `关闭刻鱼鱼.sh` | 新增，替代 `.vbs` / `.bat`（**Windows 那套启动器与 `.ps1` 已全部删除**） |

## 5. 识别引擎怎么选（实测）

同一段 5 秒音频（原文「刻鱼鱼启动测试，听到这句话就说明合成链路通了」）：

| 引擎 | 结果 | 耗时（5 s 音频） |
|---|---|---|
| **Paraformer-large on GPU（现在，:6017）** | 欢迎大家来体验达摩院推出的语音识别模型 | **0.14 s（约 40×）** |
| Paraformer-large on CPU | 同模型，准确率一致 | 0.66 s（8.4×） |
| ~~NPU + Whisper small（:6018）~~ | 客于于启动测试…（错字多） | 10.5 s（0.5× 实时）——**已弃用** |

**结论**：识别走 **GPU Paraformer + VAD + 标点**（约 73× 实时，长音频切段由 VAD 负责）；
NPU 路线（Whisper 编码器）已随 NPU 一起清理，只在 `NPU/` 目录留作历史记录。


### `.cix` 与 HF 模型的同源性（重要）

用「NPU 编码器输出 vs HF 原版编码器输出」的相关性来判定：

| `.cix` | 与 HF 的相关系数 | 结论 |
|---|---|---|
| tiny（15 MB，scale 119.5 / zp 0） | 好（转写结果与 HF tiny 一致） | ✅ 可用 |
| **small（166 MB，scale 90.7 / zp −8）** | **0.89** | ✅ 可用（差值是 int8 量化） |
| medium（465 MB，scale 112.8） | 0.01；线性探针**留出集 R² = −273** | ❌ **不是同一个模型**，别浪费时间 |

> medium 那个文件名字叫 whisper-medium，但权重不是 OpenAI 的 medium（可能是别的变体或训练版）。
> 另外 small 的量化是**带 zero_point 的**（zp=−8），tiny/medium 都是 0 —— 不做 `q = round(mel*scale) + zp`
> 会直接把特征算错，这一点已在 `npu_asr.py` 里修好。

## 6. 首次部署踩到的坑

| 坑 | 处理 |
|---|---|
| `node_modules` 从 NTFS 拷过来，pnpm 软链接全断（`node_modules/tsx` 不存在） | `CI=true pnpm install` 重装 |
| pnpm 报 `ERR_PNPM_ABORTED_REMOVE_MODULES_DIR_NO_TTY` | 加 `CI=true` |
| DSH 起不来：`.credentials.yaml` 权限 777 | `chmod 600` |
| GPT-SoVITS venv 缺 `fastapi` | `pip install fastapi uvicorn python-multipart` |
| 合成配置里是 `D:\` 路径 | 生成 `tts_infer_keqing2026.linux.yaml` |
| 插件要求 ASR 的 key 非空 | `apiKey` 填 `local` |

## 7. 验证状态（2026-11-07 已全部验证）

| 项 | 结果 |
|---|---|
| B 站抓取 | ✅ 10 月的 Cookie 仍然有效；7 条视频记录全部 `done` |
| 完整流程（抓弹幕→转写→五类总结→合成） | ✅ 90 分钟视频实测跑通，零告警 |
| LLM 路由（`deepseek-account`） | ✅ 一直可用；失效时在「设置 → 刻鱼鱼」重新登录 |
| 识别 → 合成 → 再识别 闭环 | ✅ 冒烟测试通过（「备份恢复之后，一切正常。」） |
| 镜像备份 + 恢复后自检 | ✅ 11-07 完成，开机四服务自动拉起 |

## 8. 开机自启（2026-11-07 定稿）

**登录桌面后自动启动**，注销时一并停止 —— 不做"不登录也跑"。

| 项 | 值 |
|---|---|
| 单元 | `~/.config/systemd/user/keyuyu.service` |
| 触发 | `WantedBy=graphical-session.target`（登录后拉起） |
| 生命周期 | `PartOf=graphical-session.target`（注销即停） |
| linger | **关闭**（`loginctl show-user radxa` → `Linger=no`） |
| 类型 | `Type=oneshot` + `RemainAfterExit=yes`，脚本自 detach |
| 执行 | `启动刻鱼鱼.sh --no-browser --asr paraformer`（服务本身不弹窗） |
| 超时 | `TimeoutStartSec=300`、**`TimeoutStopSec=180`**（停四个服务实测约 40 秒，原来 60 秒会判 timeout failed） |
| **登录后弹窗** | 另由 `~/.config/autostart/keyuyu-console.desktop` → `scripts/开机窗.sh`：等 `:19487` 就绪后**弹一个 Konsole 窗口显示状态**，并 **`xdg-open` 打开浏览器界面** |

为什么不设成"开机即跑"：没有桌面就没法用它，提前拉起只会白占内存与显存。
（如果哪天要改：`loginctl enable-linger radxa` + `WantedBy=default.target`。）

常用命令：

```bash
systemctl --user status keyuyu      # 看状态
systemctl --user restart keyuyu     # 重启（改过脚本/设置后）
systemctl --user stop keyuyu        # 停止（等价 ./启动刻鱼鱼.sh --stop）
systemctl --user disable keyuyu     # 取消自启
```

## 9. 性能实测（2026-11-06，90 分钟视频 BV1pwxm6qEEs）

| 阶段 | 耗时 |
|---|---|
| 抓信息/弹幕/评论 | 3 s |
| 转写（GPU，VAD 分段 + 标点） | 90 分钟约 **75 s**（24562 字，约 73× 实时） |
| 五类总结 | 9 s |
| TTS 五类（双实例） | **15 分 26 秒** |
| 合计 | **15 分 38 秒**（TTS 占 99%） |

- 转写引擎：Paraformer-large 跑 GPU，比 CPU 快 5~27 倍（64 s 音频 0.24 s vs 6.47 s）
- TTS 双实例实测 **1.44×**（单实例 148.8 s → 双实例 103.1 s），瓶颈是同一块 GPU
- 想更快：`ttsKinds` 改 `review`（五类→一类，TTS 降到约 2 分钟）

## 10. 已知坑与修法

| 现象 | 根因 | 修法 |
|---|---|---|
| CUDA OOM，申请 120 GB | 长音频一次喂进 Paraformer | ASR 服务端按 60 s 切段 |
| 「接口返回 500」但服务端 200 | 偶发 + 无重试 | `ai.js` 加 5xx 重试一次并带出正文 |
| 流程卡死无动作 | `bili.js` 三个 fetch 无超时 | 加 20 s / 20 s / 600 s 超时 |
| 插件连已关闭的 6018 | 启动器先起界面后写配置 | 先 `point_plugin` 再 `start_web` |

## 11. 引擎并入项目目录（2026-11-06）

原来引擎放在 `~/GPT-SoVITS-v5-20261005`（26 GB），刻鱼鱼通过绝对路径引用它。
现在整套搬进项目里，`~/刻鱼鱼` 自成一体：

```
~/刻鱼鱼/
├── GPT-SoVITS-engine/       26 GB  venv(6.1G) + api_v2.py + 预训练模型 + tools(asr)
├── deepseek-harness-master/ 2.5 GB  源码树
│   └── keqing2026/          1.0 GB  keqing 权重 + 参考音频 + 合成配置（2026-11-06 晚并入引擎）
（CapsWriter-Offline 已于 2026-11-06 删除：Windows 二进制，Linux 上用不到）
└── scripts/ 启动刻鱼鱼.sh  等
```

改动：

| 项 | 旧 | 新 |
|---|---|---|
| `GSV` / `GPUVENV`（启动器） | `~/GPT-SoVITS-v5-20261005/...` | `~/刻鱼鱼/GPT-SoVITS-engine/...` |
| keqing 权重/参考音频/配置 | `~/刻鱼鱼/keqing2026/` | `~/刻鱼鱼/GPT-SoVITS-engine/keqing2026/` |
| Paraformer 模型路径（`keyuyu-asr.py`） | 同上 | 同上 |
| 旧目录 | 26 GB | **已删除** |

venv 搬家验证过：`sys.prefix` 正确指向新位置，`torch 2.6.0 cuda True`，转写 0.81 s、
两个合成实例都返回 RIFF。**venv 里所有调用都用 `venv/bin/python 脚本` 的方式，不依赖 shebang，所以整体拷贝即可。**
