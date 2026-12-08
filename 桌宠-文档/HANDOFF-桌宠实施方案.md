# Live2D 副屏桌宠 · 实施方案与交接文档

> 📌 **历史文档**。当前状态见 [README.md](README.md) 与 [docs/LED-2026-11-20.md](docs/LED-2026-11-20.md)；文档索引 [docs/INDEX.md](docs/INDEX.md)。

> 文档版本：v1.1（2026-11-16）｜v1.1 增补 §9「与现有资产结合」
> 适用机器：Radxa Orion O6（`/home/radxa`），项目根目录 `/home/radxa/刻鱼鱼/live2d-pet`
> 读者：接手实现的 AI/人类协作者。**请先读完第 0、1、2 章再动手。**
> 状态：环境与可行性已实测完毕；渲染链路已验证；视觉原型 `server/vision.py` 已跑通；业务代码尚未开始。

---

## 0. 一页速览

**要做的东西**：一个常驻在**副屏（864×1536 竖屏、无触摸）**上的 Live2D 桌宠。它看不见你点它，只能"看见"你——用摄像头看你的位置、距离、表情，用麦克风听你说话和拍手，用时间感知早晚，用本地文件记住你。核心体验是**"它注意到你"**，而不是"你操作它"。

**技术形态**：
- 渲染：Chromium 全屏跑一个本地网页，`pixi.js 6` + `pixi-live2d-display 0.4 (cubism4)` + Live2D 官方样例模型。
- 感知：Python 进程读摄像头（OpenCV + YuNet 5 点人脸），WebSocket 以 15Hz 推状态给页面。
- 声音：页面内 `getUserMedia` + WebAudio（VAD、拍手、给 TTS 配音做口型）。
- 语音：本机 GPT-SoVITS（`127.0.0.1:9880`，刻鱼鱼声线）**预渲染**台词为 wav，播放 0 延迟。
- 记忆：`state/pet.json` 持久化好感度/心情/作息。

**范围**：做 A（视线与存在感）、B（表情镜像）、D（声音）、E（时间与环境）、F（养成与记忆）。
**不做 C（手部手势）**：挥手/比心/摸头/猜拳/拍立得全部搁置，原因见 §2.2。

---

## 1. 环境事实（已实测，勿重复怀疑）

| 项 | 实测值 | 备注 |
|---|---|---|
| 主机 | Radxa Orion O6，aarch64，12 核，15GiB 内存 | 空闲内存仅 ~2GiB，别装重货 |
| 系统 | Debian 12 (bookworm) | Python 3.11.2，Node 24.22.2 |
| 桌面 | KDE Plasma 5.27.5，**Wayland 会话**，XWayland 可用 | `DISPLAY=:1`，`WAYLAND_DISPLAY=wayland-0` |
| 主屏 | DP-4 2560×1440@60，缩放 1.25 → 逻辑 **2048×1152**，位于 `+0+0` | |
| 副屏 | DP-2 1920×1080@60，**旋转 90°**，缩放 1.25 → 逻辑 **864×1536**，位于 `+2048+0` | **无触摸**，这就是桌宠的舞台 |
| 摄像头 | Logitech C920，节点 **`/dev/video3`** | `/dev/video0~2` 是 CIX 硬件解码器，**不是摄像头**，别用 |
| 摄像头格式 | MJPEG 1280×720，实测读取约 **15fps** | YUY2 640×480 出过花屏，统一用 MJPEG |
| 麦克风 | C920 内置麦，ALSA card 2；系统走 PipeWire/Pulse | 页面 `getUserMedia` 可用 |
| 浏览器 | Chromium **128.0.6613.84**（`/usr/bin/chromium`） | 已有 WebGL（Mali），能跑 PIXI |
| 截图 | `spectacle -b -n -f -o /tmp/x.png` 可截全部屏幕 | 用于验收 |
| 语音合成 | GPT-SoVITS API `http://127.0.0.1:9880`，**4~8 秒/句** | 只适合预渲染，不适合实时反应 |
| 语音识别 | `http://127.0.0.1:6017/v1/audio/transcriptions`（OpenAI 兼容，FunASR） | 需确认服务在跑；GPU 比 CPU 快 5~27 倍 |
| GPU | Mali（`/dev/mali0`）+ NVIDIA TITAN V（12G，TTS 已占 6.5G） | TITAN V 可跑本地 LLM，但当前**没装** ollama |

**已复现的关键结论（务必遵守）**：

1. Chromium 在 Wayland 原生模式下**忽略 `--window-position`**，窗口会被居中到主屏。必须显式走 XWayland：
   ```bash
   chromium --ozone-platform=x11 --app=http://127.0.0.1:8123/ \
     --window-position=2048,0 --window-size=864,1536 --start-fullscreen \
     --user-data-dir=/home/radxa/.local/share/live2d-pet/chromium
   ```
   实测窗口落在 `864x1536+2048+0` 并全屏铺满副屏（已截图确认）。
2. YuNet 模型在 opencv_zoo 里是 **LFS 指针**，`raw.githubusercontent.com` 只会给 131 字节。必须用
   `https://media.githubusercontent.com/media/opencv/opencv_zoo/main/models/face_detection_yunet/face_detection_yunet_2023mar.onnx`。
3. 官方样例模型在 `Live2D/CubismWebSamples` 的 `Samples/Resources/` 下；`git clone --filter=blob:none --sparse` 后 `git sparse-checkout set Samples/Resources` 最省事。
4. Live2D **Core** 从 `https://cubism.live2d.com/sdk-web/cubismcore/live2dcubismcore.min.js` 取，可离线。

---

## 2. 范围

### 2.1 必做（本次目标）

| 组 | 名称 | 一句话 |
|---|---|---|
| **A** | 视线与存在感 | 它看着你；你不在它会睡；你回来它会醒 |
| **B** | 表情镜像 | 你笑它也笑；你打哈欠它也困 |
| **D** | 声音 | 拍手、说话、叫名字、用它自己的声音回你 |
| **E** | 时间与环境 | 白天/黄昏/深夜不同的它；久坐提醒 |
| **F** | 养成与记忆 | 好感度、心情、它记得你来过 |

### 2.2 明确不做（C：手部与手势）

挥手 / 比心 / 摸头 / 挡脸 / 猜拳 / 拍立得 / 剪刀手 **全部不做**。原因：

- MediaPipe 没有官方 Linux ARM64 wheel；
- 手部 21 点 ONNX 方案需要额外标定、误检高，性价比低；
- 用户明确表示不要。

**但保留扩展位**：协议里保留 `hand` / `hand_x` / `hand_y` 字段（恒为 `false/0.5/0.5`），未来接 NPU 手部模型时前端无需改协议。

### 2.3 不碰的东西

- 不要改 `/home/radxa/刻鱼鱼/` 下的任何文件（TTS/ASR 服务共用）。
- 不要装 Electron / MediaPipe / 大型 Python 依赖（内存只剩 ~2GB）。
- 不要动主屏的窗口规则、壁纸、Plasma 配置。
- 不要用 `/dev/video0~2`。

---

## 3. 体验设计

### 3.1 舞台

- 画布：CSS 视口 `864×1536`，渲染分辨率 `1080×1920`（devicePixelRatio 1.25）。
- 角色：竖屏立牌式构图，角色占画面高度 ~92%，脚底约在 `y=0.97H`，头顶留一点呼吸空间。
- 背景：不使用视频/大图，用 CSS 渐变 + 径向光 + canvas 粒子（省内存、可日夜换色）。
- HUD：极简。左上角时间 + 心情小点；右下角一个很淡的"呼吸光晕"。**不要**放摄像头预览、不要放按钮。
- 气泡：出现在头部上方，最大宽 560px，白底 70% 透明 + 模糊，4 秒淡出，同一时间只允许 1 条。

### 3.2 状态机

```
                 ┌──────────── absent（无人 >25s）────────────┐
                 │                                            │
   idle ⇄ notice（看向你）⇄ close（太近）                      │
     │  ⇅                                                    │
   shy（对视>4s）  happy（你笑/被夸）  surprised（拍手/多人）    │
     │                                                     sleepy（无人 25s）→ sleep（无人 90s）
     └──────────────── listening（你在说话）⇄ talking（它在说）┘
```

- 任何状态都允许被 `appear / disappear / clap / faces2 / sleep / wake` 打断。
- `talking` 时不再触发新台词，只更新表情。
- `sleep` 时被动事件（appear）优先于一切。

### 3.3 行为细则（实现时按这张表对齐）

> 所有"冷却"单位秒；"延迟"指检测到之后多久开始演，用来消除机械感。

| ID | 触发 | 表现 | 参数/动作 | 冷却 |
|---|---|---|---|---|
| A1 | 主脸在画面内 | 三段式跟随：眼珠跟 `focus`（自带缓动）→ 头补偏 → 身体最慢 | `focusController.focus(nx,ny)`；`beforeModelUpdate` 里叠加 `AngleX/Y`、`BodyAngleZ` | 持续 |
| A2 | 与"视线方向"重合 > 4s | 移开视线 1.5s（看向别处），再回来 | `focusController.focus(0.9, 0.3, false)` 1.5s | 8 |
| A3 | 你不在看它、但它偶尔偷看 | 每 20~40s 随机"偷看"你一眼 2s | 同上 | — |
| A4 | `size > 0.42` 且持续 1s（凑近） | 后仰 + 脸红 + 台词 `close` | `AngleY -= 6`、`Cheek=1` | 20 |
| A5 | `size < 0.12` 且持续 3s（太远） | 眯眼/招手式歪头 + 台词 `far` | `AngleZ += 5` | 30 |
| A6 | 无人 25s | 打哈欠 → 坐下/靠后 | 表情 `sleepy`，`EyeOpen` 缓降到 0.3 | 1 次 |
| A7 | 无人 90s | 睡着（闭眼、慢呼吸、`zzz` 粒子） | `EyeOpen=0`，气泡关闭 | 1 次 |
| A8 | `appear` 且此前在睡 | 1.2s 后揉眼睛、伸懒腰、问候 | 表情切 `happy`，动作 `Idle` 随机 | 10 |
| A9 | `n >= 2` | 惊讶 → 视线在两张脸之间来回 2 次 | 表情 `surprised`，台词 `faces2` | 15 |
| B1 | `smile > 0.55` 持续 0.6s | 0.4s 后回笑 + 爱心粒子 + 台词 `smile` | `MouthForm=0.8`，`Cheek=0.6`，表情 `happy` | 12 |
| B2 | `smile` 从 >0.5 掉到 <0.2 | 失落 1.5s（眉毛下垂） | 表情 `sad` | 20 |
| B3 | `pitch < -0.5` 且 `mouth_open` 大（打哈欠） | 1s 后跟着打哈欠 | 表情 `sleepy`，`MouthOpenY` 0→0.8→0 | 30 |
| B4 | 检测到"张嘴惊讶" | 0.3s 后愣一下再歪头 | 表情 `surprised`，`AngleZ += 8` | 15 |
| D1 | 麦克风电平突增（拍手） | 0.15s 后惊吓定格 0.5s，耳朵动 | `EyeOpen=1`、`AngleY += 5`，台词 `clap` | 3 |
| D2 | VAD 判定你在说话 | 闭嘴、歪头听、眼睛看你 | 状态 `listening`，`MouthOpenY=0` | — |
| D3 | 你说完 0.8s | 视情况回应（有语音则说话） | 状态 `talking` | — |
| D4 | 播放预渲染语音 | 口型 = 音频包络 | `ParamMouthOpenY = rms*1.1`（上限 0.9） | — |
| D5 | 叫名字"刻鱼鱼"（ASR） | 抬头 + 应答 | 台词 `name_called` | 10 |
| E1 | 06–11 点 | 晨间场景 + 问候 | 主题 `morning` | 1 次/天 |
| E2 | 12–17 点 | 午后场景 | 主题 `day` | 1 次/天 |
| E3 | 18–22 点 | 黄昏场景（暖橘） | 主题 `dusk` | 1 次/天 |
| E4 | 23–05 点 | 深夜场景（深蓝+星星），劝睡 | 主题 `night`，台词 `late_night` | 1 次/30min |
| E5 | 摄像头检测到"连续在座" > 50min | 提醒起身 | 台词 `sit_long`，气泡 | 50 |
| F1 | 任意正向互动 | 好感 +1（上限 100） | 写 `pet.json` | — |
| F2 | 每天第一次见面 | 问候 + 心情 +5 | 写 `pet.json` | 1 次/天 |
| F3 | 长期不见（>3 天） | "你终于回来了" | 台词 `long_absent` | 1 次/天 |
| F4 | 好感跨 20/40/60/80 | 解锁新台词/装扮描述 | 台词 `bond_xx` | 1 次 |

### 3.4 "像活的"规则（比功能更重要）

1. **反应延迟**：视觉事件 120~300ms，声音事件 150ms 内，不要 0 延迟。
2. **不要一直盯**：对视超过 4s 必须移开，否则会毛骨悚然（A2）。
3. **台词节流**：任意两句间隔 ≥12s；同一句 5 分钟内不重复；随机闲聊 45~90s 一次。
4. **静音时段**：23:30–07:00 只允许极短台词，其余闭嘴。
5. **微动作**：呼吸、眨眼、偶尔看别处、被吓到后耳朵抖——这些来自模型自带 physics，别用代码覆盖。
6. **负空间**：用户在专注时它应该安静（可用"连续 15 分钟无交互"进入低打扰模式）。
7. **随机性**：所有固定时间 ×(0.8~1.3)。

### 3.5 台词表（`web/voice/lines.json`）

| id | 文本 | 触发 |
|---|---|---|
| `greet_morning` | 早呀。今天的阳光，好像是为你准备的。 | E1 / 首次见面 |
| `greet_day` | 你来啦，我正好有点无聊。 | 白天见面 |
| `greet_dusk` | 天快黑了，今天辛苦了。 | E3 |
| `greet_night` | 这么晚还不睡？我陪你一会儿。 | E4 |
| `wake` | 唔……你回来了呀，我刚刚在打盹。 | A8 |
| `sleep` | 我先眯一会儿，有事叫我。 | A6/A7 |
| `appear` | 哦？有人来了。 | A8 兜底 |
| `disappear` | 诶，你去哪儿了…… | 离开 5s 后 |
| `close` | 太、太近了啦！ | A4 |
| `far` | 再靠近一点点嘛。 | A5 |
| `smile` | 你笑了，我也跟着开心。 | B1 |
| `clap` | 哇！吓我一跳。 | D1 |
| `faces2` | 咦？还有别人在吗？ | A9 |
| `stare` | 别、别这样一直看我…… | A2 |
| `name_called` | 嗯？叫我吗？ | D5 |
| `sit_long` | 坐太久了，起来伸个懒腰吧。 | E5 |
| `late_night` | 该睡了，明天见。 | E4 |
| `long_absent` | 你终于回来了，我等了好久。 | F3 |
| `idle_1` | 今天也要加油哦。 | 闲聊 |
| `idle_2` | 我在这里，一直都在。 | 闲聊 |
| `idle_3` | 摸鱼也要适可而止哦。 | 闲聊 |
| `idle_4` | 外面的风好像变凉了。 | 闲聊 |
| `bond_20` | 好像……越来越喜欢和你待在一起了。 | F4 |
| `bond_40` | 你今天看起来心情不错。 | F4 |

> 语气参考 `/home/radxa/刻鱼鱼/刻晴设定.txt`（傲娇、要强、偶尔露馅），但**不要**照搬原神设定文本。

---

## 4. 技术架构

### 4.1 数据流

```
┌────────────┐   MJPEG 720p   ┌──────────────┐  15Hz JSON   ┌─────────────────┐
│ C920 摄像头 │ ─────────────► │ vision.py    │ ───────────► │  WS :8124       │
│ /dev/video3 │                │ (YuNet 人脸)  │              │  server/app.py  │
└────────────┘                └──────────────┘              └────────┬────────┘
                                                                     │ WS
┌────────────┐   ┌──────────────┐   ┌─────────────────────────────────▼────────┐
│ 麦克风      │──►│ getUserMedia │──►│ Chromium @ 副屏 864×1536 (kiosk)         │
│ (C920)     │   │ WebAudio     │   │  PIXI + pixi-live2d-display + 行为状态机  │
└────────────┘   └──────────────┘   └──────────────────────────────────────────┘
┌────────────┐   ┌──────────────┐              ▲
│ GPT-SoVITS │──►│ 预渲染 wav    │──────────────┘  <audio>/WebAudio
│ :9880      │   │ voice/*.wav  │
└────────────┘   └──────────────┘
```

- **不做的**：不用 Electron，不用 Node 服务端，不用前后端框架。
- 页面由同一个 Python 进程的 `http.server` 提供静态文件（同源，免 CORS）。

### 4.2 目录结构（`/home/radxa/刻鱼鱼/live2d-pet`）

```
live2d-pet/
├─ run.sh                  # 一键启动（见 §4.9）
├─ stop.sh
├─ config.json             # 全局配置（见 §4.8）
├─ HANDOFF-桌宠实施方案.md   # 本文档
├─ server/
│  ├─ app.py               # HTTP 静态 + WS + 状态融合 + 控制 API  ← 待写
│  ├─ vision.py            # 摄像头视觉（已有原型，见 §4.5）
│  ├─ presence.py          # 存在感融合（摄像头 + 空闲时间）      ← 待写
│  └─ store.py             # pet.json 读写                        ← 待写
├─ web/
│  ├─ index.html           # ← 待写
│  ├─ style.css            # ← 待写
│  ├─ app.js               # 启动、PIXI、主循环                    ← 待写
│  ├─ pet.js               # Live2D 封装 + 参数映射                ← 待写
│  ├─ behaviour.js         # 状态机 + 台词调度 + 事件表             ← 待写
│  ├─ effects.js           # 粒子 / 气泡 / 主题                   ← 待写
│  ├─ audio.js             # 麦克风 VAD / 拍手 / 口型              ← 待写
│  ├─ net.js               # WS 客户端                            ← 待写
│  ├─ vendor/              # ✅ 已下载 pixi/live2d/cubismcore
│  ├─ models/              # ✅ 已下载 Mao / Haru / Hiyori / Wanko
│  └─ voice/               # 预渲染 wav + lines.json + manifest.json ← 待生成
├─ assets/models/
│  └─ face_detection_yunet_2023mar.onnx  # ✅ 已下载
├─ tools/
│  ├─ prerender_voice.py   # 调 9880 批量生成台词                  ← 待写
│  ├─ cdp.mjs              # 用 CDP 截图/读 console（调试用）      ← 待写
│  └─ fetch_models.sh      # ✅ 已写：复现下载（稀疏克隆 + LFS 正确地址）
└─ state/
   └─ pet.json             # 运行时持久化
```

**已下载、不要重复下载**：
- `web/vendor/`：`pixi.min.js`(6.5.10)、`cubism4.min.js` / `cubism4.js`(pixi-live2d-display 0.4.0)、`live2dcubismcore.min.js`
- `web/models/`：Mao(4.2M)、Haru(4.2M)、Hiyori(4.8M)、Wanko(792K)
- `assets/models/face_detection_yunet_2023mar.onnx`
- `.venv/`：Python 3.11 + `opencv-python-headless 5.0` + `numpy 2.4.6` + `websockets`

### 4.3 协议

#### WebSocket（`ws://127.0.0.1:8124`）

**服务端 → 客户端，15Hz：**

```json
{"type":"state","t":1794754894.06,"present":true,"n":1,
 "x":0.47,"y":0.70,"size":0.28,"yaw":0.15,"pitch":0.24,"smile":0.59,
 "hand":false,"hand_x":0.5,"hand_y":0.5,"motion":0.004,
 "idle":3.2,"fps":15.2,"theme":"dusk"}
```

| 字段 | 类型 | 含义 |
|---|---|---|
| `present` | bool | 是否有人在（已含 1.5s 宽限） |
| `n` | int | 人脸数 |
| `x` / `y` | 0..1 | 主脸中心，**已镜像**（0=屏幕左，1=屏幕右） |
| `size` | 0..1 | 脸高/画面高 ≈ 距离，`>0.42` 算凑近 |
| `yaw` / `pitch` | -1..1 | 头部偏转（鼻子相对眼距归一化） |
| `smile` | 0..1 | 嘴角宽度/眼距，**经个人基线校准** |
| `motion` | 0..1 | 画面运动能量 |
| `idle` | 秒 | 桌面空闲时间（无键鼠） |
| `theme` | string | `morning/day/dusk/night` |

**服务端 → 客户端，事件（即时、低频）：**

```json
{"type":"event","name":"appear","t":1794754894.06}
```
`name ∈ {appear, disappear, faces2, clap, speech_start, speech_end, name_called}`

> 说明：`clap` / `speech_*` 由页面音频模块检测，**页面本地处理**，不回传服务端；服务端事件只来自摄像头。

**客户端 → 服务端：**

```json
{"type":"hello","model":"Mao","version":1}
{"type":"report","audio_level":0.3,"speaking":false}
```

#### HTTP（`http://127.0.0.1:8123`）

| 方法 | 路径 | 用途 |
|---|---|---|
| GET | `/` | 页面 |
| GET | `/api/state` | 当前视觉快照（调试） |
| GET | `/api/pet` | 持久化状态 |
| POST | `/api/pet` | 更新持久化状态（`{"affinity":+1}`） |
| GET | `/api/config` / PUT | 读/写 `config.json` |
| POST | `/api/action` | 远程触发：`{"type":"say","line":"clap"}`、`{"type":"expression","name":"happy"}`、`{"type":"state","name":"sleep"}` |
| GET | `/api/tts?text=...` | 实时 TTS 代理（转发 9880，返回 wav） |
| GET | `/api/debug` | `{vision_fps, ws_clients, last_event, uptime}` |

`/api/action` 是**无人值守验收的关键**：不用真的对着摄像头笑，就能触发所有表现。

### 4.4 前端要点

**加载顺序**（`index.html`）：
```html
<script src="vendor/live2dcubismcore.min.js"></script>
<script src="vendor/pixi.min.js"></script>
<script src="vendor/cubism4.min.js"></script>
<script src="net.js"></script>
<script src="pet.js"></script>
...
```

**PIXI 初始化**：
```js
const app = new PIXI.Application({
  view: canvas, resizeTo: window, autoDensity: true,
  resolution: Math.min(window.devicePixelRatio, 1.5), // 1080×1920
  backgroundAlpha: 0, antialias: true, powerPreference: "high-performance",
});
```

**模型加载与排布**：
```js
const model = await PIXI.live2d.Live2DModel.from(`models/${id}/${id}.model3.json`,
                                                   { autoInteract: false });
model.anchor.set(0.5, 0.5);
model.scale.set(s);                      // s = 视口高 × 0.92 / model.height
model.position.set(W / 2, H * 0.55);     // 每模型可微调（config.models[id].offsetY）
```

**🎯 视线（核心，别用错 API）**：

- ❌ `model.focus(x, y)` 会 `atan2` 归一化成**单位向量**，眼睛永远偏到最大，不要用。
- ✅ 用 `model.internalModel.focusController.focus(nx, ny)`，`nx/ny ∈ [-1,1]`，内部自带 accel 缓动（`MAX_SPEED` 弹簧），并且会自动叠加
  `EyeBallX/Y = focus`、`AngleX/Y = focus*30`、`BodyAngleX = focus*10`（见 `cubism4.js` 的 `updateFocus()`）。
- 系统给的 `x,y` 映射：`nx = clamp((x-0.5)*2*1.15)`，`ny = clamp(-(y-0.5)*2*1.10)`；
  叠加 `yaw/pitch` 时只用 30% 权重，避免和弹簧打架。

**自定义参数钩子**（务必用这个，才能在动作播放时也不被覆盖）：
```js
model.internalModel.on("beforeModelUpdate", () => {
  const core = model.internalModel.coreModel;
  core.setParameterValueById("ParamMouthOpenY", mouth);
  core.setParameterValueById("ParamMouthForm", smile * 0.9);
  core.setParameterValueById("ParamCheek", cheek);
  core.setParameterValueById("ParamEyeLOpen", eyeOpen);
  core.setParameterValueById("ParamEyeROpen", eyeOpen);
  core.addParameterValueById("ParamAngleX", headLagX);   // 叠加，不覆盖动作
});
```
> `beforeModelUpdate` 在动作/表情/物理**之后**、`coreModel.update()` 之前触发，是唯一正确的覆盖点。
> 覆盖前请先用 `core.getParameterIndex(id) >= 0` 判断参数是否存在（Hiyori/Wanko 没有表情文件，参数也可能缺；缺失时跳过，不要抛错）。

**表情映射**（已按 exp3 参数推测，**首次运行需肉眼确认**）：

```jsonc
// Mao
{"neutral":"exp_01","happy":"exp_04","smile_eyes":"exp_02","closed":"exp_03",
 "sad":"exp_05","blush":"exp_06","curious":"exp_07","angry":"exp_08"}
// Haru
{"neutral":"F01","smile":"F01","surprised":"F02","sad":"F03","worried":"F04",
 "happy":"F05","surprised2":"F06","blush":"F07","sad2":"F08"}
```
- Hiyori / Wanko 无表情文件 → 走"纯参数"路径（`MouthForm`/`Cheek`/`EyeSmile`）。
- 动作组统一是 `Idle` 与 `TapBody`，`model.motion("TapBody")` 随机播一个即可。

**逐模型排布建议（先按此值跑，再看截图微调）**：

| 模型 | 观感 | scale 系数 | y 位置 |
|---|---|---|---|
| Mao | 猫耳少女，表情最全，**默认选它** | 1.00 | 0.55H |
| Haru | 校服少女，动作最全 | 1.00 | 0.55H |
| Hiyori | 待机动作最多，无表情 | 1.05 | 0.55H |
| Wanko | 小狗，小型，适合抱着玩 | 0.75 | 0.60H |

### 4.5 视觉服务要点（`server/vision.py`，已有原型）

现状：能跑，15fps，输出 §4.3 的 state 字段。**默认走 CPU YuNet**；NPU 版 SCRFD 已跑通、可作为可选后端（`vision.backend`），见 §10。**待改进**：

1. **微笑基线校准**：现在的 `(嘴角宽/眼距 - 0.5)/0.55` 对侧脸偏高（实测静息 0.59）。改成
   - 启动后 60s 内取 `ratio` 的 20 分位数作为个人基线 `b`；
   - `smile = clamp((ratio - b*1.06) * 3.2)`；
   - 基线存 `state/pet.json`，跨会话复用。
2. **帧率**：当前 15fps 是相机读取上限（720p MJPEG）。若需更高，试 640×480@30；不强求。
3. **多脸**：已实现（`n`），但 `faces2` 事件 15s 冷却，别刷屏。
4. **手部字段**：保留 `hand=false / hand_x=0.5 / hand_y=0.5`，**不实现检测**（§2.2）。
5. **调试**：`python server/vision.py --debug /tmp/vdbg` 会把带标注的帧写到 `/tmp/vdbg/vision.jpg`（需先 `mkdir -p`）。
6. **退出**：现在 Ctrl-C 会 `terminate called without an active exception`，`stop()` 里要 `cap.release()` + `join()`。

### 4.6 音频要点（`web/audio.js`）

- `getUserMedia({audio:{deviceId: <C920>, echoCancellation:false, noiseSuppression:false, autoGainControl:false}})`
- 设备枚举：`navigator.mediaDevices.enumerateDevices()` 找 label 含 `C920`；找不到就用 `default`。
- `AnalyserNode` fftSize 1024，每 16ms 取 RMS → `level 0..1`（用 `20*log10` 压缩，静音底噪映射到 0）。
- **VAD**：`level>0.08` 持续 300ms → `speech_start`；静音 800ms → `speech_end`。
- **拍手**：`level>0.35` 且 60ms 内上升 >0.25，且前 300ms 平均 <0.05 → `clap`，冷却 3s。
- **口型**：TTS 播放走 `AudioBufferSourceNode → AnalyserNode → destination`，每帧取 RMS 写 `ParamMouthOpenY`（上限 0.9）。
- 需要 Chrome 参数：`--autoplay-policy=no-user-gesture-required --use-fake-ui-for-media-stream`。

### 4.7 语音预渲染（`tools/prerender_voice.py`）

```bash
POST http://127.0.0.1:9880/tts
Content-Type: application/json
{
  "text": "早呀。今天的阳光，好像是为你准备的。",
  "text_lang": "zh",
  "ref_audio_path": "/home/radxa/刻鱼鱼/GPT-SoVITS-engine/keqing2026/ref/keqing-ref.wav",
  "prompt_lang": "zh",
  "prompt_text": "——说出你想要的报酬吧，因为那是你应当收取的。",
  "speed_factor": 0.88,
  "sample_steps": 32
}
```
- **参数必须和刻鱼鱼一致**（`speed_factor 0.88` / `sample_steps 32` / `cfg 1.3`），否则音色会飘。
- 每句 4~8 秒，24 句约 2~3 分钟；**串行**跑，别并发（会挤爆显存）。
- 输出 `web/voice/<id>.wav` + `web/voice/manifest.json`（含 `dur`，用 `wave` 模块读）。
- 已存在且时长 >0.5s 的文件跳过（可断点续跑）。
- 前端播放：`fetch('/voice/x.wav') → decodeAudioData → 播放`；播不到就只显示气泡（静默降级）。
- **不要**在聊天模式外调用实时 `/tts`（4~8s 延迟会毁掉节奏）。

### 4.8 配置与持久化

`config.json`：
```json
{
  "display": {"x": 2048, "y": 0, "w": 864, "h": 1536},
  "model":  {"id": "Mao", "scale": 1.0, "offsetY": 0.0},
  "camera": {"device": "/dev/video3", "width": 1280, "height": 720},
  "voice":  {"enabled": true, "tts_url": "http://127.0.0.1:9880",
             "ref_audio": "/home/radxa/刻鱼鱼/GPT-SoVITS-engine/keqing2026/ref/keqing-ref.wav",
             "prompt_text": "——说出你想要的报酬吧，因为那是你应当收取的。"},
  "behaviour": {"line_gap": 12, "chatter": [45, 90], "sleep_after": 90,
                "wake_after": 1.2, "quiet_hours": [23.5, 7.0]}
}
```

`state/pet.json`：
```json
{
  "affinity": 12, "mood": 0.6, "energy": 0.8,
  "first_met": 1794000000, "last_seen": 1794750000,
  "total_minutes": 320, "smile_baseline": 0.42,
  "counts": {"smile": 3, "clap": 1, "greet": 2},
  "daily": {"2026-11-16": {"minutes": 95, "greets": 1}}
}
```
> 写入要**原子**（写临时文件 + `os.replace`），防止断电损坏。

### 4.9 启动与窗口

`run.sh` 职责：
1. `cd` 到项目根，检查 `.venv`、模型、语音是否就绪（缺了就打印提示，不自动下）。
2. 启动 `server/app.py`（后台），等 `http://127.0.0.1:8123/api/state` 通。
3. 启动 Chromium（**必须带 `--ozone-platform=x11`**）：
   ```bash
   chromium --ozone-platform=x11 --app=http://127.0.0.1:8123/ \
     --window-position=2048,0 --window-size=864,1536 --start-fullscreen \
     --user-data-dir=/home/radxa/.local/share/live2d-pet/chromium \
     --no-first-run --no-default-browser-check \
     --autoplay-policy=no-user-gesture-required --use-fake-ui-for-media-stream \
     --disable-features=Translate --disable-session-crashed-bubble
   ```
4. 写 pid 到 `state/*.pid`；`stop.sh` 只杀这些 pid（**别用 `pkill -f chromium`**，会误杀用户浏览器）。

开机自启：`~/.config/autostart/live2d-pet.desktop`（`Exec=/home/radxa/刻鱼鱼/live2d-pet/run.sh`，`X-GNOME-Autostart-Delay=8`）。

### 4.10 运行时保护

- 摄像头被占用（比如别的程序）→ 页面要显示"摄像头离线"的软提示，不崩。
- WS 断开 → 前端 3s 重连，期间模型进入"发呆"。
- 页面崩溃 → `run.sh` 加 watchdog（每 30s 检查 `/api/state`，两次失败重启）。
- 内存告急 → 只允许 1 个 Chromium 实例；渲染分辨率上限 1.5 DPR。

---

## 5. 里程碑（可并行分派）

> 每个窗口认领一个 P，互不越界。**P0 必须先完成**，其余可并行。

| 里程碑 | 内容 | 产出 | 依赖 | 验收 |
|---|---|---|---|---|
| **P0 骨架** | 静态服务 + WS + 前端加载模型 + 全屏窗口 + `run.sh` | `server/app.py`、`web/index.html`、`app.js`、`pet.js`(骨架)、`net.js`、`run.sh` | — | 副屏亮起模型；`/api/state` 有数据；模型转头跟人 |
| **P1 视线/存在** | A1–A9，`behaviour.js` 状态机 | `behaviour.js`、`presence.py`、`store.py` | P0 | 人走开 90s 睡着，回来会醒；凑近会后仰 |
| **P2 表情镜像** | B1–B4、微笑基线校准、表情标定（截图确认 8 张表情） | `vision.py` 校准、`pet.js` 参数映射 | P0+P1 | 对镜头笑 → 它回笑；`/api/action` 能逐个触发表情 |
| **P3 声音** | D1–D5：VAD、拍手、口型、语音预渲染、名字唤醒 | `audio.js`、`tools/prerender_voice.py`、`web/voice/` | P0（D5 依赖 ASR 服务） | 拍手有反应；放 wav 时口型同步 |
| **P4 场景/时间** | E1–E5：四套主题、久坐提醒、`idle` 融合 | `effects.js`、`style.css`、`presence.py` | P0 | 改系统时间可看到主题切换（或 `config` 强制） |
| **P5 养成/记忆** | F1–F4：`pet.json`、好感度、跨天问候、长期不见 | `store.py`、`behaviour.js` | P1 | 重启后好感度保留；改 `last_seen` 触发 `long_absent` |
| **P7 语音对话** | L3（ASR 唤醒）+ DeepSeek LLM + 实时 TTS（先文字后语音） | `audio.js`、`server/brain.py` | P3、P5 | 说"刻鱼鱼"它应答；答句 ≤40 字 |
| **P8 B 站联动** | L4：轮询 `library.json`、播 `review.wav`、口型 + 按句滚动 | `server/keyuyu.py` | P3、P7 | 刻鱼鱼跑完一期，副屏能开口讲 |
| **P6 打磨/部署** | 自启、watchdog、性能、截图验收、README | `run.sh`、`~/.config/autostart/`、`README.md` | P1–P5（P7/P8 可后置） | 重启机器 30s 内自动出现桌宠 |

**建议分派**：窗口 A 做 P0+P1（主心骨），窗口 B 做 P2，窗口 C 做 P3，窗口 D 做 P4+P5，最后统一做 P6。

---

## 6. 验收（命令级）

```bash
cd /home/radxa/刻鱼鱼/live2d-pet

# 1) 视觉服务
.venv/bin/python server/vision.py --seconds 5 --debug /tmp/vdbg   # 应打印 state JSON，fps≥12

# 2) 服务端
./run.sh &            # 或 .venv/bin/python server/app.py &
curl -s localhost:8123/api/state | head
curl -s localhost:8123/api/debug

# 3) 远程演出（无人值守验收）
curl -s -XPOST localhost:8123/api/action -d '{"type":"expression","name":"happy"}'
curl -s -XPOST localhost:8123/api/action -d '{"type":"say","line":"clap"}'
curl -s -XPOST localhost:8123/api/action -d '{"type":"state","name":"sleep"}'

# 4) 截图确认副屏
spectacle -b -n -f -o /tmp/shot.png
python3 -c "import cv2;i=cv2.imread('/tmp/shot.png');cv2.imwrite('/tmp/pet.png',i[:,2560:3640])"
# 打开 /tmp/pet.png 肉眼确认：模型铺满竖屏、无黑边、气泡可读

# 5) 性能
top -b -n1 | head -15        # chromium 渲染 + python 视觉，CPU 合计 < 120%，内存 < 1.2G
```

---

## 7. 已知坑

1. **Chromium 原生 Wayland 忽略 `--window-position`** → 必须 `--ozone-platform=x11`（已验证）。
2. `--start-fullscreen` 需要窗口先在目标屏上；`--window-position` 与 X11 一起用才生效。
3. **摄像头是 `/dev/video3`**；`/dev/video0~2` 是 cixdec，打开会报 "Not a video capture device"。
4. YUY2 640×480 出花屏；统一 `-input_format mjpeg`。
5. YuNet 必须走 `media.githubusercontent.com`，否则拿到 LFS 指针。
6. `model.focus(x,y)` 是单位向量，别用来做幅度控制（见 §4.4）。
7. 参数覆盖只能在 `beforeModelUpdate` 里做，否则被动作覆盖。
8. `pkill -f chromium` 会误杀用户自己的浏览器，PID 文件管理。
9. KWin 重启后 XWayland 窗口可能回主屏，`run.sh` 要能重放。
10. 内存只剩 ~2GB：任何新进程都要先看 `free -h`。
11. 语音服务和刻鱼鱼共用，**别同时并发请求**，别改它的配置。
12. Live2D 样例模型是个人使用许可；Cubism Core 是专有许可（个人/小规模免费），**不要商用**。
13. `spectacle` 截图是全屏拼接的 3640×1920，副屏要按 `x>=2560` 裁。
14. 页面长时间运行（>8h）注意 WebGL 上下文丢失：监听 `webglcontextlost`，重载页面。

---

## 8. 附录

### 8.1 已下载资源

| 资源 | 路径 | 大小 |
|---|---|---|
| pixi.js 6.5.10 | `web/vendor/pixi.min.js` | 460K |
| pixi-live2d-display 0.4.0 (cubism4) | `web/vendor/cubism4.min.js` / `cubism4.js` | 120K / 225K |
| Live2D Cubism Core | `web/vendor/live2dcubismcore.min.js` | 207K |
| Mao / Haru / Hiyori / Wanko | `web/models/<name>/` | 4.2/4.2/4.8/0.8M |
| YuNet 2023mar | `assets/models/face_detection_yunet_2023mar.onnx` | 233K |

### 8.2 参考项目与许可

| 项目 | 用途 | 许可 |
|---|---|---|
| [pixi-live2d-display](https://github.com/guansss/pixi-live2d-display) | 渲染底座 | MIT |
| [CubismWebSamples](https://github.com/Live2D/CubismWebSamples) | 样例模型 | Live2D 样例模型许可（个人免费） |
| [Live2D Cubism Core](https://www.live2d.com/sdk/cubism/) | 运行时 | 专有，个人/小规模免费 |
| [Open-LLM-VTuber](https://github.com/Open-LLM-VTuber/Open-LLM-VTuber) | 语音对话参考架构 | MIT |
| [AIRI](https://github.com/moeru-ai/airi) | 待机/情绪设计参考 | MIT |
| [VPet](https://github.com/LorisYounger/VPet) | 养成系统参考 | LGPL-3.0 |

### 8.3 需要你（用户）决定的事

> **2026-11-16 更新**：用户已定「**除手部手势外全都要**」，即 A/B/D/E/F + P7 语音对话 + P8 B 站联动。
> 下面只剩默认模型一项待定，其余按 §9 的建议执行。

1. **默认模型**：Mao（猫娘，表情最全）/ Haru / Hiyori / Wanko？（未定，先按 Mao 跑）
2. ~~声线~~ → 已定：沿用刻鱼鱼（`keqing-ref.wav` + 对应 prompt_text）。
3. ~~叫名字~~ → 已定：用 `:6017`，服务未起时自动跳过 D5。
4. ~~实时聊天~~ → 已定：走 DeepSeek（`api.deepseek.com/v1`，`deepseek-chat`），key 复用刻鱼鱼配置。

### 8.4 协作约定

- 只改自己里程碑列出的文件；共享文件（`app.js`/`behaviour.js`/`config.json`）改动前先看 `git status`（若已初始化 git）。
- 每个里程碑完成时，在 `state/progress.md` 追加一行：`P? | 完成项 | 验收命令 | 截图路径`。
- 不要提交 `state/pet.json`、`.venv/`、`chromium/` 用户数据目录。
- 遇到与本文档矛盾的事实，**以实测为准**，并回写本文档。

---

## 9. 与现有资产结合（v1.1 增补）

> 结论先行：**副屏上的这个"人"，就是刻鱼鱼的身体。**
> 声音、人格、素材、语音输入全部复用 `~/刻鱼鱼`；但**宠物不依赖它存活**，服务挂了就降级成"哑巴宠物"，不许崩。

### 9.1 可复用资产（已实地核对）

| 资产 | 位置 | 当前状态 | 怎么用 |
|---|---|---|---|
| 刻晴音色 TTS ×2 | `:9880` / `:9881`（GPT-SoVITS api_v2） | ⚠️ 2026-11-16 03:45 时**未运行** | 预渲染台词 + 实时对话 |
| 参考音频 | `~/刻鱼鱼/GPT-SoVITS-engine/keqing2026/ref/keqing-ref.wav` | ✅ | 定调，**不要换** |
| 参考文本 | `——说出你想要的报酬吧，因为那是你应当收取的。` | ✅ | 必须与参考音频配对，换文本音色会飘 |
| 合成参数 | `speed_factor 0.88`、`sample_steps 32`、`cfg 1.3`、`ttsPause 0.55` | ✅（刻鱼鱼调好的） | 预渲染照抄；实时可降 `steps 16` |
| 语音识别 | `POST http://127.0.0.1:6017/v1/audio/transcriptions`，`GET /health` | ⚠️ 未运行 | 唤醒词 + 语音输入 |
| 人格提示词 | `~/刻鱼鱼/deepseek-harness-master/packages/plugin/keyuyu/lib/host/prompt.js` 的 `KEQING_PERSONA` | ✅ | 改成"桌宠版" system prompt |
| LLM | `https://api.deepseek.com/v1`，`chatModel: deepseek-chat`，key 在 `.dsh-src-run/keyuyu/settings.json`（600） | ✅ | 聊天模式 |
| B 站素材 | `.dsh-src-run/keyuyu/library.json` + `audio/<bvid>.<kind>.wav`（1.5 GB） | ✅（有历史数据） | "讲给你听" |
| 自启范式 | `~/.config/systemd/user/keyuyu.service` + `~/.config/autostart/keyuyu-console.desktop` | ✅ | 照抄结构 |
| 机器事实 | `~/Desktop/ARM/AGENT-HANDOVER.md`、`桌面与登录管理器-20261106.md` | ✅ | 别踩的坑都在里面 |

> ⚠️ **调试语音时先把服务拉起来**（约 40 秒，占 8 GB 显存）：
> `cd ~/刻鱼鱼 && ./启动刻鱼鱼.sh --no-browser`
> 只验证宠物、不需要声音时**不要起**，省显存。

### 9.2 四条结合线

#### L1 声音（对应 P3，必做，风险最低）

- 预渲染 24 句 → `web/voice/*.wav`，参数照抄 §9.1；**同一引擎 + 同一参考音频 = 开口就是刻鱼鱼**。
- 双实例轮流发（`:9880`/`:9881`），串行、按原序拼接，接缝 5ms 淡入淡出（照抄 `tts-gptsovits.js` 的做法）。
- 降级：TTS 不在 → 只出气泡文字，**不报错、不转圈**。

#### L2 人格（P0 定基调，P3 落地）

- 复制 `KEQING_PERSONA` 到 `web/voice/persona.md`，改三处：
  1. 删掉"替用户看 B 站"的差事，改成"你住在一块竖着的屏幕里，通过摄像头看得见人，听得见声音，动不了"；
  2. 保留"凛娇、先结论后理由、不客套"的语气规则（这是刻晴的辨识度）；
  3. 加一条约束："**每次只说 1~2 句，不超过 40 字**"（口播和气泡都放得下）。
- 24 句台词按这个人格手写，**不要用 LLM 现生成**（不稳定、要联网、还慢）。

#### L3 语音输入（P7）

```
页面 VAD → 2~4s 片段（16k 单声道 wav）
  → POST :6017/v1/audio/transcriptions  (multipart: file, model=paraformer)
  → {"text": "..."}          实测 73× 实时，0.1~0.3s
```
- 命中唤醒词（`刻鱼鱼`/`刻晴`/`喂`/`在吗`）→ 唤醒 + 应答。
- 未命中且处于聊天模式 → 当作对话输入。
- 降级：6017 不在 → 只用拍手/说话检测（不需要 ASR）。

#### L4 B 站内容联动（P8，最有画面感）

> 消费级场景：**刻鱼鱼在浏览器里看完一期视频，副屏上的刻晴开口讲给你听。**

- 轮询 `library.json` 的 `mtime`（30s 一次，变了才处理）。
- 找到新增的 `status=done` 且未播过的视频 → 气泡"新的一期看完了，要听吗？"（或直接播，看配置）。
- 播放 `audio/<bvid>.review.wav`（**直接读文件，不走 19487 的 `/api/keyuyu/audio`，那条路由要 token**）。
- 播放时：口型同步（`ParamMouthOpenY` 跟随包络）+ 气泡按句滚动（若有 `audio/<bvid>.review.json` 分段文件，没有就按 4.6 字/秒估算）。
- 已播记录写进 `state/pet.json` 的 `heard: [bvid...]`，不重复播。
- 中断：有人说话/拍手/离开 → 淡出停止，下次再问。
- 加分：播完后用 LLM 生成一句"刻晴式吐槽"（≤40 字）。

### 9.3 明确不结合的东西

| 不结合 | 原因 |
|---|---|
| 做成 DSH 插件（`@keyuyu/dsh-pet`） | 宠物要独立窗口、独立生命周期、崩溃自恢复；插件随 Harness 重启而被带走，且要跟着 2.5 GB 源码树重建。**复用服务即可，不必复用进程。** |
| NPU | 已按官方 FAQ 关闭并清理（`blacklist-aipu`），实测 5~20 GFLOPS，跑不动。别再提。 |
| 宠物自己拉起 TTS/ASR | 占 8 GB 显存 + 4.6 GB 内存，会和刻鱼鱼抢资源。**用现成的，没有就降级。** |
| Waydroid 跑安卓桌宠 | 3D 已撞墙，不必再试。 |
| 读 `settings.json` 里的 B 站 Cookie | 与本项目无关，只读 `apiKey` 一项（且只在需要 LLM 时读）。 |

### 9.4 服务编排与自启

新增 `~/.config/systemd/user/live2d-pet.service`（照抄 keyuyu 的结构）：

```ini
[Unit]
Description=Live2D 副屏桌宠
After=graphical-session.target keyuyu.service
PartOf=graphical-session.target
Wants=keyuyu.service        # 只"想要"，不是"需要"：keyuyu 挂了宠物照跑

[Service]
Type=oneshot
RemainAfterExit=yes
ExecStart=/home/radxa/刻鱼鱼/live2d-pet/run.sh
ExecStop=/home/radxa/刻鱼鱼/live2d-pet/stop.sh
TimeoutStartSec=120
TimeoutStopSec=30

[Install]
WantedBy=graphical-session.target
```

- **焦点冲突**：登录后 `keyuyu-console.desktop` 会弹 Konsole + 浏览器。宠物窗口是全屏的，可能抢焦点。处理：
  1. 宠物延迟 8~15 秒启动（`ExecStartPre=/bin/sleep 10`）；
  2. 给宠物窗口加 KWin 规则：`skiptaskbar=true`、`nofocus`/"防止抢焦点"、`keepabove=false`（全屏已经够）；
  3. 若仍抢，启动后用 `xdotool` 把焦点还给主屏窗口（**本机没装 xdotool**，需要 `sudo apt install xdotool`，或改用 KWin 规则）。
- **KWin 效果**：本机已关掉 9 个 GL 特效（`kwinrc`），全屏不透明窗口不会触发模糊，性能无额外负担。

### 9.5 资源预算与降级矩阵

| 组件 | 内存 | 说明 |
|---|---|---|
| Chromium kiosk（1080×1920） | 400~600 MB | 单实例，禁止再开第二个 |
| `server/app.py` + `vision.py` | 250~400 MB | OpenCV 已装好 |
| 合计 | **< 1 GB** | 刻鱼鱼全开时内存会紧，宠物要能活 |

| 故障 | 宠物行为 |
|---|---|
| TTS 未启动 | 只出气泡；`/api/debug` 标记 `voice: down`；不重试轰炸 |
| ASR 未启动 | 关闭语音输入，拍手/说话检测仍然有效 |
| 摄像头被占用 | 进入"发呆"状态，只做时间/养成，不崩 |
| WS 断开 | 3s 重连；期间模型待机 |
| Chromium 崩溃 | `run.sh` 的 watchdog 30s 内重启 |
| `library.json` 读不到 | 关闭 B 站联动，不影响主体 |

### 9.6 里程碑调整（覆盖 §5）

| 里程碑 | 内容 | 依赖 |
|---|---|---|
| P0~P5 | 同 §5 | — |
| **P7 语音对话** | L3 + LLM + 实时 TTS（先气泡后语音，允许 5~8s 延迟） | P3、P5 |
| **P8 B 站联动** | L4：轮询 library、播 review、口型+按句滚动 | P3、P7 |
| P6 打磨/部署 | 最后做，含 §9.4 的 unit 与焦点处理 | 全部 |

**建议**：P7 的 LLM 与 TTS 都走"先出字、后出声"，把 8 秒的合成延迟藏在气泡先到的体验里；如果实测首包 >3s，就退化为一句话 + 预渲染垫话（"嗯……"）。

### 9.7 安全与隐私

- 摄像头常开：副屏左下角加一个很小的红点 + "CAM" 字样（可关），并在 `config` 里提供 `camera.enabled`。
- `apiKey` 只读不写、不落日志、不进 URL（放 `Authorization` 头）。
- 麦克风音频只在内存里停留 <5s，不发外网（ASR 是本地 6017）。
- 不要把 `settings.json`、`library.json` 提交到任何仓库。

---

## 10. 附：NPU 跑摄像头（2026-11-16 更新：**SCRFD 已跑通**）

> 结论先说：**NPU 做人脸检测是可行的，官方模型库里有 SCRFD（带 5 关键点），实测在 O6 上工作正常**。
> 但它的价值是"把 CPU 让出来 + 小脸更准"，不是"更快"——整条链路比 CPU YuNet 还慢一点。
> 是否接进宠物，由 P0 完成后决定（见 10.6）。

### 10.1 环境（已验证）

| 项 | 状态 |
|---|---|
| `/dev/aipu` | ✅ 在，`aipu` 模块已加载，1.2 GHz |
| 驱动包 | `cix-drivers-dkms 0.2.2-1`；`cix-npu-driver` **未安装**（它只含 `aipu.ko`，且是 6.6.89-cix-build-generic） |
| 用户态 | `cix-noe-umd 3.1.2`（`libnoe.so`）、`cix-npu-onnxruntime 1.2.0`、`task-cix-npu 0.3.10` |
| 缺失库 | **`libaipudrv.so` 不存在**，`libnoe` 运行时要它 → 软链到 `/usr/share/cix/lib/onnxruntime/libaipu_driver.so` 即可（两者同一套 `aipu_*` 符号） |

### 10.2 社区资料（按有用程度）

| 资料 | 要点 |
|---|---|
| [Radxa 论坛：cixbuild tpcc 报错](https://forum.radxa.com/t/converting-model-to-npu-tpcc-error/30238) | `cixbuild` 只能在 **x86_64** 跑；`tpcc_*.bin` 缺失是工具链/目标不匹配；给出可用的 YOLO `.cfg` 模板 |
| [Orange Pi 6 Plus NPU 指南（同款 CD8180/Z3）](https://github.com/visorcraft/orange-pi-6-plus-npu/blob/main/INFERENCE.md) | NOE C API 全流程、**`noe_create_job` 传 NULL 会 segfault** 的 ABI 坑、量化公式 `q=round(x*scale-zp)`、`f=(q+zp)/scale`、Z3 目标名 `X2_1204MP3` |
| [极术社区：基于此芯 P1 部署 SCRFD + ArcFace](https://community.aijishu.com/ailab/models/1230000000505202) | **官方文档级教程**，明确写了"radxa 提供预编译 scrfd.cix"，且在 Orion O6 上实测"NPU 与 CPU 结果一致" |
| [CIX AI Model Hub](https://modelscope.cn/models/cix/ai_model_hub_25_Q3) | 预编译 `.cix` 模型库，含 Face_Detection / Face_Recognition / Pose / OCR / CLIP |
| [Radxa 论坛：ZhouyiExecutionProvider 缺 onnx 库](https://forum.radxa.com/t/missing-onnx-library-for-zhouyiexecutionprovider/26918) | `OPERATOR_PATH=/usr/share/cix/lib/onnxruntime/operator/` |

### 10.3 三条路线的最终结果

| 路线 | 结果 |
|---|---|
| **A. YuNet + ORT EP** | ❌ `DepthwiseConv` 不被支持，编译直接失败（YuNet 是深度可分离卷积） |
| **B. CenterFace `.cix`** | ❌ 能加载、NPU 真在算，但输出量化标度被压缩（概率 1.0 只解成 0.214），真实画面阈值 0.05 才出框且是错的。**弃用** |
| **C. SCRFD `.cix` + libnoe** | ✅ **跑通**：正确检出、5 关键点准确、官方样图 6 张脸 score 0.903 |
| D. cixbuild 自编译 | ❌ x86 only + cp310，本机不可用；且 Z3 后端不支持 attention 类算子 |

### 10.4 SCRFD 实测数据

```bash
cd assets/npu/scrfd
LD_LIBRARY_PATH=$PWD/../lib:/usr/share/cix/lib .venv/bin/python ...
```

| 指标 | 数值 |
|---|---|
| 模型 | `scrfd.cix`（4.9 MB，SCRFD_2.5G，输入 1×3×640×640） |
| 纯 NPU 推理 | **4.2 ms**（官方标称）/ 实测同量级 |
| 整条周期（letterbox + 前处理 + forward + 解码 + NMS） | **13.7 ms** |
| 官方样图 `test1.JPEG` | 6 张脸，score 0.903，关键点标准（双眼 51px 间距、鼻/嘴角位置正确） |
| 真实室内帧（1280×720，侧脸） | 1 张脸，box [815,452,889,583]，与 YuNet 的 [820,443,76,137] 吻合 |
| 量化 | 输入 S8 scale=128（即喂 `(x-127.5)/128`）；输出 scores U8、bbox/kps S8 |

### 10.5 和现在的 CPU 方案比

| | CPU YuNet | NPU SCRFD |
|---|---|---|
| 单次 | 6.7 ms（仅检测） | 13.7 ms（全周期） |
| CPU 占用 | 约 10% 单核 | 更低（卷积在 NPU） |
| 关键点 | 5 点 | 5 点（更准） |
| 小脸/侧脸 | 一般 | **明显更好**（SCRFD 就是为 WIDER FACE 小脸设计的） |
| 依赖 | 只要 OpenCV | `libnoe` + `libaipudrv.so` 软链 + `LD_LIBRARY_PATH` |
| 崩溃风险 | 低 | libnoe 是 C++ 库，异常会带崩进程（官方文档也提到退出时 `pure virtual method called`） |

**判断**：现在 15fps、12 核空闲，速度不是瓶颈；SCRFD 的真正价值是**小脸召回**（你在桌前偏头、离得远时更稳）和**把 CPU 让出来**。
如果接，建议做成 `vision.backend = "cpu" | "npu"` 的可选项，并且 **NPU worker 跑在独立子进程**（libnoe 崩了不影响主服务）。

### 10.6 复现步骤

```bash
cd /home/radxa/刻鱼鱼/live2d-pet

# 1) libnoe 运行时需要的旧库名（只需一次）
mkdir -p assets/npu/lib
ln -sf /usr/share/cix/lib/onnxruntime/libaipu_driver.so assets/npu/lib/libaipudrv.so

# 2) 模型与 demo（已下好）
#    assets/npu/scrfd/{scrfd.cix,scrfd_npu.py,helpers.py,inference_npu.py}

# 3) 跑（仓库里已备好 demo）
LD_LIBRARY_PATH=$PWD/assets/npu/lib:/usr/share/cix/lib \
  .venv/bin/python tools/npu_scrfd_demo.py --image /tmp/cam720.jpg
# 或直接抓摄像头：
LD_LIBRARY_PATH=$PWD/assets/npu/lib:/usr/share/cix/lib \
  .venv/bin/python tools/npu_scrfd_demo.py --camera
```

`Scrfd` 的最小用法：

```python
sys.path += ['assets/npu', 'assets/npu/scrfd']
from scrfd_npu import Scrfd
s = Scrfd('assets/npu/scrfd/scrfd.cix')      # conf_thres=0.48, iou=0.4
boxes, kpss = s.detect(bgr_frame)            # boxes: (n,5) [x1,y1,x2,y2,score]
```

> 坑：`helpers.py` 顶部 `from skimage.transform import SimilarityTransform` 会在没装 scikit-image 时报错，
> 但只做人脸检测用不到它，改成 try/except 即可（已改）。

### 10.7 遗留文件

```
assets/npu/scrfd/scrfd.cix + scrfd_npu.py + helpers.py + inference_npu.py   4.9 MB  ✅ 可用
tools/npu_scrfd_demo.py                                                     ✅ 可直接跑的 demo
assets/npu/centerface.*                                                     ~17 MB  ❌ 弃用
assets/npu/lib/libaipudrv.so                                               软链
.venv-npu/                                                                 独立环境（ORT+libnoe+cv2）
```
