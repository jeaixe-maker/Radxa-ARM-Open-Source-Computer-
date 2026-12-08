# 给 Agent 的必读：这台机器是 ARM 开源板，不是普通电脑

> 写给**下一个接手这个项目的 AI Agent**。读完这页再动手，能省你两天和一次死机。
> 人类读者也可以看，但重点是为"自动化操作"准备的。
>
> **最后更新：2026-11-29 03:20**（Δ 相对 11-06 旧版：NPU 已重新启用并真正用起来、新增 Live2D 桌宠项目、
> 灯带 / 语音 / 后台页 / HUD 全部落地、DP 副屏坑完整记录；**桌宠已迁入 `~/刻鱼鱼/live2d-pet`**）

---

## 1. 这台机器是什么

**Radxa Orion O6 —— 首款开源计算机（ARM 架构），不是 x86 PC。**

| 项 | 值 |
|---|---|
| 架构 | **aarch64 / ARM64**（`uname -m` = `aarch64`） |
| SoC | CIX P1（CD8180 / Sky1），12 核 ARM Cortex-A720 |
| GPU（板载） | Mali-G720（Immortalis），设备节点 **`/dev/mali0`**，**没有 DRM render node** |
| 内存 / 盘 | 15 GB / NVMe 234 GB（单盘，`/dev/nvme0n1`） |
| 系统 | Debian 12 bookworm arm64，内核 **`6.6.89-6-sky1`**（Radxa 定制） |
| 引导 | **U-Boot + extlinux**；`/config` 分区存板级配置（DTB/overlay） |
| 独显 | NVIDIA TITAN V 12 GB（Volta sm_70），**只做计算**，显示永远走核显 |
| NPU | **已启用并真正使用中**（见 §3.7）：armchina zhouyi-v3 AIPU，1.2 GHz，`/dev/aipu`，KMD v6.0.1，iova 限制 1 GB |
| 桌面 | KDE Plasma 5.27（Wayland 会话）+ **SDDM + Breeze（X11 greeter）** 登录 |

**一句话：这是 ARM 板 + 独显 + NPU 的本地 AI 工作站，桌面是 KDE Wayland。**

---

## 2. 为什么这个项目只能在这台机器上用

**本项目（刻鱼鱼 + 桌宠）只支持 Radxa Orion O6，其他非 ARM 架构电脑无法使用。**

| 限制 | 后果 |
|---|---|
| **x86 程序完全跑不了** | Windows 的 `.exe`（CapsWriter `start_server.exe`）、`runtime\python.exe`、x86 的 PE/工具一律无效 |
| **PyInstaller / 预编译二进制** | 都是按架构打包的；在 aarch64 上必须**重新编译或找 aarch64 版本** |
| **pip 生态** | 很多包没有 aarch64 wheel → 只能**从源码编译**。本项目里的 `torch 2.6.0` 就是**自编译**的（`arch=['sm_70']`，编译约 88 分钟） |
| **原生 addon** | Node 的 `.node` 必须匹配 `linux-arm64`；缺了会报 `Cannot find module .../system.node`（用 `~/刻鱼鱼/scripts/fix-native-addon.sh` 补） |
| **板载 GPU 的图形栈** | Mali 只有 kbase 私有栈（`/dev/mali0`），**没有 DRM render node** → 3D/部分 QtQuick 应用白屏（见 §9） |
| **NPU 软件栈** | 只有 **`.cix` 预编译 + `libnoe`** 这条路可靠；ONNX 路线实测 5~20 GFLOPS（标称 30 TOPS），别浪费时间 |
| **引导与恢复** | 没有 x86 的 BIOS 菜单/WinRE；备份只能**拆盘**（见 §8） |

**判断某方案能不能用的最短路径：**

1. 它是 x86 二进制吗？→ **不能用**
2. 它有 aarch64 版本/源码吗？→ 有源码就**自己编**
3. 它依赖 `/dev/dri/renderD128` 或桌面 3D 吗？→ **大概率不行**
4. 它要上 NPU 吗？→ 只能走 **`.cix` + libnoe**（ONNX EP 不通）

---

## 3. ARM 这个文件夹里做过的一切（时间线 + 项目清单）

`~/Desktop/ARM` 是整机资料包：系统配置、桌面、Waydroid、刻鱼鱼、模型、NPU。
**注：Live2D 桌宠项目已于 2026-11-29 迁入 `~/刻鱼鱼/live2d-pet`**（与 keyuyu 同目录，见 §3.4）。
按时间顺序，做过这些事：

**时间线总览（先看这张表，细节在下面各节）：**

| 日期 | 做了什么 |
|---|---|
| 11-04 ~ 11-05 | NPU 折腾：ONNX 路线废（5~20 GFLOPS）；`.cix`+libnoe 路线跑通（YOLOv8n 14.4ms） |
| 11-05 ~ 11-06 | Waydroid 2D 跑通（3D 黑屏）；系统配置、NVIDIA TITAN V 驱动、CUDA、自编译 PyTorch sm_70 |
| 11-06 | 刻鱼鱼从 Windows 迁到 Linux：GPU 转写（Paraformer）+ 双实例合成；NPU 关闭清理；定稿 |
| 11-07 | **整盘镜像备份完成并验证**（拆盘 RawCopy） |
| 11-06 ~ 11-14 | 刻鱼鱼运营优化：音字同步、逐句高亮、阅读视图、鱼塘、瘦身 33→18GB、systemd 停止超时 |
| 11-14 ~ 11-15 | DP 副屏坑（SIGBUS / 原生 DP 才行）；**NPU 重新启用、内存先压 2GB 再压到 1GB**；npu-top 监控 |
| 11-16 ~ 11-17 | **Live2D 桌宠项目启动并通宵完成**：侧车+全屏窗口+视觉+心智+动作/表情；QA 五轮、验收、定稿 |
| 11-19 | GPT-SoVITS v5 CFM 批量加速实测（2.44×） |
| 11-20 ~ 11-21 | 灯带子系统（ESP32-S3 PetLED 144 颗 + DSH 事件灯语，21 项自测）；语音对话（USB 阵列麦 + 防回声）；全系统验收 |
| 11-27 | Live2D 定稿模型 v3（加脖子最终版，70 参数 / moc3 v5） |
| 11-29 | 模型接入改名 **keyuyu**、模型列表收敛；**NPU 人脸检测强制**；**桌宠后台页 + 记忆管理/全部对话**；窗口化不钉死；HUD 活动字 + **内心话科幻直角长条**；桌面「桌宠后台」图标 |
| 11-30 | **Firefox 开 GPU 硬件加速**（WebRender + WebGL→zink/Mali）；**桌面新增 Mali GPU 监视部件**（CPU/内存下面第三个）；启动器 `--check` 加 NPU 自检 |

### 3.1 系统与桌面（11-05 ~ 11-07，11-15 补修）

- **APT 换清华 TUNA**、fcitx5 中文输入法、KDE Plasma、Firefox ESR 默认、DSH Web 桌面启动器
- **NVIDIA TITAN V 驱动**（只做计算，显示留核显）、CUDA 12.6、**自编译 PyTorch sm_70**（88 分钟）
- 禁止熄屏/休眠、音频播放器配置
- **桌面收敛成「只有 KDE」**：GDM → **SDDM + Breeze（X11 greeter）**，Plasma Wayland 会话
  - `/etc/X11/xorg.conf` 把 X 绑到 `card1`（**登录界面命脉，别删**）
  - 有一份 `revert-to-gdm.sh` 曾把图形界面搞没，已重写（默认恢复 SDDM）
- **plasmashell 用硬件渲染**（Mesa EGL → zink → Mali），**不要**加 `QT_QUICK_BACKEND=software`（拖拽会极卡）
- **DP 副屏的坑（11-14~11-15）**：
  - 插 DP 口会**反复热插拔（DP-4）→ plasmashell SIGBUS 被打死、整机卡** →
    `~/.local/share/kscreen/*` 里把 **DP-4 设 enabled:false**（已备份原配置）+ `LimitCORE=0`
  - DP→HDMI 转接不能用（AUX/链路训练失败、EDID 读不到）；**原生 DP 正常**
  - 想再用 DP-4：`kscreen-doctor output.DP-4.enable`（又崩就把 plasmashell 退回软件渲染）
- 详见 `桌面与登录管理器-20261106.md`（含 §12 拖拽卡顿修复）
- 完整操作：`OrionO6-系统配置-操作全记录.md`、`NVIDIA驱动安装说明.md`
- **2026-11-30**：Firefox 开硬件加速 + 桌面新增 Mali GPU 部件，详见 §3.9

### 3.2 Waydroid（11-05 ~ 11-06，结论：留着，只跑 2D）

- 2D / 零拷贝窗口正常（看 B 站可以）；AnTuTu 1,395,336 / GPU 0
- **AnTuTu 3D 黑屏**：卡在 Unreal 需要的 `VK_EXT_shader_viewport_index_layer`，Mali 驱动未暴露
- 不要 `waydroid init -f`；启动步骤见 `README.md`
- 详见 `OrionO6-Waydroid-3D-操作全记录.md`、`Waydroid/` 历史文档

### 3.3 刻鱼鱼（本机主力应用，`~/刻鱼鱼`，约 19 GB，自包含）

DSH 插件：订阅 B 站分区/UP 主 → 视频音轨转文字 → 五类总结（内容/弹幕/评论/…）→ 刻晴音色合成 → 逐句高亮播放。

| 端口 | 服务 | 引擎 |
|---|---|---|
| **6017** | 语音识别（OpenAI 兼容 `/v1/audio/transcriptions`） | Paraformer-large + VAD + 标点（GPU） |
| **9880 / 9881** | 语音合成（GPT-SoVITS `api_v2.py`，双实例） | keqing 权重（GPU） |
| **19487** | 源码版 Harness（DSH web，keyuyu 那套界面） | Node |

- 启动：`cd ~/刻鱼鱼 && ./启动刻鱼鱼.sh`（`--status / --stop / --restart / --no-browser`）
- 开机自启：`keyuyu.service`（systemd 用户单元，登录桌面后拉起；`TimeoutStopSec=180`）
- 登录后弹 Konsole 状态窗 + 浏览器（autostart）
- 6 天后的运营优化：音字同步、逐句高亮（刻晴紫）、中间「阅读」视图、鱼塘点击弹文章、瘦身 33→18 GB、
  systemd 停止超时、"（音）"标记清洗 —— 见 `刻鱼鱼-改动记录.md` §36.20~36.26
- 五类总结的写作口径 / 行为契约：`刻鱼鱼-功能总结.md`（**改行为前先读**）
- 交接：`刻鱼鱼-交接文档.md`、`刻鱼鱼/Linux迁移说明.md`

### 3.4 Live2D 桌宠（`~/刻鱼鱼/live2d-pet`，11-16 起；**11-29 从 `~/Desktop/ARM/live2d-pet` 迁入**）

副屏/桌面上的 Live2D 刻鱼鱼，**随 keyuyu 启动**，用 Harness 的模型思考、用刻鱼鱼声音说话、灯带表达状态。

```
server/app.py          侧车：HTTP :8123 / WebSocket :8124 / LLM 桥由插件提供(:8125)
server/vision.py       视觉：摄像头 → 人脸/视线/表情/手势（检测器可 NPU/CPU 切换）
server/mind.py         心智：心情/精力/好感/活动/内心话，定期 tick（40~120s）
server/voice.py        语音对话：USB 阵列麦 → VAD → ASR → 对话 → TTS + 口型
server/brain.py        LLM 对话（走 :8125 bridge）
server/dsh_watch.py    DSH 事件 → 灯语（轮起/轮止/提问/授权）
server/led.py          灯带：ESP32-S3 串口直控 + 18 种联动/告警效果
web/                   Live2D 页面（pixi + pixi-live2d-display）+ 后台页 admin.html + chat.html
web/models/keyuyu/     定稿模型（2026-11-27 v3，见 §3.5）
firmware/pet-led/      ESP32-S3 PetLED 固件（FastLED/RMT5）
tools/                 petctl.sh / acceptance.py / test_led_effects.py / cdp.py / npu 工具…
docs/                  文档（INDEX 为入口）
```

**界面/交互现状（2026-11-29 定稿）：**

- HUD：时间 + **粉色活动字**（休息/看视频/读书/思考/打盹/玩/坐着/聊天）
- 角色脚下：**科幻直角长条**显示内心话（`/api/mind` 的 `thought`，扫描线+霓虹边框+均衡器，12 秒淡出）
- 头顶：台词气泡（说话时出现，与内心话互斥）
- **后台页 `http://127.0.0.1:8123/admin.html`**：状态 / 心情 / 语音 / 记忆管理 / 全部对话记录 / 灯带试灯；
  桌面图标「**桌宠后台**」一键打开（`tools/open_admin.sh`）
- 窗口：**调试期窗口化 440×800**（可拖动/关闭，看门狗只在启动后 5 分钟补窗）；
  以后有 DP 副屏要钉住：**`PET_WINDOW_FULLSCREEN=1`** 恢复 864×1536 全屏
- 模型列表（设置页 DSH → 设置 → 刻鱼鱼 → 桌宠）：**只有 keyuyu（显示"刻鱼鱼"）/ Hiyori / Mao**
  —— 白名单在插件 `lib/host/settings.js`，加模型要同时改这里，否则配置会被丢弃回退

**灯带（11-20~11-21 落地）**：

- 硬件：ESP32-S3（N8R2 DevKitM-1）+ 自研 PetLED 固件（FastLED 3.10.9 / RMT5）→ 棱镜 4Pro ARGB 风扇 ×6 = **144 颗**
- 控制：**USB 串口直控**（CH343 `1a86:55d3` → `/dev/ttyACM0`），协议 `RGB r g b bri\n`
  （旧 WLED 方案已弃用；旧板作备用 `transport=http host=4.3.2.1`）
- 联动：心情/活动呼吸、说话脉冲、好感暖色、夜间降亮、看视频/读书/思考/打盹活动色、
  **DSH 事件灯语**（轮起暗白 / 轮止绿色双闪 / 提问蓝色呼吸 / 授权红色快闪，全亮度）
- 21 项灯效自测 `tools/test_led_effects.py`；烧写 `tools/flash_petled.sh`
- 专属文档：`firmware/pet-led/README.md`、`docs/LED-2026-11-20.md`

**语音对话（11-21 落地）**：

- USB 阵列麦（`plughw:1,0`，**16kHz 单声道**，48k 会静音）→ VAD → Paraformer(:6017) → LLM → GPT-SoVITS(:9880) → 网页播放 + 口型
- **防回声三层**：服务端按 TTS 实际时长 `pause_for`；客户端播放前通知；文本相似度过滤
- 开关/设备在 `state/voice.json`；接口 `GET /api/voice`、`?enable=0/1`、`POST /api/voice/playback`
- **2026-11-30 起**：刻鱼鱼页面（:19487）播放合成语音时也联动 —— 页面监听 `<audio>` 的 play/pause →
  `POST /api/speak {ms}` 暂停麦克风（防止收进播放语音瞎回复）；同时页面 WebAudio `AnalyserNode`
  每 50ms 把**真实音量**经 WS(:8124) 发给桌宠 → 嘴按音量开合、**停顿自动闭嘴**
- 文档：`docs/VOICE-2026-11-21.md`（§5.5 外部播放联动）、`docs/CHANGELOG-2026-11-30.md`

**视觉（11-16 起，11-29 接入 NPU）**：

- 摄像头自动探测（按 sysfs 名字，跳过 armcb/mvxdec/cixdec 虚拟节点；**C920 已接 `/dev/video3`**）
- 采集 **1920×1080**（`PET_CAM_W/H`）、检测输入 **960×540**（`PET_DET_W`）；实测采集 15fps（USB2 限制），NPU 检测 ~17.6ms
- **实时预览**：`http://127.0.0.1:8123/vision`（桌宠跑着也能看；`/vision.jpg`、`/vision.mjpg`）
- 检测器：**NPU 优先**（`PET_DETECTOR=npu` 强制，失败自动回退 CPU YuNet）
- 输出：人脸框 + 5 关键点 → 视线/朝向/微笑/距离/存在感/手势/事件，全部喂给心智与灯语

**心智 / 记忆**：

- 心情（valence/energy）、好感、活动、内心话 每 40~120s 一次 tick
- 对话记忆 `state/pet.json`：`chat` 最近 **200 条**、`summary` 摘要（水位 `summarized_upto`）
- 后台页可单条删除 / 清空全部对话 / 清空摘要（对应 `POST /api/chat/history/delete|clear`、`/api/memory/clear`）

**DSH 事件联动**：

- 读 `~/.dsh/storages/session_projcache/sessions/<id>.json`（`turnBoundary/userQuestions/approvalState`）
- 轮起 → 灯"思考"；轮止 → 绿色双闪；提问 → 蓝色呼吸；授权 → 红色快闪

**常用命令**：

```bash
cd ~/刻鱼鱼/live2d-pet
./tools/petctl.sh status      # 侧车/窗口/视觉/心情/内心话
./tools/petctl.sh menu        # 桌面「桌宠控制」调的就是它
./tools/petctl.sh open|close  # 只开关窗口
./tools/petctl.sh start|stop  # 侧车+窗口
./tools/petctl.sh model Hiyori # 换模型并重开窗口
./tools/petctl.sh logs        # 日志 state/plugin-pet.log
./tools/acceptance.py         # 验收（服务/心智/聊天/窗口）
./tools/test_led_effects.py   # 灯效 21 项
./tools/test_npu_vision.py    # NPU 人脸检测自测（不需要摄像头）
.venv/bin/python tools/cdp.py --port 9224 --eval "window.__errs"   # 页面调试（窗口带 CDP 9224）
```

### 3.5 Live2D 定稿模型（11-27，`Live2D_Export_20261127/`）

- 最终交付：**`char2_purple_sword/runtime_neck_ai_v3`**（即现在桌宠用的 **keyuyu** 模型）
- v3 六项改动：抬头脖子不变长、删地面阴影、删 gloom 表情、张嘴贴片修边、Idle 去摇头曲线、A/I/U/E/O 口型调开
- 规格：**70 个参数**、moc3 **v5**、5 表情 + 5 动作；Cubism FREE 上限 30 参数 → 改工程必须 **Cubism PRO**
- 结论：**网页版 p2lrt 不作为交付渠道**（PSD2Live 读不了 cmo3，脖子修复进不去）
- 完整流程/素材：`README.md`、`起床先看.md`、`docs/04_最终版v3说明.md`

### 3.6 GPT-SoVITS v5 批量加速（11-19，`GPT-SoVITS-v5-批量加速-本机实测/`）

- 给 v5 CFM 打批量补丁（`models_v5.py` + `TTS.py`，原文件备份 `*.before-cfm-batch`）
- 实测 105 字：串行 28.36s → **批量 4 = 11.61s（2.44×，RTF 0.554）**；批量 8 ≈ 批量 4（speed_factor 关分桶）
- 已应用补丁；结论文档在该目录 `README.md`

### 3.7 NPU：关闭 → 重新启用 → 真正用起来

| 阶段 | 事实 |
|---|---|
| 11-04~11-05 折腾 | ONNX → onnxruntime_zhouyi EP 路线**废**：5~20 GFLOPS、rank-3 MatMul 崩、每算子 0.4ms |
| 11-05 补记 | **`.cix` 预编译 + libnoe 路线可行**：补一个 `libaipudrv.so` 符号链接后 YOLOv8n 640×640 **14.4ms / 69.6 FPS** |
| 11-06 曾关闭 | 按官方 FAQ `rmmod aipu` + blacklist 清理（当时转写全上 GPU） |
| **11-15 重新启用** | 机主要求打开并压内存：当天先从 3GB 压到 2GB（`0x80000000`），**再压到 1GB（`0x40000000`，见变更记录 §37）**，重编 `aipu.ko`；删 blacklist；`/etc/modules-load.d/aipu.conf` 开机加载 |
| 11-29 真正用起来 | 桌宠人脸检测走 NPU：`assets/npu/centerface.cix`，worker 子进程（`.venv-npu` + `libnoe`），**纯推理 7.3ms/帧**；ONNX 编译会失败，必须用预编译 `.cix` |

- 当前状态：`aipu` 模块已加载（`/dev/aipu` 666），**iova 1 GB**（内存占用比默认少 ~2 GB；`/run/npu-region` = 1073741824）
- 监控：`npu-top`（`/usr/local/bin/npu-top`，桌面图标「NPU 监控」；`--once` 一次性）
- **要动 NPU 驱动**：源码在 `/var/lib/dkms/cix-drivers-dkms/0.2.2-1/source/npu/driver`，
  编译命令与坑见 `2026-11-06-变更记录.md` §31；升级内核/驱动会覆盖补丁，需重编
- 历史结论与坑：`NPU/NPU.MD`、`NPU/cix-实测补记.md`（顶部注记是旧的"已关闭"，以本页为准）

### 3.8 备份（11-07 已完成并验证）

- 整盘镜像备份：关机拆 NVMe → 另一台 x86 电脑 PE 里 `RawCopy.exe`（HDDGURU）整盘拷 `.img`
- 备选：`scripts/backup-system-image.sh`（在线 dd+zstd，`--check` 自检）
- 详见 `系统镜像备份-说明.md`

### 3.9 浏览器 GPU 与桌面 GPU 监视（11-30）

**Firefox 硬件加速**：修前 `about:support` 是 `Compositing: WebRender (Software)`、WebGL 直接创建失败，
一个 DSH 界面页吃 130%+ CPU；修后 `Compositing: WebRender`、WebGL 走 `Mesa zink → Mali-G720`。
两层根因：
- Firefox gfxInfo 把 PCI 上的 **TITAN V（`0x10de:0x1d81`，只做计算）** 当成系统显卡，命中 `OLD_NVIDIA` 黑名单，
  WebRender / WebGL / WebGPU / DMABUF 全被拉黑；
- Wayland 下 CIX EGL 默认选 **ARM 专有 EGL（只有 GLES）**，Firefox 合成器报
  `Failed to create EGLConfig for WebRender!` → `Fallback WR to SW-WR`。

修法是 3 个用户级文件（不动系统/驱动/KWin）：
- `~/.mozilla/firefox/0nuskp9n.default-esr/user.js`：`gfx.webrender.all`、`gfx.webrender.software=false`、
  `layers.acceleration.force-enabled`、`webgl.force-enabled`；
- `~/.local/share/applications/firefox-esr.desktop`：`Exec=env __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json …`；
- `~/.local/bin/firefox-esr`：终端启动也带同样环境。

**不要把这个 EGL 变量写进全局环境**（`environment.d`/Plasma session）：KWin 必须走原生 GLES（`KWIN_COMPOSE=O2ES`），
换成 zink 会卡甚至坏桌面。验证：`~/Desktop/ARM/scripts/11-fix-firefox-gpu.sh --check`；
详见 `浏览器GPU加速-修复记录-20261130.md`。

**桌面 Mali GPU 监视**：和 CPU / 内存同一套 **barchart**（applet 30，运行时 `1726,326 180×260`，紧跟 CPU 下方）：
`Total GPU Use` 标题、100/75/50/25/0 刻度、5 条细网格、`#3daee9` 蓝条、两条图例（总使用率 / 频率），每秒采样。
- 数据：`~/.local/bin/mali-gpu-stat` 读 `/sys/class/devfreq/CIXH5000:00/`（`cur_freq`/`trans_stat`/`available_frequencies`）；
- **是估算**：内核没暴露非 root 可读的 GPU busy 计数（`/sys/kernel/debug/mali0` 只有 root、devfreq 无 `load`、
  无 GPU 中断行、tracefs 无 mali 事件），按 simple_ondemand 调频做时间加权：
  `usage ≈ (平均频率 - 72) / (1000 - 72) × 100%`；
- `0%` 只是“72 MHz 就干完了”，重载会升到 216~1000 MHz（桌面部件蓝条、终端点阵都会动）；
- 只覆盖 Mali：TITAN V 用 `nvidia-smi`，NPU 用 `npu-top`；
- 验证：`~/Desktop/ARM/scripts/12-install-gpu-widget.sh --check`；详见 `桌面GPU监视-20261130.md`。

**网页视频仍无硬解**：Mali 没有 VA-API、CIX P1 的 VPU 没暴露 V4L2 解码节点，H264/VP9 仍走 CPU；
这次修好的是合成/WebGL（以及整页软件光栅化）。

**终端「系统监视器」也加了 GPU**：桌面图标「系统监视器（终端）」不再是纯 btop——
用 tmux 分屏：上 btop（CPU/内存/磁盘/网络/进程），下 `mali-top`（`Usage` 用 **braille 点阵图** + 百分比，从底部填充；<50% 绿 / 50–80% 黄 / ≥80% 红，Freq meter 与 History 同色联动；另附 TITAN V / 温度功耗）。
btop 1.2.13 没有 GPU 面板，`ksystemstats` 的 GPU 插件也不认 Mali（platform device），
所以保留 btop、单独切一块 GPU 面板（Mali 数据复用 `mali-gpu-stat`）。
入口：`~/.local/bin/system-monitor.sh`（桌面条目的 `Exec=konsole -e …`）；GPU 面板按 `q`/Ctrl-C 退出。
验证：`~/Desktop/ARM/scripts/13-install-terminal-monitor.sh --check`；详见 `终端GPU监视-20261130.md`。

---

### 3.10 AMD RX 9070（借测）说明（2026-11-30 澄清）

- 机主曾把朋友的 **RX 9070（非 XT，RDNA4 / gfx1201）** 插在本机，当时装的是 **官方 Ubuntu 24 ARM64**
  （UEFI+ACPI 直接安装，**不是** Radxa/CIX 镜像），**Waydroid 跑手机游戏正常**（含鸣潮安卓版）。
  原因：官方 arm64 通用内核（HWE 6.11/6.14）+ linux-firmware 自带 RDNA4 支持。
- **现在（Debian 12，内核 6.6.89-6-sky1）插 9070 大概率不认卡**：
  `amdgpu.ko` 只含 gfx10/gfx11（RDNA1~3），没有 gfx12/RDNA4；`/lib/firmware/amdgpu/` 也没有
  `gc_12/navi48` 固件。`lspci` 能看到卡，但 `amdgpu` 不绑定。
- **与 Waydroid 重编译无关**：`out-waydroid-hwc-*.tar.gz`、`scripts/08-build-a14-waydroid.sh`、
  `vendor_a.img`、Vulkan ICD 等都是为 **Mali/Waydroid** 做的，不是给 AMD 卡准备的。
- **ROCm / PyTorch**：arm64 无 ROCm 官方构建，AI 栈继续用 TITAN V（CUDA）；要拿 AMD 跑 AI 请换 x86。
- 想在本机用 9070：装 **官方 Ubuntu 24 ARM64**（24.04.3+，HWE 6.14）+ linux-firmware + Mesa 25.x
  即可（机主已实测）；在现 Debian 12/CIX 内核上换内核风险高，不推荐。
- 详见 `~/Desktop/ARM/AGENT-HANDOVER.md` **§17**。

### 3.11 GPU 升级选型（2026-12-01 决定）

- 目标：TTS/ASR 换更快的卡。**决定：二手 Tesla V100 16GB PCIe（¥2000~3500）**，闲鱼淘、按清单验收。
- 否决：RX 9070 XT（ARM 无 ROCm，AI 用不了）、3080 20G 魔改（¥4200 不值）、Tesla T10 16G（算力约一半
  且本机插上不亮，UEFI 无 Above 4G）、P100（无张量核心，反而慢）、T4/P4（70W 低功耗但算力更低）、
  民间"Tesla V4"手搓卡（V100 锁 70W，估计只剩 1/3 性能，且有插槽供电/散热/vBIOS 风险）。
- 硬约束：**音质不能降**；**不碰 BIOS/UEFI/内核/vBIOS**；二手 HBM 必须 ECC 验收。
- TITAN V 保留回退（同驱动、同 sm_70，torch 不用重编）。
- 详见 `~/Desktop/ARM/GPU-升级选型讨论记录-20261201.md` 与 `GPU-二手V100-购买与验收清单.md`。

## 4. 当前状态快照（2026-11-30 21:30）

| 项 | 状态 |
|---|---|
| **keyuyu 那套服务** | **已启动**（03:15 迁移后重启）：6017 / 9880 / 9881 / 19487 全在听 |
| 桌宠 | 侧车 :8123 / WS :8124 / 桥 :8125 在跑；窗口 440×800 @ 1460,140 已打开（模型 keyuyu） |
| 当前对话的 GUI | **:3080**（npx 版 DSH，独立于 keyuyu 的 :19487；本页所在会话） |
| 桌宠项目位置 | **`~/刻鱼鱼/live2d-pet`**（11-29 从 ARM 迁入；桌面图标、插件 `petDir`、文档已同步） |
| 灯带 | ESP32-S3 已接：`/dev/ttyACM0` 在、144 颗、`/api/led` ok |
| GPU | TITAN V 12 GB，显存占用 0（服务停着） |
| 浏览器 | Firefox ESR 140：`Compositing: WebRender`、WebGL `Mesa zink→Mali`（11-30 已修） |
| 桌面监控 | CPU / 内存 / **Mali GPU** 三个部件（GPU 部件 11-30 新增） |
| 终端监控 | 「系统监视器（终端）」= **btop + GPU 分屏**（Mali/TITAN V，11-30 新增） |
| NPU | 模块已加载、1 GB iova；`npu-top` 可用 |
| 屏幕 | 单屏 1920×1080（DP 竖屏当前未接） |
| 模型 | `web/models/keyuyu/` 已就位；设置 `petModel=keyuyu` |
| 摄像头 | **C920 已接 `/dev/video3`**（USB2.0 枚举，1080p 采集 15fps）；检测器强制 NPU；预览 `http://127.0.0.1:8123/vision` |

> 服务停着不代表坏了：`./启动刻鱼鱼.sh` 一条命令全部拉起（识别 GPU + 双合成 + 界面 + 桌宠插件）。

---

## 5. 怎么跑（先看状态，再动手）

```bash
cd ~/刻鱼鱼
./启动刻鱼鱼.sh --check         # 只跑环境自检（含 NPU：驱动/设备/频率/内存上限/桌宠 worker 依赖）
./启动刻鱼鱼.sh --status        # 🔎 永远先跑这个
./启动刻鱼鱼.sh                 # 全拉起（幂等，已在跑的服务会跳过）
./启动刻鱼鱼.sh --stop          # 全停
./启动刻鱼鱼.sh --restart       # 改过代码/设置后重启
curl -s http://127.0.0.1:6017/health   # 识别服务健康检查
```

- 界面入口（每次启动 token 会变）：`grep -oE 'http://127.0.0.1:19487/\?token=[A-Za-z0-9_-]+' .tools/web-src.log | tail -1`
- 桌宠随插件启动；单独调试见 §3.4 的 `petctl.sh`
- **手动重启桌宠侧车**用 `tools/restart_sidecar.sh`（它会从 keyuyu 设置里读 `petModel`，不会再把模型写成 Mao）

---

## 6. 红线：这些事会把机器搞挂

| ❌ 别做 | 为什么 |
|---|---|
| **同时起多个模型实例**（多个 ASR/TTS 进程） | 15 GB 内存 + 12 GB 显存会被吃光，**整机死机**（实测过一次，只能断电重启） |
| **重装 / 升级 `venv` 里的 torch** | 那是**自编译** sm_70 版本，重建要 88 分钟；换 version 会丢 GPU 支持 |
| **删 `GPT-SoVITS-engine/keqing2026/`** | 刻晴音色本体（权重+参考音频+配置），合成会直接起不来 |
| **删原生 addon**（`.../packages/linux-arm64/bin/glibc/system.node`） | 缺了任何写库都报 `Cannot find module`；用 `scripts/fix-native-addon.sh` 补 |
| **在合成/转写时做系统镜像** | 文件系统状态不一致；先 `--stop` + `sync` |
| **`waydroid init -f`** | 会重置 Waydroid 数据 |
| **删 `/etc/X11/xorg.conf`** | 登录界面命脉（X 绑 card1），删了图形登录直接没 |
| **给 plasmashell 加软件渲染变量** | 拖拽会极卡（渲染已改回硬件，别动） |
| **随便用 DP-4** | 曾在 kscreen 里禁用（插了会 SIGBUS 卡死）；要用先 `kscreen-doctor output.DP-4.enable` |
| **别用 onnxruntime 的 zhouyi EP 跑新模型** | 会 `Build aipu failed`；NPU 只能用 CIX 预编译 `.cix` + libnoe |
| **NPU worker 直接跑在主进程** | 运行时析构必崩（`pure virtual method called`）；必须隔离子进程（现在就是这么做的） |
| **改桌宠模型白名单只改一半** | 插件 `settings.js` 白名单与 `lib/client.js` 下拉要同步，否则配置被丢弃回退 |
| **升级内核/驱动后直接信 NPU** | dkms 补丁（1 GB iova）会被覆盖，需重编 `aipu.ko`（见 §3.7） |
| **把 `__EGL_VENDOR_LIBRARY_FILENAMES` 写进全局环境** | 会让 KWin/plasmashell/Qt 全改用 Mesa zink（KWin 必须原生 GLES），桌面会卡甚至坏；只给 Firefox 局部设置（见 §3.9） |

---

## 7. 遇到报错怎么办（**先想"源码编译"，别先想"换软件"**）

这块板是首款开源计算机，生态落后 x86 数年 —— 报错大概率是"这个包没有 aarch64 版本"，**不是你的用法错了**。

**处理顺序：**

1. 读报错，判断是不是**架构问题**（`no matching distribution`、`invalid ELF header`、`Exec format error`、`cannot find -lxxx`）；
2. 架构问题 → **找源码，自己编**：
   ```bash
   pip download <pkg> --no-binary :all:     # 拉源码包
   # 或 git clone 后：pip install -e . / python setup.py build_ext
   ```
3. 编译缺库 → 装 `build-essential` + 对应 `-dev` 包（如 `libopenblas-dev`、`libsox-dev`）；
4. 仍不行 → 找 aarch64 预编译轮子（部分项目有 `manylinux_aarch64`）；
5. 都不行 → 换实现（NPU 走 `.cix`；图形走核显；3D 需求砍掉）。

**本机踩过的典型错误（照着修）：**

| 报错 | 原因 | 修法 |
|---|---|---|
| `Cannot find module .../system.node` | 缺 `linux-arm64` 原生 addon | `scripts/fix-native-addon.sh` |
| `CUDA out of memory`（申请上百 GB） | 长音频一次性喂 gpu | ASR 已按 VAD 分段，勿改回整段 |
| `Cannot find EGLConfig` / 窗口白屏 | QtQuick 在本机 EGL 配置不足 | 用桌面部件/终端工具替代（见 §9） |
| `ModuleNotFoundError: datasets1` | 删了 `AP_BWE_main` | `tools/audio_sr.py` 已惰性导入；别硬恢复 |
| `nvidia-smi: command not found` | 敲成了 `nvidia -smi`（带空格） | 连写 `nvidia-smi` |
| 服务起不来但端口在听 | 模型还在加载（首次 5~7 秒） | 等 10 秒再请求，或看日志 |
| 桌宠页面改了不生效 | Chromium 缓存旧 `index.html` | 服务端已加 `Cache-Control: no-store`；仍不行用 CDP `--reload` |
| 桌宠窗口不出来 | 用户手动关过 / 侧车没起 | `petctl.sh status`；`petctl.sh open`；或重启 keyuyu |
| 灯带不亮 / 乱闪 | 串口权限 / 灯数 / 供电 | `ls /dev/ttyACM0`、`state/led.json` count=144、5V 独立供电（详见 LED 文档） |
| NPU 检测 0 张脸 | heat 分数被缩放 / 无摄像头 | 用 `tools/test_npu_vision.py` 自测；摄像头插回自动恢复 |
| 反复说「还有别人在吗」 | 背景/画框里的人脸被计入人数，触发 faces2 | 已修：人数只数"和主脸差不多近"的脸（h≥主脸50%、≥画面12%、score≥0.55），faces2 冷却 45s |

---

## 8. 诊断命令（排障从这几条开始）

```bash
cd ~/刻鱼鱼
./启动刻鱼鱼.sh --status                     # 四个端口
tail -30 .tools/svc-logs/asr.log              # 识别日志
tail -30 .tools/svc-logs/gsv-9880.log         # 合成日志
tail -30 .tools/web-src.log                   # 界面日志
nvidia-smi                                    # GPU 是否在、显存占用
free -h                                       # 内存（剩 <2 GB 要警惕）
npu-top --once                                # NPU 是否在用/频率
~/.local/bin/mali-gpu-stat                     # 板载 GPU 使用率（估算）/频率（JSON）
~/Desktop/ARM/scripts/11-fix-firefox-gpu.sh --check    # Firefox 硬件加速自检
~/Desktop/ARM/scripts/12-install-gpu-widget.sh --check  # 桌面 GPU 部件自检
~/.local/bin/mali-top --once                   # 终端 GPU 面板（Mali + TITAN V）
~/Desktop/ARM/scripts/13-install-terminal-monitor.sh --check  # 终端监视器自检

cd ~/刻鱼鱼/live2d-pet
tail -50 state/plugin-pet.log                 # 桌宠侧车日志
curl -s localhost:8123/api/health             # 桌宠健康
curl -s localhost:8123/api/mind               # 心情/内心话
curl -s -o /tmp/vision.jpg localhost:8123/vision.jpg   # 视觉预览截图；浏览器看 http://127.0.0.1:8123/vision
```

**健康基线：** 6017/9880/9881/19487 全 OK；显存约 6.6 GB（双 TTS + 识别）；内存可用 ≥3 GB；
NPU 加载后多占 1 GB（属正常）。

`./启动刻鱼鱼.sh --check` 会把 NPU 自检打出来（aipu 模块、`/dev/aipu`、频率、`/run/npu-region` 内存上限、
`npu-top`、桌宠 NPU worker 的 libnoe/.cix 依赖），不启动、不修改任何服务。

---

## 9. 备份（ARM 板特有，不要套 x86 做法）

**机器 A = 本机（O6），机器 B = 另一台 x86 电脑。**

```
① A 关机（先 --stop + sync + poweroff）
② A 拆下 NVMe（238.5 GB）
③ B 插 EasyU PE U 盘 + 把 NVMe 用硬盘盒也接到 B（同一台 B）
④ B 从 U 盘进 PE → 运行 PE 分区根目录的 RawCopy.exe（HDDGURU）
⑤ SOURCE = 整块 SSD（不是分区）；TARGET = File → 存到 B 的本地硬盘（需 ≥240 GB）
⑥ 恢复：同一工具，SOURCE=File、TARGET=Drive，目标盘 ≥238.5 GB
```

完整说明见 `~/Desktop/ARM/系统镜像备份-说明.md`。
**不要**试图在系统里装 Macrium/PE 之类 —— ARM 上跑不了。

---

## 10. 已知限制（不是 bug，别浪费时间"修"）

| 限制 | 说明 |
|---|---|
| 3D / Waydroid 游戏 | Mali 无 DRM render node，Waydroid 只能跑 2D |
| 部分 QtQuick 应用白屏 | EGL 配置不足（`plasma-systemmonitor` 实测白屏）；用桌面部件或 `btop` 替代 |
| DP 副屏 | 原生 DP 可用但历史上会触发 plasmashell SIGBUS（DP-4 已禁用）；DP→HDMI 转接不行；**买屏认准 DP 口** |
| 单条视频 GPU 利用率 97% | 已是上限 |
| TTS 慢 | 批量补丁后 RTF ~0.55（2.44×），再快靠少步数/更小模型 |
| NPU 只适合 CNN 小模型 | 人脸检测 7.3ms 很香；LLM/TTS 搬不动；新模型需 CIX 工具链编译 `.cix` |
| 摄像头 15fps | C920 按 USB2.0（480Mbps）枚举，720p/1080p 实测均 15fps（640×480 约 26fps）；带宽仅 ~3.4MB/s 远低于 USB2 上限 → 相机固件限制，不是驱动缺失；桌宠 15fps 够用 |
| B 站限流 | 20 分钟内连跑多条会被卡在抓取步；正常节奏无问题 |
| 网页视频硬解 | Mali 无 VA-API、CIX VPU 无 V4L2 解码节点；H264/VP9 仍 CPU 解码（合成/WebGL 已走 GPU） |
| GPU 使用率是估算 | 内核未暴露 busy 计数；桌面部件按 devfreq 调频反推，0% 可能只是 72 MHz 轻载 |

---

## 11. 场景速查

**想改刻鱼鱼行为** → 先读 `刻鱼鱼-功能总结.md`（行为契约），改完跑 `~/刻鱼鱼` 里的 69 个测试。
**想改桌宠外观/交互** → `live2d-pet/web/`（`index.html`/`style.css`/`app.js`），改完 CDP 刷新：
`.venv/bin/python tools/cdp.py --port 9224 --reload`。
**想拆桌宠** → 从 `live2d-pet/docs/INDEX.md` 进；灯带看 `firmware/pet-led/README.md`；语音看 `docs/VOICE-2026-11-21.md`。
**想动显示/登录** → 先读 `桌面与登录管理器-20261106.md`，别碰 `xorg.conf`。
**想动 NPU** → 先读 `2026-11-06-变更记录.md` §31~§37（iova 3GB→2GB→1GB 的补丁与重编步骤）。
**想重新启用 DP-4 副屏** → `kscreen-doctor output.DP-4.enable`，崩了按 §3.1 回退。
**想改 GPU 监控 / 浏览器加速** → 读 `桌面GPU监视-20261130.md`、`终端GPU监视-20261130.md`、`浏览器GPU加速-修复记录-20261130.md`；自检 `scripts/11-fix-firefox-gpu.sh --check`、`scripts/12-install-gpu-widget.sh --check`、`scripts/13-install-terminal-monitor.sh --check`。

---

## 12. 文档索引

**ARM 资料包（`~/Desktop/ARM`）：**

| 文件 | 内容 |
|---|---|
| `AGENT-HANDOVER.md` | 整机交接（§13 定稿清单、§11 刻鱼鱼、红线、验证、恢复） |
| `浏览器GPU加速-修复记录-20261130.md` | Firefox 硬件加速：两层根因（OLD_NVIDIA 黑名单 + CIX EGL 选 ARM）、3 个用户级文件、修前/修后 about:support 与 CPU 对比 |
| `桌面GPU监视-20261130.md` | 桌面 Mali GPU 部件 + `mali-gpu-stat`：为什么是估算、安装/移动/回滚 |
| `桌面GPU部件/` | 部件源码副本（`org.radxa.maligpu/` + helper），配合 `scripts/12-install-gpu-widget.sh` 恢复 |
| `终端GPU监视-20261130.md` | 「系统监视器（终端）」= btop + GPU 分屏：组成、tmux 入口、指标口径、安装/回退 |
| `终端GPU监视/` | `mali-top` + `system-monitor.sh` + `sysmon.conf` + `btop-monitor.desktop` 源码副本 |
| `2026-11-06-变更记录.md` | 定稿全记录 + **§27~§45 后续变更（DP 副屏、NPU 重启用/1GB、v5 批量、11-30 浏览器 GPU、桌面/终端 GPU 风格定稿）** |
| `桌面与登录管理器-20261106.md` | SDDM/Breeze/X11 greeter、xorg.conf、事故复盘、§12 拖拽卡顿 |
| `OrionO6-系统配置-操作全记录.md` | 换源、输入法、桌面、TITAN V 驱动、CUDA、自编译 PyTorch、TTS、电源、音频 |
| `NVIDIA驱动安装说明.md` | 驱动重装与回滚 |
| `NPU/NPU.MD`、`NPU/cix-实测补记.md` | NPU 折腾史（ONNX 废 / `.cix` 可行）；顶部"已关闭"注记已过时，以本页为准 |
| `NPU-离线转写机.md` | 历史：基于 NPU 的批量转写机（已停用） |
| `语音转写-配置说明.md` | 历史：FireRedASR2 选型对比（未采用，实际用 Paraformer GPU） |
| `系统镜像备份-说明.md` | 备份/恢复（拆盘 RawCopy 流程） |
| `OrionO6-Waydroid-3D-操作全记录.md`、`Waydroid/` | Waydroid 2D 可用、3D 黑屏的全部证据与补丁 |
| `GPT-SoVITS-v5-批量加速-本机实测/` | v5 CFM 批量补丁实测（2.44×） |
| `Live2D_Export_20261127/` | 定稿模型 v3 + 制作流水线 + 预览 |
| `live2d-pet/docs/INDEX.md` | **桌宠项目文档入口**（`CHANGELOG-2026-11-30.md` 为最新变更）；活动版本在 `~/刻鱼鱼/live2d-pet/` |
| `~/Desktop/ARM/桌宠-文档/` | **桌宠全部 28 份 `.md` 的只读快照**（2026-11-29，保留相对路径；`README.md` 是快照索引、`项目README.md` 是原版 README；改文档请改 `~/刻鱼鱼/live2d-pet/`） |
| `刻鱼鱼-文档/` | `~/刻鱼鱼` 里 6 份文档的快照（含本文件） |

**刻鱼鱼本体（`~/刻鱼鱼`）：**

| 文件 | 内容 |
|---|---|
| `刻鱼鱼-改动记录.md` | 改动账（§36 迁 Linux 全记录，§36.20~36.26 运营优化） |
| `刻鱼鱼-交接文档.md` | 功能、流程、红线、故障处理、测试/构建 |
| `刻鱼鱼-功能总结.md` | 功能与**行为契约**（改行为前必读） |
| `Linux迁移说明.md` | Windows→Linux 端口/路径对照、性能实测 |

---

## 一句话总结

**这是 ARM 开源板，不是 PC：x86 程序跑不了；缺东西就找源码编译；NPU 只能走 `.cix`（且只给 2 GB）；
别开多实例、别动 torch 和 keqing 权重；DP 副屏认原生 DP；备份只能拆盘。**
