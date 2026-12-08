# v6：全功能接入计划（桌宠 × 刻鱼鱼/DSH）

> 📌 **历史文档**。当前状态见 [README.md](README.md) 与 [docs/LED-2026-11-20.md](docs/LED-2026-11-20.md)；文档索引 [docs/INDEX.md](docs/INDEX.md)。

> 2026-11-16 06:05｜状态：**待你确认**
> 汇总三份底稿：`HANDOFF-桌宠实施方案.md`（功能规格）、`PLAN-LLM桌宠.md` v4.1（心智）、`REVIEW-v4-评审.md`（6 处修正）
> 本文回答：**每个功能落在哪一层、靠什么活着、谁先做、怎么验。**

---

## 0. 一页速览

| 项 | 内容 |
|---|---|
| 形态 | 刻鱼鱼插件里的一个模块；`keyuyu.service` 启动 → 拉起 Python 侧车 + 副屏窗口 |
| LLM | **免 key**，走 Harness 已登录模型（`host.summarize`） |
| 三层 | 插件（Node，生命周期/LLM/设置）· 侧车（Python，视觉/心智/语音）· 页面（浏览器，Live2D） |
| 功能总数 | 31 项（见 §2），已完成 12 项，待做 19 项 |
| 今晚（→09:00） | **I0 接入骨架 + I1 LLM 桥**：能随刻鱼鱼启动、页面出来、脑子能调通 |
| 之后 | 心智 D 系列 + 身体自主 + 语音 + 场景/养成 + 联动 |

---

## 1. 运行时全景

```
keyuyu.service（已有，登录自启）
└─ Harness :19487
   ├─ @keyuyu/dsh-keyuyu
   │   ├─ 原有：鱼塘 / 五类总结 / TTS / ASR / 设置页
   │   └─ PetHost（新，lib/host/pet/）
   │       ├─ Bridge :8125  ──POST /complete→ host.summarize（免 key）
   │       ├─ spawn python server/app.py
   │       │     ├─ :8123 页面 + /api/*
   │       │     ├─ :8124 WS 状态流
   │       │     ├─ vision.py  摄像头 → 状态
   │       │     ├─ mind.py    心智（调 8125）
   │       │     └─ store.py   pet.json / mind.json
   │       └─ spawn chromium --app=:8123（副屏 864×1536 全屏）
   ├─ 复用：TTS :9880/:9881、ASR :6017
   └─ 可选：NPU worker（SCRFD，Unix socket）
```

| 进程 | 端口 | 谁拉起 | 失败降级 |
|---|---|---|---|
| Harness | 19487 | systemd | — |
| Bridge | 8125 | 插件 | 心智退规则 |
| 页面 | 8123 | Python | — |
| WS | 8124 | Python | 页面进入待机、3s 重连 |
| TTS | 9880/9881 | 刻鱼鱼（已有） | 只出气泡 |
| ASR | 6017 | 刻鱼鱼（已有） | 关闭语音输入 |
| Chromium | — | 插件 | 只跑服务不出画面 |

---

## 2. 功能 × 归属矩阵（31 项）

> 层：**P**=插件(Node) **Y**=Python 侧车 **W**=浏览器
> 状态：✅ 已有 ／ 🟡 半成品 ／ ⬜ 待做

### 2.1 视觉与存在感（A）

| # | 功能 | 层 | 依赖 | 现状 | 里程碑 |
|---|---|---|---|---|---|
| A1 | 视线跟随（眼→头→身） | W+Y | 摄像头 | ✅ | — |
| A2 | 对视 >4s 移开 | Y/W | 状态 | ✅ | — |
| A3 | 偶尔偷看 | W | — | 🟡 有 wander，无"偷看" | B1 |
| A4 | 靠近后仰+脸红 | Y/W | 距离 | ✅ | — |
| A5 | 太远提示 | W | 距离 | ⬜ | B1 |
| A6 | 无人 25s 困 | Y | 计时 | ✅ | — |
| A7 | 无人 90s 睡 | Y | 计时 | ✅ | — |
| A8 | 回来醒+问候 | Y | 事件 | ✅ | — |
| A9 | 多人惊讶 | Y | 多脸 | 🟡 事件有，表演走规则 | D2 |

### 2.2 表情与身体（B）

| # | 功能 | 层 | 依赖 | 现状 | 里程碑 |
|---|---|---|---|---|---|
| B1 | 微笑镜像 | Y→W | 微笑值 | ✅ | — |
| B2 | 表情锚点+微漂移（防冻结） | W | — | ⬜ | **B0 先做** |
| B3 | 眨眼/呼吸/微扫视 | W | — | 🟡 模型自带，需接管保障 | B0 |
| B4 | 自我活动 activity（读/看/打盹/画画） | Y+W | 心智 | ⬜ | D3 |
| B5 | 打断（语音/动作瞬间停） | W+Y | — | ⬜ | D4 |
| B6 | 惊讶/难过表情 | W | 参数 | ✅ 参数有，未接事件 | D2 |

### 2.3 声音（D）

| # | 功能 | 层 | 依赖 | 现状 | 里程碑 |
|---|---|---|---|---|---|
| D1 | 15 句预渲染台词（刻鱼鱼音色） | W | TTS | ✅ | — |
| D2 | 口型跟随（ParamA） | W | 播放 | ✅ | — |
| D3 | 实时 TTS 代理 | Y | 9880 | ✅ | — |
| D4 | 拍手检测 | W | 麦克风 | ⬜（麦未到，C920 内置可测） | E1 |
| D5 | VAD 倾听 + 说完自动发 | W | 麦克风 | ⬜ | E1 |
| D6 | 叫名字唤醒 | Y | ASR 6017 | 🟡 `/api/asr` 已通，未接唤醒 | E2 |

### 2.4 心智（G，v4.1）

| # | 功能 | 层 | 依赖 | 现状 | 里程碑 |
|---|---|---|---|---|---|
| G1 | 对话通道（立即醒、<2.5s 首字） | Y | Bridge | 🟡 有 `/api/chat`，未走心智 | D1 |
| G2 | 生活通道（20~60s 心跳） | Y | Bridge | ⬜ | D1 |
| G3 | 状态持久化（mood/affection/thoughts） | Y | `mind.json` | 🟡 `pet.json` 只有好感/对话 | D0 |
| G4 | 三本账（thoughts/dialogue/summary） | Y | — | ⬜ | D5 |
| G5 | 沉默控制（say 默认 null + 概率过滤） | Y | — | ⬜ | D1 |
| G6 | activity 系统 + 无聊值 | Y+W | — | ⬜ | D3 |
| G7 | 情绪注入（好感/时间/在场进 prompt） | Y | — | 🟡 已注入部分 | D5 |

### 2.5 场景与养成（E/F）

| # | 功能 | 层 | 依赖 | 现状 | 里程碑 |
|---|---|---|---|---|---|
| E1 | 四套主题（晨/昼/暮/夜） | W | 时间 | 🟡 CSS 有主题，未切换逻辑 | F1 |
| E2 | 时段问候 | Y | 时间 | ⬜ | F1 |
| E3 | 深夜劝睡 + 静音时段 | Y | 时间 | ⬜ | F1 |
| E4 | 久坐提醒 | Y | 摄像头+计时 | ⬜ | F2 |
| F1 | 每日首见问候/跨天 | Y | `pet.json` | ⬜ | F2 |
| F2 | 长期不见（>3 天）台词 | Y | `pet.json` | ⬜ | F2 |
| F3 | 好感里程碑 | Y | 好感 | ⬜ | F3 |

### 2.6 接入与附加（H/I）

| # | 功能 | 层 | 依赖 | 现状 | 里程碑 |
|---|---|---|---|---|---|
| H1 | PetHost：随 Harness 起停 | P | spawn | ⬜ | **I0 今晚** |
| H2 | LLM 内部桥（免 key） | P | `host.summarize` | ⬜ | **I1 今晚** |
| H3 | 设置项 + `/api/pet/*` | P | settings/routes | ⬜ | I2 |
| H4 | 生命周期（幂等/watchdog/孤儿） | P+Y | — | ⬜ | I3 |
| H5 | 开机自启（沿用 keyuyu.service） | P | — | ✅ 间接 | I2 |
| I1 | 主屏聊天页 `/chat` | W | `/api/chat` | 🟡 页面写好，未测麦 | E2 |
| I2 | B 站联动（听完 review） | Y | library.json | ⬜ | G1 |
| I3 | NPU 视觉后端 | Y | SCRFD | 🟡 PoC 12.6ms | 支线 |
| I4 | 验收脚本（延迟/沉默率/冻结检测） | Y | CDP | ⬜ | I4 |

---

## 3. 三条数据流

**视觉**：摄像头 → `vision.py`（15fps）→ 状态 → WS → 页面（身体层直接消费，不经过 LLM）。
**声音**：麦克风 → 浏览器 VAD/录音 → `/api/asr` → 文本 → 心智。
**心智**：世界快照 + 状态 → `mind.py` → Bridge → `host.summarize` → 状态增量 → WS → 页面执行。

---

## 4. 启动 / 停止时序（全功能）

```
apply()
 ├─ petEnabled? 否 → 结束
 ├─ 端口探测 :8123 → 已跑? 复用
 ├─ spawn python（env: PET_LLM_URL=:8125/complete）
 ├─ 等 /api/state ready（≤15s）
 ├─ 起 Bridge :8125
 ├─ 起 chromium（DISPLAY 存在且副屏在）
 └─ 心跳自检（每 30s：页面活着？Python 活着？）

stop()
 ├─ kill chromium（先）
 ├─ SIGTERM python → 2s → SIGKILL
 ├─ 关 Bridge
 └─ Python 侧 getppid() 变化自尽（兜底）
```

---

## 5. 设置项总表

| key | 默认 | 影响 |
|---|---|---|
| `petEnabled` | true | 是否随刻鱼鱼启动 |
| `petModel` | Mao | 模型 |
| `petScreen` | 2 | 副屏序号 |
| `petMind` | harness | harness / http / rules |
| `petTickSec` | 25 | 生活心跳 |
| `petQuietHours` | 23.5–7 | 静音时段 |
| `petVoice` | true | 是否出声 |
| `petNpu` | false | 视觉后端 |

---

## 6. 排期

### 今晚（06:00 → 09:00，3 小时）

| 时间 | 内容 | 验收 |
|---|---|---|
| 06:00–07:00 | **I0** PetHost：spawn/stop/幂等/端口探测 | `systemctl --user restart keyuyu` 后副屏自动出现页面 |
| 07:00–08:00 | **I1** Bridge + `mind.py` 骨架（规则先跑通） | `curl /api/pet/status` 显示 running；`/api/perform` 有返回 |
| 08:00–09:00 | 收尾：日志、失败降级、截图、progress.md | 重启 Harness 不重复 spawn；停服务不留孤儿 |

> 今晚目标是**"她随刻鱼鱼一起醒来"**，不是功能全上。心智真实 LLM 调用放到 I1 收尾验证。

### 明天（D 系列，心智）

D0 状态 + 定时 tick → D1 双通道 + 沉默控制 → D2 表情锚点/事件 → D3 activity → D4 打断 → D5 三本账。

### 之后

E 语音输入 → F 场景/养成 → G B站联动 → I2/I3 设置页与 NPU → 验收脚本。

---

## 7. 验收（每项一条可执行断言）

```bash
# 接入
systemctl --user restart keyuyu && sleep 20
curl -s localhost:8123/api/state | jq '.present'
pgrep -fc "server/app.py"          # 恰好 1
pgrep -fc "live2d-pet/chromium"    # 恰好 1

# 心智
curl -s -XPOST localhost:8123/api/chat -d '{"text":"在干嘛"}'
# 期望：{"reply":...,"source":"llm"|"rules","perform":{...}}

# 表情不冻结（CDP）
.venv/bin/python tools/cdp.py --eval "PET.pet.face"
# 连续两次采样，至少一个字段变化

# 沉默率（30 分钟）
grep -c '"say":null' state/mind.log
```

---

## 8. 风险

| 风险 | 对策 |
|---|---|
| 插件 spawn 失败搞崩 Harness | 全 try/catch，失败只记日志 + 设置页显示 |
| 热重载重复拉起 | 端口 + pidfile 幂等 |
| 孤儿进程 | `getppid()` watchdog |
| 端口冲突 | 8125→8135 探测 |
| 改插件影响鱼塘 | 新代码全在 `lib/host/pet/`，`petEnabled=false` 一行关停 |
| 今晚上不完 | I0 单独可用（页面能起），心智延后不影响 |

---

## 9. 待确认

1. 今晚这 3 小时的切片（I0+I1）可以吗？
2. 设置项默认值（尤其 `petEnabled=true` 是否开机就弹副屏）？
3. 副屏固定第 2 块？
4. `petMind=harness` 用 `deepseek-flash` 够不够（更快更便宜），还是指定 `deepseek-chat`？
5. 心智的「生活通道」默认 25 秒一次，接受吗？
