# 交接小结（2026-11-16 早上）

> 📌 **历史文档**。当前状态见 [README](../README.md) 与 [docs/LED-2026-11-20.md](LED-2026-11-20.md)；文档索引 [INDEX.md](INDEX.md)。

> 给"睡醒的你"和"下一个接手的人"。一页纸，先看这个。

## 1. 现在是什么状态

- 桌宠已并入刻鱼鱼：`keyuyu.service` 启动 → Harness 插件拉 Python 侧车 + 副屏窗口。
- **LLM 免 key**：走 Harness 已登录模型（`host.summarize`），实测首字 0.5~0.9s。
- 验收脚本 **16/16**（最新一次见 `state/acceptance.out`）：`cd /home/radxa/刻鱼鱼/live2d-pet && .venv/bin/python tools/acceptance.py`

## 2. 怎么用

| 想做的事 | 怎么做 |
|---|---|
| 看状态 | 桌面「桌宠控制」→ 刷新状态，或 `tools/petctl.sh status` |
| 开/关窗口 | 同上菜单，或 `tools/petctl.sh open|close` |
| 停掉整个桌宠 | 菜单"停止桌宠"，或 `tools/petctl.sh stop` |
| 换模型 | 菜单"换模型"，或 `tools/petctl.sh model Haru` |
| 看日志 | 菜单"看日志" |

## 3. 三个需要你亲自确认的

1. **设置页有没有「桌宠」**：插件已注册 `settings.section`（`keyuyu-pet`），但那套小鲸鱼皮肤我找不到设置面板入口，从没看到过它渲染出来。没有的话就用桌面图标那套（已经在用）。
2. **9:00 定时器**：`pet-night-stop.timer` 已经在 **09:00:05 执行完毕**（一次性），
   实测把侧车和窗口都停了（side=0 win=0 port=0），不会每天重复。
   要她回来：`systemctl --user restart keyuyu` 或 `tools/petctl.sh start`。
3. **新模型**：模型做好后跑 `tools/model_check.py web/models/新模型`，按它的提示补参数/调排版。

## 4. 这次加了什么（都在 `state/progress.md` 有流水）

- **B 站联动**：刻鱼鱼看完新视频 → 她开口讲 review（气泡 + 音频 + 口型），已听记录写入 `pet.json.heard`
- **记忆**：每 10 轮对话压成摘要，注入聊天与发呆两个场景；"你还记得…"能答
- **久坐/跨天**：连续在座 50 分钟提醒起身；零点在座提醒睡觉（预渲染台词）
- **控制入口**：`tools/petctl.sh` + 桌面图标（不依赖插件设置页）
- **模型就绪**：未知模型默认排版 + 现场校准 `PET.pet.setLayout()`；`model_check.py` 体检

## 4.5 今天最后修的三处状态问题

- 精力永远为 0 → 加了"没人在/见底才回血"，在座时缓慢消耗
- 心情一路涨到"永远开心" → 加 0.985 回落，稳定在中性偏正
- 手动关窗口被看门狗开回来 → close 落 marker，看门狗尊重它
- 副屏位置写死 2048,0 → 改用 xrandr 自动探测非 primary 输出

## 5. 已知没做的

| 缺口 | 说明 |
|---|---|
| 语音输入（麦克风） | 麦没到货；`/api/asr` 通、浏览器端关着（`mic=0`） |
| 设置页 UI | 见上，注册了但没验证入口 |
| NPU 视觉 | 还是独立 demo，没接成 `vision.backend` |
| `petScreen` 设置 | 没生效，窗口位置写死 `2048,0` |
| 24h 稳定性 | 只跑了 20 分钟采样 |
| 深夜台词策略 | 只有 mind 的间隔拉长，没有严格"闭嘴"时段 |

## 5.5 这轮新增的工具

| 命令 | 用途 |
|---|---|
| `tools/install_model.sh <目录> [名字]` | 一条命令接入新模型（体检 → 拷贝 → 打印下一步） |
| `tools/petctl.sh preview <模型>` | 左上角小窗预览任意模型，不占副屏 |
| `tools/acceptance.py` | 13 条断言；`SKIP` 单独计数不冒充 PASS |
| `tools/soak.py` | 稳定性采样（带 `pid` 列，旧文件自动归档） |
| `docs/QA-SUMMARY.md` | 六轮对抗测试的浓缩版 |

注意：`petctl open/start` 现在需要 `PET_FORCE_OPEN=1`（桌面菜单点选会自动带），防止误开全屏盖住别的东西。

## 5.8 如果你睡觉时副屏被模型预览占了

宠物主窗口（全屏 864×1536）我**没有开**，避免盖住你的模型预览。要把它叫回来：

```bash
# 确认副屏没在忙别的
PET_FORCE_OPEN=1 tools/petctl.sh start     # 需要显式确认，防止误盖
# 或者干脆重启插件（会重新拉起侧车+窗口，MALLOC_ARENA_MAX 也会生效）
systemctl --user restart keyuyu
```

## 6. 文件地图

```
HANDOFF-桌宠实施方案.md   规格（协议/行为/台词）
PLAN-LLM桌宠.md          v4.1 心智架构
PLAN-v5/v6-*.md          接入与全功能规划
REVIEW-v4-评审.md         6 处结构性问题的评审
README.md                使用与调试
docs/VERIFY.md           验收证据（16 条 + 采样）
docs/*.jpg               各功能截图
state/progress.md        逐条流水
```

---

## 追加（2026-11-20）：灯带子系统

- 灯带：**ESP32-S3 + 自研 PetLED 固件**（`firmware/pet-led/`），电脑通过 **USB 串口**
  每帧发 `RGB r g b bri`；`server/led.py` 的 `transport="serial"` 负责驱动。
- 新增 `server/led.py`（灯桥）、`server/dsh_watch.py`（DSH 事件监听）、`tools/led_demo.sh`（联动演示）、
  `tools/flash_petled.sh`（烧固件）。
- 配置在 `state/led.json`；状态 `curl localhost:8123/api/led`；DSH 监听 `curl localhost:8123/api/dsh`。
- 灯语：授权红快闪 / 提问蓝呼吸 / 回合结束绿双闪 / 干活暗白，**任何时间全亮度**。
- 完整说明与排查手册见 **[`docs/LED-2026-11-20.md`](LED-2026-11-20.md)**。
- 已知问题：第 7 个风扇 ARGB 数据线未接通（会随机闪），硬件问题、软件无解。
