# 2026-11-30 变更记录

> 修两个联调问题：**刻鱼鱼播放合成语音时，桌宠嘴不动** + **桌宠麦克风收进播放的语音并瞎回复**。
> 第一版用"合成包络"驱动嘴（会一直动、停顿也不停）→ 当天改为**真实音量驱动**（停顿闭嘴）。

## 问题

用户在用刻鱼鱼（DSH 页面）播放 B 站总结合成语音时：

1. 桌宠的嘴不动 —— 因为播放发生在 **刻鱼鱼页面**，桌宠页面不知道在放音频，
   `audio.tick()` 为 0（它只跟踪桌宠自己页面的 WebAudio）。
2. 桌宠的麦克风把播放的语音收进去 → ASR → 瞎回复 —— 原有防回声只覆盖"桌宠自己说话"，
   没有覆盖"刻鱼鱼页面放语音"。
3. （第一版修复后）嘴虽然动了，但**只会一直动**，语音停顿的地方也在动 —— 因为第一版用的
   是合成包络（按时间瞎开口）。

## 最终方案：播放通知 + 实时音量两条链路

```
刻鱼鱼页面 <audio> play/pause
 ├─(fetch no-cors POST /api/speak {ms})→ 桌宠侧车 :8123
 │        ├─ voice.pause_for(ms)      麦克风暂停（防回声/瞎回复）
 │        └─ WS 广播 {type:"speak", ms} → 桌宠页面：进入/退出"外部播放"状态
 └─(WebAudio Analyser 每 50ms)
          → WS ws://127.0.0.1:8124 {type:"speakLevel", v} → 侧车转发给桌宠页面
                 → 嘴按真实音量开合；静音 v=0 → 闭嘴
```

### 1) keyuyu 插件客户端（`deepseek-harness-master/packages/plugin/keyuyu/lib/client.js`）

- `petSpeak(ms)`：`fetch('http://127.0.0.1:8123/api/speak', {mode:'no-cors', ...})`
  （跨端口 simple request，无需 CORS 预检；桌宠没起就静默忽略）。
- `hookPetSpeak()`：在 `document` 捕获阶段监听 `play/playing/pause/ended/emptied/seeking`，只处理 `<audio>/<video>`。
- **实时电平**：
  - `startLevelStream(el)`：`AudioContext` + `createMediaElementSource(el)` + `AnalyserNode`（fftSize 1024，
    WeakMap 缓存，每元素只建一次），`setInterval` 50ms 读时域数据算 RMS；
  - 映射：`rms < 0.008 → 0`（静音直接闭嘴），否则 `min(1, (rms*6)^0.7)`；
  - 通过 `ws://127.0.0.1:8124` 发 `{type:"speakLevel", v}`（断线 3s 自动重连）；
  - `stopLevelStream()`：清除定时器并补发 `v=0`，保证暂停/拖进度立刻闭嘴。
- TTS 预览的 `new Audio(url)`（脱离 DOM，捕获不到）单独接了同样的事件。

### 2) 桌宠侧车

- `server/app.py` 的 WS handler：收到 `speakLevel` 就**转发给其它客户端**（桌宠页面），
  限幅 0~1；新增 `POST /api/speak`：
  - `{ms>0}` → `voice.pause_for(ms/1000 + 0.4)` + 广播 `{type:"speak", ms}`
  - `{ms:0}` → `voice.resume()` + 广播 `{type:"speak", ms:0}`
- `server/voice.py` 新增 `resume()`：立即清零暂停窗口并恢复采集。

### 3) 桌宠页面

- `web/net.js`：新增 `speak` 与 `speakLevel` 消息分发。
- `web/app.js`：
  - `onSpeak`：`ms>0` 记兜底窗口 `speakUntil`，清空本轮电平状态；`ms:0` 立刻退出。
  - `onSpeakLevel(v)`：记录真实音量与时间戳（`speakLevelSeen=true`）。
  - 渲染循环：
    - 电平新鲜（<350ms）→ 平滑跟随 `mouthSmooth += (level - mouthSmooth) * 0.45`；
    - 有过电平但当前静音/断流 → **闭嘴**；
    - 从没收到过电平（播放器没接分析器）→ 合成包络兜底；
    - 否则回到本页 `audio.tick()`。

### 4) 第一版的教训

第一版只有"合成包络"（按 `ms` 一直张嘴），用户立刻反馈"停顿的地方也在动"。
第二版把**真实音量**作为主驱动，合成包络只做"没有分析器时"的兜底。

## 验证（2026-11-30）

| 项 | 结果 |
|---|---|
| `POST /api/speak {"ms":2500}` | `/api/voice` → **paused** ✅ |
| `POST /api/speak {"ms":0}` | `/api/voice` → **listening**（resume）✅ |
| 在 :19487 页面用真实 `<audio>` 播放 1.5s wav（headless CDP 注入） | 播放中 `/api/voice` = **paused**，暂停后 = **recording** ✅ |
| **嘴部跟随测试**：5 秒 WAV，每秒交替"有声/静音"（t=0 有声、1 静音、2 有声、3 静音、4 有声） | `mouthOpen` = **0.90 / 0.02 / 0.92 / 0.02 / 0.89**（t≈0.5/1.5/2.5/3.5/4.5s）✅ |
| 播放结束 | 日志出现「外部播放结束 → 恢复采集」✅ |
| 插件客户端 hook 是否加载 | 页面 `document.__kyuPetSpeakHooked = true` ✅ |

## 视觉预览 + C920 1080p（2026-11-30 晚）

用户换上 C920（USB `046d:082d`，`/dev/video3`）后：

- **侧车内置实时预览**（桌宠跑着也能看，不抢摄像头）：
  - `GET /vision` HTML 页面、`/vision.jpg` 单帧、`/vision.mjpg` MJPEG
  - 实现：`VisionTracker.want_debug` + `debug_snapshot()`（存最后一帧引用，零拷贝）；
    HTTP 端按需画框+关键点再编码（不占视觉线程）
- **采集/检测分辨率可配**：`PET_CAM_W/PET_CAM_H`（默认 1920×1080）、`PET_DET_W`（默认 960）
- **实测**：C920 在本机 USB2 上**任何分辨率都只有 15fps**（MJPG 1920×1080 与 1280×720 均 15）；
  NPU 检测 1080p/960 输入 **17.6ms** → 15fps 时只占 26% 预算，**算力不是瓶颈**
- 独立预览工具 `tools/vision_live.py`（侧车没起时用）
- 观察：墙上的画框人脸也会被检出（早先 n=2~3）→ 已修（见「还有别人在吗」一节）

### 摄像头 15fps 排查（为什么不是"没驱动"）

| 检查 | 结果 |
|---|---|
| 驱动 | `uvcvideo`/`uvc` 已加载；UVC 1.00 识别正常；MJPG/H264/YUYV 均能出流 |
| 链路 | 设备 `bcdUSB=2.00`、枚举 `480Mbps high-speed`（C920 本身是 USB2.0 设备，插 USB3 口也只协商 USB2） |
| 带宽 | 1080p MJPEG 平均 **224KB/帧 ×15fps ≈ 3.4MB/s**；720p ≈1.9MB/s；USB2 isoc 上限约 24MB/s → 远没吃满 |
| 强制帧率 | `v4l2-ctl --set-parm=30` 驱动接受（回显 30fps），相机实际仍 15fps（MJPEG 和 H264 都是） |
| 低分辨率 | 640×480 约 **26fps**，848×480 约 20fps → 高分辨率才锁 15 |
| 结论 | **相机固件对 720p/1080p 的帧率/带宽申报限制**（Linux 上 C920 类已知现象），不是缺驱动、也不是 USB 带宽 |

参考：[LKML C920 UVC 补丁讨论](https://lkml.iu.edu/hypermail/linux/kernel/2606.3/09447.html)、
[linux-uvc-devel 带宽讨论](https://sourceforge.net/p/linux-uvc/mailman/linux-uvc-devel/thread/53049599.4020003%40rempel-privat.de/)

如果要 30fps：换相机 / 用 H264 硬件流自己解码 / 给 uvcvideo 打带宽申报补丁（有风险）。

## 「咦？还有别人在吗？」反复出现（20:45 修复）

用户反馈桌宠一直重复这句话。**不是口头禅，是 bug**：

- 这句话来自 `web/lines.js` 的 `faces2`（检测到 2 张以上人脸时的台词）。
- 原因：1080p 画面里**墙上画框的人脸**也被 centerface 检出（score 0.6 左右、很小），
  之前 `n = 检测到的全部人脸数` → 一直 n≥2 → `faces2` 每 15 秒触发一次。
- 修复（`server/vision.py`）：
  1. 人数只数"和主脸差不多近"的脸：`h >= max(主脸高 × 0.5, 画面高 × 12%)` 且 score ≥ 0.55
     —— 背景/画框小脸不再计入人数（主脸检测本身不受影响）；
  2. `faces2` 冷却 15s → **45s**（双保险）。
- 验证：修复后连续 60 秒 `n` 恒为 1；90 秒 WS 监听 **0 条 sayline**（之前每 15s 一条）。

## 涉及文件

```
~/刻鱼鱼/deepseek-harness-master/packages/plugin/keyuyu/lib/client.js   petSpeak + hookPetSpeak + 电平流
live2d-pet/server/app.py        POST /api/speak + WS speakLevel 转发
live2d-pet/server/voice.py      resume()
live2d-pet/web/net.js           speak / speakLevel 分发
live2d-pet/web/app.js           onSpeak / onSpeakLevel + 真实电平驱口型
```

## 已知边界

- `AudioContext` 需要用户手势才能出声（点播放器播放时满足）；若浏览器策略导致分析器拿不到数据，
  自动退回"合成包络"兜底（嘴会动但不跟停顿）。
- 通知依赖"刻鱼鱼页面能访问 `127.0.0.1:8124`"（本机成立）；桌宠端口若改，需同步 `PET_SIDECAR` / `PET_WS`。
- 多个 `<audio>` 同时播放时以最后收到电平的元素为准（正常使用不会这样）。
- 播放时桌宠麦克风完全暂停（会漏掉同期的人声），这是防回声的取舍。
