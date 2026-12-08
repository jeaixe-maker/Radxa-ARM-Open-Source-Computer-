# QA 汇总（2026-11-16 夜）

> 📌 **历史文档**。当前状态见 [README](../README.md) 与 [docs/LED-2026-11-20.md](LED-2026-11-20.md)；文档索引 [INDEX.md](INDEX.md)。

> 五轮对抗测试（R1 全量 + R2–R5 回归）的浓缩版。详细报告在 `docs/qa-report-2026-11-16*.md`，
> 截图 `docs/qa-shots/`，原始数据 `docs/qa-data/`，可复跑脚本 `tools/tests/`。

## 结论

- 测试员（tester）独立跑了 **5 轮**（R1 全量 + R2–R5 回归），账本 **22 个问题**全部已修
  （加上后期新发现的边界问题约 26 条）。
- **P1 五条已全部拿到 E1 运行时证据**（`docs/qa-p1-runtime-verify-2026-11-17.md`）：
  侧车 kill -9 自愈 +3.4s、窗口 SIGKILL 补窗 17.34s、生产 argv 全对、spawnWindow 边界、window_closed 主分支。
- 期间**没有一次**由 tester 修改产品代码；发现 → 报告 → Lead 修 → 复验。
- **P1 五条已全部闭环（E1）**：侧车 kill -9 自愈（+3.4s）、窗口 watchdog、生产窗口 argv（deny flag / 无调试口 / position 0,0）、
  spawnWindow 边界、`window_closed` 主分支。
  - ② 窗口自愈修了两个根因：单屏时旧的 `--window-position=2048,0` 拖慢映射；SIGKILL 后残质子进程让 watchdog 误判"窗口还在"。
    现在 watchdog 只看无 `--type=` 的主进程。

## 各轮摘要

| 轮次 | 范围 | 主要发现 |
|---|---|---|
| R1 | 全量对抗 | **P1** caps 恒真（`getParameterIndex` 对未知 id 返回假索引）→ Mao 笑容兜底成死代码；P2×7（记忆冻结、静音漏洞、主题卡 morning、端口 SIGABRT、侧车不自愈、HUD dusk 1.51:1、长气泡挡脸） |
| R2 | 回归 | **两个"补丁静默失效"**：`_looks_recall` 未定义（记忆注入整块不执行）、`_idSet` 换模型不重置；direct 路径漏 `_clean` |
| R3 | 回归 | 脏水位只夹不治、acceptance SKIP 冒充 PASS、工具链 profile 不一致（`chromium` vs `chromium-main`） |
| R4 | 回归 | relaunch 杀进程子串误杀 alt、插件"窗口已在"被子串骗过、菜单 start 撞新守卫、`window_closed` 跨实例串扰 |
| R5 | 回归 | 生产窗口缺 `--deny-permission-prompts`（P3，已按"有麦才问"处理）；soak 证据会被重启污染 |

## 通过项（测试员独立验证，非我自述）

- Wanko 新排版 864×1536 不裁不崩
- Haru 笑眼幅度小 = 模型画法，不是 bug（A/B 像素对比）
- 气泡定位四模型都正确（短文本底边恒在 headY-17.6px）
- 侧车 `kill -9`：页面不崩、WS 秒级重连；**插件自动重启已实测 +3.4s**（E1，见 P1 报告）
- 摄像头不可用：零 console 报错，`stale/ok=false` 正确
- 20 并发 chat / 20 并发 perform：无丢帧、无重复回复、RSS +3.7MB
- 500 字长文本：1.68s，回复截断合理
- HUD 对比度：dusk 1.51 → 10.2；day 11.3；morning 14.9；night 16.7
- 静音三路径（check / trigger / mind）单测 30 项 + 独立端口集成全过

## 这轮最值得记的教训

**4 次"补丁静默失效"**（R2 两次、R5 一次、我自己发现一次）：`str.replace()` 锚点不匹配时不会报错，
而调用点又包在 `try/except: pass` 里，于是"改了但没生效"能一路骗过自测。

现在的做法：
1. 补丁前 `assert anchor in s`，补丁后 **grep 验证**目标字符串真的存在；
2. 关键逻辑不靠"没报错"判断，而是**抓真实输入**（如 monkeypatch 捕获 system 文本）；
3. 工具链脚本用"子串会互相匹配"的坑（`chromium` vs `chromium-alt`）统一加边界 `( |$)`。

## 仍然待办

| 项 | 状态 |
|---|---|
| 插件侧车自愈运行时复测 | 代码已改（退避 3s/10s/30s + child 存活校验），等 keyuyu 重启 |
| RSS 长期趋势 | 新采样带 `pid` 列、旧证据归档；60 分钟一轮在跑 |
| 麦克风链路 | 硬件未到，代码侧只保留接口 |

---

## 追加（2026-11-20）：灯带验证

| 项 | 结果 |
|---|---|
| 灯珠链长 | 持久段点亮二分定位：**[132,144) 可见、[144,168) 不可见** → 链长 144（6 扇） |
| 颜色通道 | 摄像头实测：设备发绿→显示红 → `order=1(RGB)` 错，改 **`order=0(GRB)`** 后红/绿/蓝正确（用户肉眼确认） |
| 传输方式 | UDP 实时会失效/锁死设备（pwr 不变、`on:false` 不灭）→ 改 **HTTP 8fps** 后设备状态与灯色一致 |
| 联动 | 心情 -0.9/0/+0.9 → 冷蓝/暖琥珀/粉；活动 4 色盘；说话脉冲；告警红绿蓝 —— 用户确认 |
| 已知缺陷 | 第 7 扇 ARGB 未接通（随机闪）；摄像头判色受环境蓝光干扰，只作辅助 |

细节：[`docs/LED-2026-11-20.md`](LED-2026-11-20.md)

### 2026-11-20 后续

WLED 板方案弃用（UDP 不可靠 + 供电不足导致闪烁），改 **ESP32-S3 + 自研固件 + USB 串口**。
灯珠链长/通道顺序/供电三条结论仍然成立（144 颗、GRB、独立 5V）。
