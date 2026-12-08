# 验收证据（2026-11-16）

> 📌 **历史文档**。当前状态见 [README](../README.md) 与 [docs/LED-2026-11-20.md](LED-2026-11-20.md)；文档索引 [INDEX.md](INDEX.md)。

> 每条都是"可复现的命令 + 实测输出"，不是口头结论。
> 复跑：`cd /home/radxa/刻鱼鱼/live2d-pet && .venv/bin/python tools/acceptance.py`

---

## 0. 一键验收

```bash
.venv/bin/python tools/acceptance.py
```

最近一次结果（**16/16**）：

```
PASS  sidecar /api/state / mind / chat(llm 0.8s) / perform(后端+前端 cheek 0.92)
PASS  打断 / sayline 预渲染 / content 新片 + 音频可取 / memory 可读 + 可压缩
PASS  表情不冻结 四通道 ranges=[0.011,0.010,0.014,0.017]  / 副屏窗口 1
```

> 说明：冻结检测会先把页面切到"中性 + 不看它"的状态、避开"对视害羞"的状态切换，测的才是待机微动；
> 判据是**四个通道都 >0.002**（只动一个不算活）。`PET_CDP_PORT` 可指向副窗口（如 9224）跑全量。

## 1. 接入（I0 / I3）

| 检查 | 命令 | 实测 |
|---|---|---|
| 随刻鱼鱼启动 | `systemctl --user restart keyuyu` | 重启后 :8123 / :8125 / :19487 全部监听 |
| 窗口自动出现 | `pgrep -fc "app=http://127.0.0.1:8123"` | 1 |
| 旧侧车自动替换 | 重启前后 `curl /api/whoami` | pid 2447057 / token 37ef0df8 → pid 2468089 / token 2c339811 |
| 窗口自愈 | kill 窗口后观察 | 修复后 **SIGKILL → 17.34s** 重开（修复前 43/104/132s）。两个根因都修了：单屏下旧的 `--window-position=2048,0` 拖慢映射；残质子进程让 watchdog 误判「窗口还在」|
| 停止不留孤儿 | `systemctl --user stop keyuyu` | Python 与 Chromium 均退出（stop() 先 SIGTERM 再 SIGKILL） |

截图：`docs/i0-plugin-start.jpg`、`docs/i3-auto-restart.jpg`

---

## 2. LLM 桥（I1，免 key）

```bash
curl -s -XPOST localhost:8123/api/chat -d '{"text":"你叫什么名字"}'
```

实测：

```json
{"reply":"刻晴，璃月七星里的玉衡星。你喊我刻鱼鱼也行。","source":"llm"}
```

- 走 `host.summarize` → Harness 已登录模型（`deepseek-flash`），**没有任何 API key**
- **总延迟 0.5~0.8 s**（没有流式输出，别叫「首字」；acceptance 断言 <5s）
- 桥只监听 127.0.0.1，且要求 `x-pet-token`（无 token 实测 403）

---

## 3. 心智（D0 / D1）

| 检查 | 命令 | 实测 |
|---|---|---|
| 状态可读 | `curl /api/mind` | `{"mood":{"valence":..,"energy":..},"activity":"watch","thought":"..."}` |
| 会自己想 | `POST /api/mind/tick` | thought 变化，mood 增量生效 |
| 没人时不调模型 | 拔掉/遮挡摄像头后观察 | `allow_llm=present`，只走规则 |
| 沉默优先 | 连续 tick | 非聊天发言间隔 120s（夜间 600s），`say` 默认 null |

---

## 4. 打断（D4）

```js
// 播放中 → POST /api/interrupt
{speaking:true, voices:1} → {speaking:false, voices:0, mouth:0.04}
```

---

## 5. 偷看（B1）

`|yaw|>0.5`（你没在看它）→ 视线转回用户 1.4s：

```
{mode:"notice", gaze:{x:0,y:0}, next:+16.8s}
```

---

## 6. 表情不冻结（B2）

连续采样 6 次、每次 400ms，四个参数通道的极差：

```
ranges=[0.011, 0.010, 0.014, 0.017]   # 四通道都 >0.002（只动一个不算活）
```

睡着时（eyeOpen<0.05）跳过抖眼皮，实测稳定在 0。

---

## 7. 表演链路（/api/perform）

```bash
curl -s -XPOST localhost:8123/api/perform -d '{"event":"close"}'
```

前端实测（CDP）：`cheek=0.87`、气泡「太、太近了啦！」、爱心/星星粒子、无 console 错误。
表演期间行为层让位（`holdFace`），不会被每帧覆盖。

截图：`docs/perform-close.jpg`

## 8. 每日问候

```bash
curl -XPOST localhost:8123/api/action -d '{"type":"sayline","id":"greet_day"}'
```

前端出气泡并播放预渲染音频（实测 speaking=true）；每天首次 `appear` 自动触发一次。
截图：`docs/greet-morning.jpg`

## 9. 稳定性（soak）

`tools/soak.py --minutes 20 --interval 30`，结果见 `state/soak.csv` / `state/soak.log`。

20 分钟、40 个样本（间隔 30s）：

**约 3 小时（04:23–07:21，静置跨夜→清晨，pid 97295 全程不变）**

| 指标 | 数值 |
|---|---|
| 视觉 fps | min 14.8 / max 15.7 / 平均 **15.1** |
| 采样 | 90 次（间隔 120s） |
| 断档/崩溃 | **0 次** |
| 侧车 RSS | 66.4 → **66.4 MB**（区间 65.2~66.7，峰值 66.7）——**净增长 0，无累计趋势** |

原始数据：`state/soak-180min-night.csv`（tester 独立核对：最长平台 76 样本、崩溃 0）

**90 分钟 / 90 个样本（01:11–02:41，间隔 60s，**静置**，pid 56281 全程不变）**

| 指标 | 数值 |
|---|---|
| 视觉 fps | min 14.8 / max 15.5 / 平均 **15.1** |
| 断档/崩溃 | **0 次** |
| 侧车 RSS | 80.5 → **80.8 MB（90 分钟 +0.3MB，基本完全平）** |

原始数据：`state/soak-90min-idle.csv`

> 与 60 分钟那轮（88.5→99.7，有我看护时的聊天/验收/测试活动）对比：
> **静置时几乎零增长，有活动时才出现台阶** → 进一步支持"分配器高水位"而非逻辑泄漏。

**60 分钟 / 60 个样本（22:33–23:33，间隔 60s，pid 全程 34941，0 崩溃）**

| 指标 | 数值 |
|---|---|
| 视觉 fps | min 14.8 / max 15.6 / 平均 **15.1** |
| 断档/崩溃 | **0 次** |
| 侧车 RSS | 88.5 → **99.7 MB**；其中 22:47–23:33 **平台 45 分钟不动** |
| 形状 | 台阶：91.9（10 样本）→ 97.6 → 99.7 后持平 |

原始数据：`state/soak-60min-2333.csv`

**95 分钟 / 95 个样本（07:01–08:36，间隔 60s）** — 原始数据归档在 `state/soak-95min.csv`
（`state/soak.csv` 会被后续轮次覆盖，所以引用归档文件）

| 指标 | 数值 |
|---|---|
| 视觉 fps | min 14.8 / max 16.2 / 平均 **15.14**（相机本身 15fps 上限） |
| 断档/崩溃 | **0 次**（sidecars=0 的样本为 0） |
| 进程数 | 全程 sidecar=1 / window=1 |
| 侧车 RSS | 65.4 → 82.1 MB，**95 分钟涨了约 17MB** |

> RSS 是缓慢上升的：可能是 Python 内存碎片/缓存，也可能有轻度泄漏。
> **没有证据说"无泄漏"**——要 24 小时采样才能判断是否平台化。
> 早先 20 分钟那次（`state/soak-20min.csv`）实测 **83.8 → 68.6 MB**（峰值 89.9，中途重启过侧车），
> 样本太短、且有重启，不足以作稳定性结论。

---

## 10. 自我活动（activity）

| activity | 表现 | 实测 |
|---|---|---|
| `read` | 视线压低偏侧、眼皮 0.85 | gaze (0.45,-0.33), eye 0.86 |
| `doze` | 眼皮 0.55 | eye 0.56 |
| `think` | 眼皮 0.95 | — |

截图：`docs/activity-read.jpg`

## 11. 新模型接入准备

模型制作中，已备好接入路径：

- `tools/model_check.py`：体检 moc3/贴图/动作组/表情/LipSync/参数，区分致命与降级
- 未知模型走默认排版（fill 0.94 / cy 0.52），`PET.pet.setLayout({fill,cx,cy})` 现场校准并持久化
- 参数不写死：无 `ParamMouthForm` 时自动改用 `ParamMouthUp/Down`（Mao 就是这样，修好后笑容才真实）
- 口型参数从 `model3.json` 的 `Groups.LipSync` 读取，不假定参数名

## 11.5 RSS 形状（阶梯，不是匀速泄漏）

两轮独立数据形状一致：**平台 10~28 个样本后一次台阶**，然后继续平台。

```
95 分钟：65.4 ─18样本─ 67.2 ─12样本─ 80.2 ─10样本─ 82.5 ─40+样本─ 82.1
60 分钟：88.5 → 90.6 → 91.8 ─10样本─ 97.6 → 99.7 ─10样本─ …
```

旁证：
- 连打 30 次 `/api/state` + 60 次 `/api/health`，RSS **delta 0**、线程数恒 39 → 不是 HTTP/线程栈
- `VmData ≈ 1.15GB` 而 `RSS ≈ 100MB`、`RssAnon ≈ 67MB` → 典型的分配器预留虚拟空间、按需占物理页
- `vision.py` 内部容器全部有界（`deque(maxlen=…)`），每帧只有小对象复制

**结论（已由对照组确认）**：glibc arenas / pymalloc 高水位，不是逐帧泄漏。
对照工具 `tools/tests/rss_controls.py`，报告 `docs/qa-rss-controls-2026-11-16.md`：
关视觉 Δ0、`MALLOC_ARENA_MAX=2` 后无台阶、audio ×5 Δ0。

**对照结论（tester 独立实验，2026-11-16 23:40–23:55）**：

| 实验 | 结果 |
|---|---|
| camera-off 10 分钟（`PET_CAMERA=/dev/video99`） | RSS **54.8 → 54.8MB，Δ0**，零台阶 |
| `MALLOC_ARENA_MAX=2` 10 分钟（相机开） | 预热一次到 82.7MB，之后 10 分钟全平，无后续台阶 |
| `/api/keyuyu_audio` ×5（分块后） | 每次 10.1MB，**RSS Δ0**，线程 39→39 |

**结论：分配器/视觉管线高水位，有上限，不是逐帧泄漏。**
视觉管线本身约 +28MB；默认 arena 比 `ARENA_MAX=2` 多约 17MB（99.7 vs 82.7）。
处理：插件侧车 env 已默认 `MALLOC_ARENA_MAX=2`（可用环境变量覆盖）。


对照实验：`PET_CAMERA=/dev/video99`（关视觉）与 `MALLOC_ARENA_MAX=2` 各跑 10 分钟比台阶高度。

## 11.8 实时语音链路（E1，2026-11-17 00:00 实测）

- `GET /api/tts?text=你好` → 200，74KB WAV，**2.6s**（:9880 存活）
- 浏览器完整链路：`fetch /api/tts` → `decodeAudioData`（1.52s）→ `playBuffer` → `speaking=true`，嘴部 `mouthOpen=0.36`
- 聊天到发声约 **2.5~3s**（TTS 合成占大头；气泡是立刻出现的）
- 截图：`docs/voice-live.png`

## 11.9 WLED 灯带（2026-11-20，**历史方案**，已被 11.97/11.98 取代）

> 完整说明：[`LED-2026-11-20.md`](LED-2026-11-20.md)

硬件：wuxx/WLED-Controller-S2（ESP32-S2，WLED 0.15.1）+ **7 个棱镜4Pro ARGB 扇（每扇 24 颗）**；
USB 只供电，控制全走 WiFi（设备 `4.3.2.1`，`WLED-AP`）。

```
/api/led → ok:true, count 144, frames 递增, device {pwr, maxpwr 8000}
设备状态（/json/state）与桥推送一致：bri、col 同步变化
/api/dsh → {"turn_open": true/false, "questions": 0, "approval": false, ...}
```

**结论与踩坑**：
- **实际数据链只到 144 颗（6 扇）**：持久 segment 二分点亮实测 `[132,144) 可见、[144,168) 不可见`；
  第 7 扇 ARGB 未接通 → 随机闪（硬件问题）。
- **通道顺序 `order=0 (GRB)`**：配成 RGB 会"发绿显示红"（摄像头实测：设备状态绿、灯显示红）。
- **HTTP 推送 > UDP 实时**：UDP 实时帧会失效或把设备锁死在 live 状态（灯卡色、`on:false` 都不灭）；
  改 HTTP 8fps + 60~90ms 过渡后设备状态与灯色一致。
- **低亮度抖动**：<70 会低 PWM 抖动 → 呼吸谷底 200。
- **`maxpwr` 太小会把呼吸幅度压没**（峰值被限幅器削回谷底）→ 8000。
- **摄像头判色不可靠**：机箱环境蓝光 + 白色散光罩过曝，只能辅助，最终以用户肉眼确认。

## 11.95 DSH 事件 → 灯（2026-11-20 最终版）

- **插件 `ctx.on('session/event')` 收不到**（插件作用域与 `ctx.root` 都试过），
  `sessions`/`agents` 注入后也是空列表 —— DSH 把会话放在 agent 作用域树里。
- 改用 **投影缓存轮询**：`~/.dsh/storages/session_projcache/sessions/<id>.json`
  （`turnBoundary` / `userQuestions` / `approvalState`），`server/dsh_watch.py` 每 500ms 读一次。
- 灯语：
  - `turn/start` → 暗白；`turn/end` → **绿色双闪 6 秒**
  - `ask_user_question` 激活 → **蓝色呼吸 0.6Hz**
  - `approval` pending → **红色快闪 4Hz**
  - 三类提示**任何时间全亮度**（峰 255、暗相 ≥140），不受夜间/呼吸影响。
- 已实测：`/api/dsh` 能读到 `turn_open` 变化；用户确认绿/蓝/红三色正常。

## 11.97 PetLED 固件 + USB 串口（2026-11-20 02:30）

- 固件：`firmware/pet-led/pet_led/pet_led.ino`（v1.1.0-serial），Arduino + Adafruit_NeoPixel，
  默认 GPIO38 / 144 颗 / GRB，内部 60fps 平滑过渡。
- 编译：`arduino-cli compile --fqbn esp32:esp32:esp32s3:USBMode=hwcdc,CDCOnBoot=cdc`
  → 981KB / 74% Flash，通过。
- 串口协议：`RGB r g b bri` / `OFF` / `STATE` / `PING`，115200；
  同时监听 USB CDC（原生口）与 UART0（COM 口/CH343）。
- 灯桥：`transport="serial"`（pyserial），`serial:"auto"` 优先 `/dev/ttyUSB*` 再 `/dev/ttyACM*`；
  无串口时只记 error，不影响桌宠其它功能（实测 `/api/led` 返回 error:"找不到串口…"）。
- 待硬件接好后的实测：烧写 → 串口 `PING`→`PONG` → `RGB 255 0 0 200` 出红光。

## 11.98 PetLED 固件实测（2026-11-21 02:45）

```
设备：ESP32-S3（COM 口 CH343, 1a86:55d3 → /dev/ttyACM0）
固件：PetLED v1.1.0-serial（FastLED 3.10.9, RMT5）
PING → PONG
STATE → {"on":true,"r":255,"g":150,"b":60,"bri":200,"count":144,"pin":38,"version":"1.1.0-serial"}
RGB 255 0 0 200 → OK
灯桥：transport=serial, ok=true, frames 递增
联动实测：难过→暖（夜间混色）/ 开心→粉 / 思考→蓝紫流动 (132,90,255) / 授权→纯红 255
用户验收：亮且稳
```

已知坑：原生 USB 口不稳（用 COM 口）；Adafruit_NeoPixel 栈溢出；FastLED 3.7.8 与 IDF5 RMT 冲突。

## 11.99 语音对话（2026-11-21 03:10）

- 麦克风：USB 阵列麦 `plughw:1,0`，16kHz 单声道；48k 会静音（设备限制）
- ASR：Paraformer `:6017`，实测环境音转写正常
- TTS：GPT-SoVITS `:9880`，`/api/tts` 返回 282KB wav
- 端到端：说话 → 识别（如"克谦，你好呀，我在这里"）→ LLM 回复（source=llm）→ 网页播报 + 口型
- **回声测试**：播放她的 TTS 时麦克风 RMS 1200 → 2635（确实收进去了）
- **防回声后**：触发对话后 14 秒新增自听记录 **0** 条；三层防护（服务端按 WAV 时长暂停、
  客户端播放通知、文本相似度过滤）
- 依赖端口：6017 / 9880 / 8125（keyuyu 栈）

## 11.999 全系统验收（2026-11-21 03:20）

```
acceptance.py     11/11 PASS + 4 SKIP（无调试口 / 静音时段）
test_led_effects  21/21 PASS
接口巡检           10/10 HTTP 200
ASR               她的 TTS → "刻晴，你好呀，我在这里。" ✅
TTS               1.7s wav ✅
防回声             3 轮对话新增自听 1/0/0（第 1 条是用户说话）
视觉               fps 15.1，有人 ✅
灯桥               serial 帧数递增 ✅
DSH                turn_open 正常 ✅
```

修复：摄像头节点按 sysfs 自动探测（不再写死 /dev/video3）；防回声补丢弃规则。

## 11.100 NPU 视觉后端（2026-11-29）

- 硬件：CIX zhouyi-v3 AIPU（`/dev/aipu`，KMD v6.0.1）
- 模型：`assets/npu/centerface.cix`，worker 子进程（`.venv-npu` + `libnoe`）
- 协议：Unix socket，`>III(w,h,len)+BGR` → `>I+JSON`
- 实测（Lena 512×288，无摄像头）：
  - NPU worker：初始化 0.4s，热身后 **25ms/帧**，1 张脸 score 0.8
  - CPU YuNet 对照：30ms/帧，1 张脸
- 切换：`PET_DETECTOR=auto|npu|cpu`；NPU 异常自动回退 CPU（实测定时逻辑）
- 自测：`tools/test_npu_vision.py` → ALL PASS
- 坑：heat 需乘 `scale/255` 还原；输入必须 uint8 RGB；空检测 postprocess 会崩

## 11.101 定稿模型 keyuyu + 后台页（2026-11-29）

- 模型：`web/models/keyuyu/`（原 purple_sword 改名）；窗口 `?model=keyuyu` 正常渲染（`docs/images/keyuyu-window.png`）
- 设置页模型列表：只有 keyuyu（刻鱼鱼）/ Hiyori / Mao
- 后台页：`http://127.0.0.1:8123/admin.html` 状态/心情/记忆管理/全部对话/灯带（`docs/images/admin-page.png`）
- 记忆接口：单条删除 / 清空全部 / 清空摘要 全部通过；保留上限 200
- 桌面「桌宠后台」双击 → 浏览器打开后台页

## 11.102 HUD 活动 + 内心话科幻长条（2026-11-29）

- HUD 时间旁粉色活动字：CDP 实测 `#activity="休息"`，`color: rgb(255,158,203)` ✅
- 角色下方 `#thought`：真实 mind tick 文本渲染、"科幻直角长条"形态（直角/霓虹边框/扫描线/均衡器）✅
- 行为：12 秒淡出；说话时让位；`window.PET.setThoughtStyle('')` 回默认 ✅
- 截图：`docs/images/pet-activity.png`、`docs/images/pet-thought.png`、`docs/images/thought-styles.png`

## 11.103 桌宠窗口调试期窗口化（2026-11-29）

- 窗口 `440×800` 窗口化启动（无 `--start-fullscreen`），可拖动/关闭 ✅
- 补窗看门狗仅启动后 5 分钟生效；手动关窗不自动弹回 ✅
- 恢复钉屏：`PET_WINDOW_FULLSCREEN=1`（864×1536 + 全屏）

## 12. B 站联动

```bash
curl -s localhost:8123/api/content/next
# → {"ok":true,"content":{"bvid":"BV1Kks366Ekj","title":"咋的？…","audio":"/api/keyuyu_audio?bvid=…"}}
```

前端实测：气泡「刚看完《…》……讲给你听。」、`speaking=true`、音源 1、嘴随音频张开。
截图：`docs/content-review.jpg`

## 13. 记忆

```bash
curl -s -XPOST localhost:8123/api/memory/summarize   # 强制压缩
curl -s localhost:8123/api/memory                    # {"summary":..., "turns":...}
```

压缩示例（真实输出）：把 20 轮测试对话压成
「用户反复问桌宠的名字…用户说自己今天有点累，之后多次深夜问在吗…」
召回示例：「你问我名字，还说自己累，后来凌晨五点还跑来问在不在。」

截图：`docs/memory-recall.jpg`

## 14. 久坐 / 跨天

- `server/presence_watch.py`：连续在座 50 分钟 → `sit_long`；零点在座 → `midnight`（每天一次）
- 实测（`PET_SIT_MIN=0.08` + `PET_FORCE_PRESENT=1`）：气泡「坐太久了，起来动一动吧。」、`speaking=true`
- 台词为预渲染，0 延迟、不调模型

## 15. 夜间静音

23:30–07:00：`behaviour.say()` 直接返回（闲聊、对视、微笑都不出声），
问候仍由服务端 `sayline` 每天一次。测试钩子 `PET_FORCE_QUIET=true` 实测无气泡。

## 16. 多模型一致性（Lead 自测）

| 模型 | LipSync 参数 | 缺失参数 | 笑眼 | 排版 |
|---|---|---|---|---|
| Mao | `ParamA` | 0 | 弯月（明显） | fill .94 / cy .52 |
| Haru | `ParamMouthOpenY` | 0 | 眯眼（轻微） | fill .94 / cy .52 |
| Hiyori | `ParamMouthOpenY` | 0 | 弯月（明显） | fill .96 / cy .52 |
| Wanko | `PARAM_MOUTH_OPEN_Y` | 0 | 弯月（明显） | **fill 1.80 / cy .58（已修）** |

四种都能渲染、能笑、口型参数识别正确。对照图：`docs/model-parity.png`

> Haru 的 EyeSmile 只是"眯眼"幅度小，用 A/B 截图确认参数确实生效（不是没接上）。

## 17. 气泡定位（Lead 自测）

气泡原来固定 `top:168px`，在 Hiyori/Mao 上会糊住脸。现按 `PET.pet.headY()` 贴头顶上方
（每模型 `HEAD_FRAC`：Mao .20 / Haru .12 / Hiyori .15 / Wanko .60），实测气泡落在帽子/头发上、脸完全露出。
截图：`docs/bubble-above-head.png`

## 18. 视觉停更保护

摄像头掉线或视觉线程挂掉 >3s → `present=false stale=true fps=null`（`vision_age` 显示停更多久，-1=从没画面）。
实测 `PET_CAMERA=/dev/video99`：页面零 console 错误。

## 19. 久别重逢 / emotion 兜底

- 离开 >4 小时再出现 → `long_time`（实测 5h 触发、10min 不触发）
- `{"type":"perform","emotion":"shy"}` → cheek 0.76 / eyeSmile 0.36 / mouthForm 0.36

## 20. 参数能力探测（P1 修复，含结论校正）

Cubism 的 `getParameterIndex('不存在的id')` 会返回"下一个空位"（实测 138）而不是 -1，
导致 caps 恒真、Mao 没有 `ParamMouthForm` 时走不到 MouthUp/Down 兜底。
改为查 `coreModel._parameterIds`；换模型时 `_idSet` 必须重置（否则 caps 串模型）。

**结论校正（tester 指出）**：Mao 默认 `ParamMouthUp=1`，也就是"默认嘴角就是上扬"。
所以正向 mouthForm 在修复前后画面都是 **0px** 变化——真正被修复的是：
1) caps/写入路径的正确性（不再往不存在的参数写）；2) **负向 mouthForm → 撇嘴**（97px，肉眼可见）。
另外加了偏置：正向 mouthForm 现在写 `MouthUp=1`（不会把嘴压平），"开心"主要靠 eyeSmile + cheek 表达。

## 21. HUD 可读性（P2 修复）

dusk 主题（18:00–22:30 默认）原来只有 **1.51:1**。改为深色药丸（0.68 黑）+ 白色粗体；
day/morning 用白色药丸（0.88）+ 深色字（旧的重复规则已删）。
均匀取样实测：**dusk 11.53:1**、**day 10.26:1**，都过 WCAG AA（4.5）。
截图：`docs/hud-dusk.png`

## 22. 工具链一致性（R4）

- 主实例 profile = `chromium`（与插件一致），副实例 `chromium-<name>`；所有窗口匹配带边界 `( |$)`，修掉 `chromium` 子串命中 `chromium-alt`
- `petctl open/start` 无 `PET_FORCE_OPEN=1` 时拒绝执行（防误开全屏盖住别的窗口），桌面菜单点选自动带
- `window_closed` 标记按实例区分；`--deny-permission-prompts` 清掉麦克风授权气泡

## 11.104 视觉预览 + C920 1080p（2026-11-30）

- 摄像头：C920 `046d:082d`，`/dev/video3`，UVC 1.00，USB2.0 枚举（bcdUSB=2.00，480Mbps）
- 采集默认 1920×1080（`PET_CAM_W/H`）、检测输入 960×540（`PET_DET_W`）
- 侧车内置预览：`GET /vision`（页面）、`/vision.jpg`、`/vision.mjpg`；桌宠跑着也能看
- 实测：视觉 15fps；NPU 检测 17.6ms/帧（15fps 只占 66ms 预算 26%）

## 11.105 摄像头 15fps 排查结论（2026-11-30）

- 驱动正常：`uvcvideo`/`uvc` 已加载，MJPG/H264/YUYV 均能出流
- 设备是 USB2.0（C920 本身规格），插 USB3 口也只协商 480Mbps —— 非驱动缺失
- 带宽不是瓶颈：1080p MJPEG 平均 224KB/帧 ×15fps ≈ 3.4MB/s；USB2 isoc 上限约 24MB/s
- 强制 `v4l2-ctl --set-parm=30` 驱动接受，但相机仍给 15fps；640×480 约 26fps
- 结论：相机固件对 720p/1080p 的帧率限制（Linux 上 C920 类已知现象）；桌宠 15fps 够用

## 11.106 faces2 误触发修复（2026-11-30）

- 现象：桌宠反复说「咦？还有别人在吗？」
- 原因：墙上画框里的人脸被 NPU 检出（score≈0.6、尺寸小），旧逻辑按"全部人脸数"计人数 → n≥2 → faces2 每 15s 触发
- 修复：人数只数"和主脸差不多近"的脸（`h >= max(主脸h*0.5, det_h*0.12)` 且 score≥0.55）；faces2 冷却 15→45s
- 验证：连续 60s n 恒为 1；90s WS 监听 0 条 sayline

## 23. 未验证 / 待人工确认

| 项 | 原因 |
|---|---|
| 设置页「桌宠」入口 | 自定义鲸鱼皮肤的侧边栏没有可点开的设置面板；`settings.section` 已注册且无 console 错误 |
| 麦克风链路 | 麦克风未到货；默认 `mic=0`，C920 内置麦可临时打开验证 |
| 24h 连续运行 | 只跑 25 分钟 soak（时间不够） |
