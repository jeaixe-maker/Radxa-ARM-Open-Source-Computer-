# 刻鱼鱼 · 副屏桌宠

> 📍 **位置：`~/刻鱼鱼/live2d-pet`**（2026-11-29 从 `~/Desktop/ARM/live2d-pet` 迁入，与 keyuyu 同目录）。
> 插件设置 `petDir`、桌面图标、文档路径都已同步；移动目录后需要重启 keyuyu 让插件重读设置。

她是**刻鱼鱼插件的一部分**：随 Harness 启动，用 Harness 已登录的模型思考，用刻鱼鱼的声音说话。
默认以 **440×800 窗口**出现在当前屏幕（调试期不钉死）；有副屏时可设 `PET_WINDOW_FULLSCREEN=1` 钉到副屏全屏（864×1536）。

---

## 2026-11-29 变更摘要（模型 / NPU 视觉 / 后台页）

- **模型定稿**：`keyuyu`（原 purple_sword，2026-11-27 最终版 v3）接入并改名；设置页模型列表只保留 **keyuyu / Hiyori / Mao**
- **NPU 视觉**：人脸检测跑在 NPU（centerface.cix，纯推理 7.3ms），`PET_DETECTOR=npu` 强制，失败自动回退 CPU
- **桌宠后台**：`http://127.0.0.1:8123/admin.html`（状态 / 心情 / 语音 / 记忆管理 / 全部对话记录 / 灯带），桌面图标「桌宠后台」
- **桌面图标**：「桌宠后台」→ 一键打开后台页
- **记忆管理**：对话单条删除 / 清空全部 / 清空摘要；对话保留 40 → 200 条
- **HUD**：时间旁粉色活动字（休息/看视频/读书/思考/打盹…）；角色下方**科幻直角长条**显示内心话（`/api/mind` 的 thought，12 秒淡出）
- **窗口不钉死**：调试期桌宠窗口化（440×800，可拖动关闭）；以后要钉副屏设 `PET_WINDOW_FULLSCREEN=1`
- 详细记录：[`docs/CHANGELOG-2026-11-29.md`](docs/CHANGELOG-2026-11-29.md)

## 2026-11-21 变更摘要（灯带）

- 灯带控制器从 **WLED-Controller-S2（ESP32-S2）改为 ESP32-S3 + 自研 PetLED 固件**
- 控制方式从 WiFi HTTP/UDP 改为 **USB 串口**（COM 口 CH343 → `/dev/ttyACM0`）
- 固件：`firmware/pet-led/`（FastLED 3.10.9，GPIO38，144 颗，GRB，内部平滑过渡）
- 灯桥：`server/led.py` 新增 `transport="serial"`；`state/led.json` 已切换
- 已验证：三原色摄像头实测正确、亮且稳；旧板子的闪烁/偏色确认为供电与 WLED 固件问题
- 详情：[`docs/LED-2026-11-20.md`](docs/LED-2026-11-20.md)、[`firmware/pet-led/README.md`](firmware/pet-led/README.md)

## 视觉后端（NPU / CPU）

人脸检测默认 **NPU**（CIX zhouyi-v3，`centerface.cix`，约 25ms/帧），失败自动回退 CPU（YuNet，约 30ms）。

```bash
PET_DETECTOR=npu    # 当前已强制 NPU（插件启动侧车时写死，失败才回退 CPU）
PET_DETECTOR=auto   # 自动：优先 NPU
PET_DETECTOR=npu    # 只用 NPU（失败则视觉不可用）
PET_DETECTOR=cpu    # 只用 CPU
```

- NPU worker：`server/npu_detect_worker.py`（`.venv-npu` + `libnoe`，Unix socket 通信）
- 自测（不需要摄像头）：`.venv/bin/python tools/test_npu_vision.py`
- 细节：[`PLAN-NPU视觉后端.md`](PLAN-NPU视觉后端.md) 末尾「实现记录」

### 摄像头分辨率（C920 1080p）

| 环境变量 | 默认 | 说明 |
|---|---|---|
| `PET_CAM_W` / `PET_CAM_H` | **1920 / 1080** | 采集分辨率（C920 1080p） |
| `PET_DET_W` | **960** | 检测输入宽（高按比例，16:9 → 960×540；再 letterbox 到模型 640） |

实测（本机 C920 走 USB2）：**采集 15 fps（相机/USB 限制，1080p 和 720p 都是 15）**，
NPU 检测 1080p/960 输入 **~17.6 ms/帧**，算力远没吃满（15fps 只有 66ms 预算的 1/4）。
想要更高帧率只能换 USB3 口/相机；20fps 目标下 15fps 视觉也够用。

### 视觉预览（看桌宠在看什么）

侧车自带实时预览（**桌宠跑着也能看**，同一个摄像头）：

- 浏览器：`http://127.0.0.1:8123/vision`（绿框人脸、红点 5 关键点、左上角 fps/分辨率/检测尺寸）
- 单帧：`http://127.0.0.1:8123/vision.jpg`；视频流：`http://127.0.0.1:8123/vision.mjpg`
- 截图：`docs/images/vision-preview.jpg`
- 独立版（侧车没起/不想占用侧车时）：`.venv/bin/python tools/vision_live.py --size 1920x1080 --det 960x540`
  → `http://127.0.0.1:8099/`（注意：摄像头同一时间只能一个进程独占）

## 快速开始

```bash
# 正常使用：什么都不用做，登录桌面后 keyuyu.service 会自动拉起她
systemctl --user status keyuyu

# 手动重启（改完插件/侧车代码后）
systemctl --user restart keyuyu

# 只调试桌宠（不碰 Harness）
cd /home/radxa/刻鱼鱼/live2d-pet
./run.sh              # 起服务 + 副屏窗口
./run.sh --no-window  # 只起服务
./stop.sh             # 停
```

---

## 结构

```
keyuyu.service → Harness :19487
 └─ @keyuyu/dsh-keyuyu 插件
     ├─ 鱼塘 / 总结 / TTS / ASR（原有）
     └─ PetHost（lib/host/pet/）
         ├─ Bridge :8125   POST /complete → host.summarize（免 key）
         ├─ spawn: python server/app.py
         │     ├─ :8123 页面 + API
         │     ├─ :8124 WebSocket 状态流
         │     ├─ vision.py  摄像头 → 状态（15fps）
         │     ├─ mind.py    心智（20~45s 醒一次）
         │     └─ store.py   好感度 / 对话记忆
         └─ spawn: chromium 副屏全屏
```

**分层原则**：插件管生命周期与模型；Python 管感知与心智；浏览器只管把状态画出来。

---

## 接口

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/api/state` | 视觉快照（present/n/size/yaw/smile/theme） |
| GET | `/api/mind` | 她的内心状态（mood/activity/thought） |
| POST | `/api/mind/tick` | 立刻让她"想"一次（调试） |
| POST | `/api/chat` | 文字对话 → `{reply, perform, source}` |
| POST | `/api/perform` | 按事件演一次（规则/LLM） |
| POST | `/api/interrupt` | 打断当前语音 |
| GET | `/api/tts?text=` | 实时 TTS（转发 :9880） |
| POST | `/api/asr` | 语音转写（转发 :6017，`?ext=wav` 可指定格式） |
| GET | `/api/whoami` | 侧车身份（插件用来判断"是不是我拉起的"） |

插件侧另注册了 `/api/pet/status|start|stop`（需要宿主授权）。

---

## 语音对话（USB 麦克风）

接 USB 阵列麦（ALSA `plughw:1,0`），**直接说话即可**，无需唤醒词：

```
麦克风 → VAD 切句 → Paraformer ASR(:6017) → 桌宠 LLM → 气泡 + GPT-SoVITS 语音(:9880) + 口型
```

- 服务端模块：`server/voice.py`；接口 `GET /api/voice`、`?enable=0/1`、`POST /api/voice/playback`
- **防回声**：她说话时麦克风暂停（服务端按 TTS 时长暂停 + 客户端通知 + 文本相似度过滤），
  实测播报后 14 秒内 0 条自听记录
- 依赖服务：ASR `:6017`、TTS `:9880`、LLM 桥 `:8125`（随 `keyuyu` 启动）
- **刻鱼鱼页面播放合成语音时也会联动**：桌宠按**真实音量**对口型（停顿闭嘴）+ 麦克风暂停（防收回声瞎回复），见 `docs/CHANGELOG-2026-11-30.md`
- 详细说明：[`docs/VOICE-2026-11-21.md`](docs/VOICE-2026-11-21.md)

## 设置

存在 `<DSH_HOME>/keyuyu/settings.json`（插件设置页「桌宠」小节）：

| key | 默认 | 说明 |
|---|---|---|
| `petEnabled` | true | 随刻鱼鱼启动 |
| `petModel` | Mao | Mao / Haru / Hiyori / Wanko |
| `petScreen` | 2 | 副屏序号 |
| `petHttpPort` / `petWsPort` / `petBridgePort` | 8123/8124/8125 | 端口 |
| `petMind` | harness | 心智来源 |

---

## 灯带（ESP32-S3 自研固件 · USB 串口直控）

> 历史 WLED 方案（WLED-Controller-S2）已弃用：UDP 实时不可靠、配置复杂。
> 现在换成 **ESP32-S3 + 自研 PetLED 固件**，电脑通过 **USB 串口**直接发颜色，不依赖网络。

- 固件：`firmware/pet-led/`（Arduino，GPIO38、144 颗、GRB、平滑过渡）
- 接线：`GPIO38 → DIN`、`GND ↔ 灯带 GND ↔ 5V 电源 GND`、灯带 5V 接**独立电源**
  （144 颗全白约 4A，不能从开发板取电——这是之前闪烁的根因）
- 接线图：[docs/images/board-wiring-esp32s3.jpg](docs/images/board-wiring-esp32s3.jpg)
- 烧写：**用 COM 口（CH343）**，`tools/flash_petled.sh /dev/ttyACM0`（原生 USB 口链路不稳，别用）
- **已验证（2026-11-21）**：串口 `PING→PONG`、`RGB→OK`，灯桥 `ok=true` 帧数递增，用户确认"亮且稳"
- 串口协议（115200）：`RGB r g b bri` / `OFF` / `STATE` / `PING`

```bash
# state/led.json（当前）
{"transport": "serial", "serial": "auto", "count": 144, "fps": 8}
# 「COM」口（CH343）→ /dev/ttyUSB0；「USB」口（原生）→ /dev/ttyACM0；auto 自动挑
```

- 固件细节与接线：[`firmware/pet-led/README.md`](firmware/pet-led/README.md)
- 灯语/联动/踩坑：[`docs/LED-2026-11-20.md`](docs/LED-2026-11-20.md)
- 旧 WLED 板仍可用：`{"transport":"http","host":"4.3.2.1"}`（保留兼容）

## DSH 事件 → 灯语

DSH 把会话派生状态写进持久化投影缓存（`~/.dsh/storages/session_projcache/sessions/<id>.json`），
宠物侧车**直接轮询这个文件**（`server/dsh_watch.py`，500ms），绕开插件作用域限制：

| DSH 状态 | 灯语 | 时长 |
|---|---|---|
| `turnBoundary.openTurnStartSeq` 有值（一轮开始） | 暗白（在干活） | 到回合结束 |
| 变成 `null`（**这一轮结束，该你了**） | **绿色双闪 6 秒**，全亮 255 | 6s |
| `userQuestions.questions.active` 非空（**她在问你**） | **蓝色呼吸** 0.6Hz，全亮 255 | 600s 或到你回答 |
| `approvalState` 出现 pending（**需要你授权**） | **红色快闪** 4Hz，全亮 255 | 300s 或到你决定 |
| 久坐 `sit` | 橙色慢闪 | 20s，每 5 分钟 |
| 预留 `error` | 橙色快闪 | 8s |

优先级：`approval(50) > question(40) > error(30) > turn_end(20) > sit(15) > thinking(10)`。

**亮度铁律**：三类 DSH 提示（授权/提问/回合结束）**任何时候都是最亮**——
不受夜间模式、呼吸、暗场影响；峰值 255、暗相不低于 140，节奏温和不狂闪。

> 为什么不用插件 `ctx.on('session/event')`：DSH 的会话事件按 agent 作用域派发，
> profile 级插件既收不到事件、也看不到 sessions/agents（都返回空）。投影缓存是文件，任何进程都能读。

## 夜间与静音

- **23:30–07:00 默认静音**：服务端不播 B站内容/久坐提醒，行为层也不主动说话；
  只有问候、零点提醒、唤醒白名单例外。
- 可调：`PET_QUIET_START` / `PET_QUIET_END`（小时，可带小数），`PET_FORCE_QUIET=1` 强制静音（测试用）。
- 聊天不受影响——你说话她照样回。

## 聊天页

`http://127.0.0.1:8123/chat.html`：文字聊天，**刷新会补回最近 20 轮**（`/api/chat/history`）。
麦克风按钮只在 `?mic=1` 且浏览器支持时出现。

## 桌宠后台（网页）

`http://127.0.0.1:8123/admin.html` —— 一个页面看全：

- **状态**：视觉 / 主题 / 静音时段 / B站联动 / 久坐 / 灯带
- **心情**：心情值（含表情判定）/ 精力 / 好感 / 当前活动 / 内心话（2.5s 刷新）
- **语音 / 配置**：语音对话开关、麦克风、最近听到/回复
- **记忆管理**：对话轮数、摘要水位、记忆摘要；压缩记忆 / 清空摘要
- **灯带**：在线状态、帧数、当前模式；色块手动试灯、关灯
- **说过的话**：**全部对话记录**（按时间正序，带 #序号与 月-日 时:分），每条可单独删除（✕）或「清空全部对话」清测试数据；页面内可直接发消息；存储保留最近 200 条

截图见 [`docs/images/admin-page.png`](docs/images/admin-page.png)。

## 控制入口（不依赖插件设置页）

桌面图标：

- **「桌宠后台」** → `tools/open_admin.sh` → 浏览器打开 `http://127.0.0.1:8123/admin.html`（调试用）
- **「桌宠控制」** → `petctl.sh menu`（状态/开关/换模型）

命令行：

```bash
./tools/petctl.sh status      # 侧车/窗口/视觉/心情/活动/内心话
./tools/petctl.sh menu        # 弹菜单（桌面图标调的就是它）
./tools/petctl.sh open|close  # 只开关副屏窗口
./tools/petctl.sh start|stop  # 侧车 + 窗口
./tools/petctl.sh model Haru  # 换模型并重开窗口
./tools/petctl.sh logs        # 日志
```

## 调试工具

| 命令 | 用途 |
|---|---|
| `tools/acceptance.py` | 验收（服务/心智/聊天/表情冻结/窗口），`--quick` 跳过 LLM |
| `tools/cdp.py --eval/--shot/--console` | 页面检查、截图、看 console |
| `tools/restart_sidecar.sh` | 干净重启 Python 侧车（读 `state/llm_token`） |
| `tools/relaunch_window.sh` | 重开副屏窗口（带 CDP 9223，调试用） |
| `tools/night_stop.sh` | 到点停进程（systemd timer 调用） |
| `tools/prerender_voice.py` | 重渲台词（需 TTS 在跑） |
| `tools/npu_scrfd_demo.py` | NPU 人脸检测 demo（支线） |

---

## 模型列表

设置页（DSH → 设置 → 刻鱼鱼 → 桌宠）可选模型只有三个：

| 值 | 显示名 | 说明 |
|---|---|---|
| `keyuyu` | 刻鱼鱼 | 默认；2026-11-27 最终版（`web/models/keyuyu/`） |
| `Hiyori` | Hiyori | 旧模型 |
| `Mao` | Mao | 旧模型 |

## 接入自己的 Live2D 模型

模型做好后（Cubism 3/4，`.model3.json` + moc3 + 贴图）：

```bash
# 1. 一条命令接入（拷贝 + 体检 + 打印下一步）
./tools/install_model.sh /path/to/NewModel [名字]

# 2. 先体检：能驱动吗？缺什么？
.venv/bin/python tools/model_check.py web/models/NewModel

# 3. 打开校准面板（模型偏高/偏小就在这里拖）
#    tools/relaunch_window.sh 加 PET_EXTRA_QUERY="calib=1"
#    左下角出现三根滑杆：高度 / 水平 / 垂直，拖动即时生效、按模型名保存在本机

# 4. 在设置里选模型（或直接 ?model=NewModel）
#    没有内置排版时用默认值（fill .94 / cy .52），不合适就现场调：
#    浏览器控制台： PET.pet.setLayout({fill:0.9, cx:0.5, cy:0.55})
#    校准值按模型名存 localStorage，下次自动生效
```

`model_check.py` 会告诉你：
- 致命：moc3 / 贴图缺失
- 降级：没有 LipSync 组（口型退化）、没有 ParamCheek（不能脸红）、没有元音口型（说话嘴不动）、没有 physics（头发不摆）

**参数兼容**：桌宠不写死参数名。`MouthForm` 不存在时 automatical 改用 `MouthUp/MouthDown`；`LipSync` 参数从 model3.json 的 Groups 里读。

## 已知限制

- **麦克风**：默认关闭（`?mic=0`），避免授权弹窗；接上麦后把插件 URL 的 `mic` 打开即可。
- **设置页入口**：代码已注册 `settings.section`（`keyuyu-pet`），但这套「小鲸鱼」自定义皮肤的入口没找到，需人工确认。
- **表情**：Mao 用 `ParamA` 做口型（自动从 LipSync 组识别），Hiyori/Wanko 无表情文件。
- **NPU**：人脸检测已接入主链路（`centerface.cix`，1080p/960 输入约 17.6ms，强制 NPU、失败回退 CPU）；
  SCRFD/ONNX 路线是历史实验，不用于生产。
- **语音节奏**：实时 TTS 4~8s，只用于偶发对话；高频台词走预渲染的 15 句。
- **摄像头 15fps 是相机限制**：C920 在本机按 USB2.0（480Mbps，设备 bcdUSB=2.00）枚举，
  720p/1080p 实测都只有 15fps（640×480 约 26fps），但带宽只用到 ~3.4MB/s，远低于 USB2 上限
  → 不是驱动缺失、也不是带宽瓶颈，是相机固件对高分辨率帧率的限制；桌宠视觉按 15fps 跑完全够。
- **灯带**：7 个风扇中**第 7 扇 ARGB 数据线未接通**（实际链长 144 颗/6 扇），它会随机闪；
  软件无解，需接线或拔掉它的 ARGB 插头。详见 [docs/LED-2026-11-20.md](docs/LED-2026-11-20.md)

---

## 故障排查

| 现象 | 处理 |
|---|---|
| 副屏没出现 | `systemctl --user status keyuyu`；看 `state/plugin-pet.log` |
| 有窗口但没画面 | `curl localhost:8123/api/state`；重开窗口 `tools/relaunch_window.sh` |
| 聊天报 fallback | 看 `state/llm_token` 与 `/api/whoami` 是否一致；重启 keyuyu |
| 侧车端口被占 | `tools/restart_sidecar.sh`（会先杀干净） |
| 想彻底停 | `systemctl --user stop keyuyu` 或 `./stop.sh` |
| 灯不亮/颜色偏/一直闪 | `curl localhost:8123/api/led` 看 `ok/frames`；查 `state/led.json` 的 `count/transport`；见 [LED 排查手册](docs/LED-2026-11-20.md) |
| 回合结束没绿闪 | `curl localhost:8123/api/dsh` 看 `turn_open`；查 `state/plugin-pet.log` 里 `[led] 告警` |
