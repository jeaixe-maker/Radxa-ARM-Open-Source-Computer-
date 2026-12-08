# P1 运行时复验报告（2026-11-17 03:2x，keyuyu 重启后）

> 📌 **历史文档**。当前状态见 [README](../README.md) 与 [docs/LED-2026-11-20.md](LED-2026-11-20.md)；文档索引 [INDEX.md](INDEX.md)。

> 环境：Lead 于 03:21 重启 keyuyu；侧车现在是 plugin 的 child、env 含 `MALLOC_ARENA_MAX=2`。
> 目的：补验 `docs/qa-audit-evidence-2026-11-16.md` 里 A1–A5 五条"仅代码层"的 P1 项。
> 只读/演示性质操作，未改产品代码。证据：`docs/qa-data/p1-*`。

## 结论一览

| # | 项目 | 结论 | 关键数据 |
|---|---|---|---|
| A1 | 侧车 kill -9 自愈（退避 3s/10s/30s） | ✅ **通过** | kill 后 **+3.32s** 出现新侧车（pid 90140→90981），plugin child、env `MALLOC_ARENA_MAX=2`；页面（ws_clients）**+4.30s** 恢复为 2（≈侧车就绪后 1.0s） |
| A2 | 窗口 watchdog 补窗 | ⚠️ **能用，但 SIGKILL 场景可能超过"40s"** | SIGKILL 主窗口两次：补窗 **43s / 104s**；marker 清除后的正常补窗 **28s**（≤30s watchdog 周期）。原因更像是"被杀浏览器的子进程/Stale SingletonLock 让 `pidsOf(window pattern)` 暂时认为窗口还在" |
| A3 | 生产窗口 argv | ✅ **通过** | `--deny-permission-prompts`、`user-data-dir=…/chromium`、`--start-fullscreen`、`--window-size=864,1536`、`mic=0`、**无** `--remote-debugging-port`；plugin child 拉起时 parent=89584 |
| A4 | spawnWindow "窗口已在"边界 | ✅ **通过（运行时）** | alt 窗口（90713）存在时，plugin 仍在 03:24:52 / 03:26:52 正常拉起主窗口（parent=89584）→ 边界不误判 |
| A5 | `window_closed` 主分支 | ✅ **通过** | `petctl close` 写全局 `state/window_closed` → 35s 内 watchdog **没有**补窗；`PET_FORCE_OPEN=1 petctl open` 清标记并 2s 内开窗 |
| 附 | `MALLOC_ARENA_MAX=2` 生效 | ✅ | 新侧车 env 实测含该项；token `f355c3a9` 与 `state/llm_token` 一致 |

**最终状态（正常）**：主窗口 93607（全屏 864×1536、生产 argv、无调试口）+ alt 90713（`:9224`）；侧车 90981（plugin child，env `MALLOC_ARENA_MAX=2`）；ws_clients=2；`/api/health ok`；无 `window_closed` 残留。

---

## 1. A1：kill -9 侧车 → 退避 3s → 自愈

测了两次（第二次带 ws_clients 精确计时）：

```
KILL -9 sidecar 89672  → new sidecar 90140 at +3.47s（plugin child）
KILL -9 sidecar 90140  → new sidecar 90981 at +3.32s
                          both pages reconnected (ws_clients=2) at +4.30s
新 pid ppid=89584（plugin node）  env: MALLOC_ARENA_MAX=2
```
- 退避 3s 生效（第一次 3.47s / 第二次 3.32s，含 spawn+ready）。
- 页面侧：从"新侧车就绪"到 ws_clients 恢复 2 约 **1.0s**，符合"0.7–3s 重连"。
- 15 秒内没触发二次退避；也没有出现主窗口被杀/重开（窗口保持）。

## 2. A2：kill 主窗口 → watchdog 补窗（⚠️ 时长问题）

三次观察：

| 时间线 | 动作 | 补窗耗时 |
|---|---|---|
| 03:24:09 kill 89716（SIGKILL） | 主窗口消失 | **43s**（03:24:52 新窗 91362，parent=89584） |
| 03:25:08 kill 91362（SIGKILL） | 主窗口消失 | **104s**（03:26:52 新窗 92257，parent=89584） |
| 03:28:54 清 `window_closed` 标记 | 主窗口不存在 | **28s**（03:29:22 新窗 93214，parent=89584） |

**结论**：watchdog 本身工作正常（能补、补出来的是 plugin 拉起的生产窗口、无调试口），但**SIGKILL 后可能 >40s**。
现场旁证：
- kill 后短时间内主 profile 仍有 **11 个残留子进程**（zygote/renderer，argv 里都带 `user-data-dir=…/chromium `）→ watchdog 的 `pidsOf(pattern) > 0` 会误以为"窗口还在"，跳过补窗，直到子进程退干净；
- 另观察到 `SingletonLock -> RadxaOrionO6-91362`（指向已死 pid）的 stale 锁。
- 用 SIGTERM（`petctl close`）的路径子进程退得快，所以正常用户关闭场景应该 ≤30s（watchdog 周期）+ 启动时间。

**建议（P3）**：VERIFY §1 的"40s 内自动重开"应限定为"正常关闭"；若要覆盖 SIGKILL，watchdog 的判定可改为只看"无 `--type=` 的浏览器主进程"（而不是任意含 profile 字符串的进程），或者补窗前清一次 stale SingletonLock。

## 3. A3：生产窗口 argv（✅）

plugin 拉起的窗口（89716/91362/92257）与最终窗口（93607）都核对过：

```
HAS --deny-permission-prompts
HAS --start-fullscreen / --window-size=864,1536
HAS mic=0（URL ?model=Mao&mic=0）
HAS user-data-dir=/home/radxa/.local/share/live2d-pet/chromium
---- (无) --remote-debugging-port     ← 生产窗口无调试口，:9223 未监听
```

## 4. A4：alt 存在时 spawnWindow 边界（✅）

alt 窗口 90713（`chromium-alt`）全程存活；期间 plugin 两次重新拉起主窗口（parent=89584、argv 正常）→ `user-data-dir=…/chromium( |$)` 边界生效，不再被 `chromium-alt` 子串骗过。

## 5. A5：`window_closed` 主分支（✅）

```
bash tools/petctl.sh close        → "窗口已关（不会被看门狗自动开回来）"，写 state/window_closed
等 35s                            → 主窗口数量 0（watchdog 尊重 marker，未补窗），ws_clients=1（只剩 alt）
PET_FORCE_OPEN=1 petctl open      → marker 清除；2s 后主窗口 93607 起来（全屏生产 argv）
```

## 6. 附：环境终态

```
sidecar 90981  ppid=89584(plugin)  env: PET_HTTP_PORT=8123 / MALLOC_ARENA_MAX=2 / 无 PET_CAMERA
whoami pid=90981 token=f355c3a9  == sha256(state/llm_token)[:8]
主窗口 93607：fullscreen 864×1536、deny flag、mic=0、无调试口（parent=1542，由 petctl open→relaunch 脚本拉起）
alt 窗口 90713：chromium-alt，:9224 在
ws_clients=2  /api/health ok(theme night)
state/window_closed*：无
```

说明：最终主窗口是 `petctl open`（relaunch 脚本）拉起的，parent 是 systemd(1542)，不是 plugin child；argv 与 plugin 生产窗口一致、plugin watchdog 也认它（按 profile 边界）。如果你希望最终由 plugin 亲自管，只需清掉窗口后等一个 watchdog 周期（≈30s）即可，我可以再做一次。

## 7. 测试过程如实记录

- Lead 重启后原 alt 窗口已不存在（应该是重启的 stop 阶段被清）；我在 03:23:37 用 `PET_INSTANCE=alt … windowed 520×900 @40,80 :9224` 重建了它，用于页面观测，最终保留。
- **一次自伤**：我用 heredoc 把窗口 pattern 写进了当前 shell 的命令行，`petctl close` 的 `pgrep -f` 把该 shell 也匹配进去并 SIGTERM 掉了（close 本身仍完成：窗口关闭 + marker 写入）。这不是产品缺陷（普通 `bash tools/petctl.sh close` 的命令行不含该 pattern），但提醒：**任何把 profile pattern 内联进命令行的 wrapper 都会自匹配**，脚本里应避免。
- ② 的 SIGKILL 测试对用户是极端场景；正常关闭路径已由 ⑤ 覆盖（marker + 强制 open）。

---

## 8. 补充：单屏显示环境（864×1536+0+0）下的复核（03:31–03:36）

> Lead 通知：原 2560×1440 主屏不在，只剩一块竖屏 864×1536+0+0；plugin 侧 detect_pos 修复要下次 keyuyu 重启生效，shell 侧（relaunch_window.sh）即时生效。以下为本轮独立复核。

| 项 | 结果 |
|---|---|
| ① 侧车 kill -9（再验） | kill 90981 → 新 **94309 at +3.40s**（plugin child），HTTP 恢复 **+3.66s**；env `MALLOC_ARENA_MAX=2`；ws_clients 约 2s 后=2 |
| ② 窗口 kill → 补窗（新环境） | kill 94755 前的主窗口（03:31:40）→ plugin 补窗 **03:33:52（约 132s）**，新窗 94755 parent=89584。**慢的原因已定位**：plugin 旧 `detect_pos` 仍传 `--window-position=2048,0`（本机只有 864×1536 一块屏），Chromium 花很久才把窗口映射出来；`--start-fullscreen` 最终仍显示正常（截图 `docs/qa-shots/p1-newenv-fullscreen.png`） |
| ③ argv（plugin 窗口） | `--deny-permission-prompts` ✓、`mic=0` ✓、无调试口 ✓、`user-data-dir=…/chromium` ✓；但 `--window-position=2048,0`（待 plugin 侧修复生效） |
| ⑤ `window_closed` 主分支（新环境） | `petctl close`（03:34:48）→ 写全局 `state/window_closed`；**60s 内 watchdog 未补窗**（marker 生效）；`PET_FORCE_OPEN=1 petctl open`（03:35:54）→ marker 清除、**2s 内**开窗 95416 |
| shell 侧 detect_pos 修复 | ✅ 最终窗口 argv `--window-position=0,0`（不再是 2048,0）；截图 `docs/qa-shots/p1-newenv-shell-open.png`（864×1536 全屏，无调试口、HUD 正常） |
| 终态 | 主窗口 95416（fullscreen、position 0,0、script-launched ppid=1542）+ alt 90713（:9224）；sidecar 94309（plugin child, arena=2）；ws=2；health ok；无 marker |

**新增 P3（待 keyuyu 重启后复验）**：单屏环境下 plugin 旧 detect_pos 导致的 `--window-position=2048,0` 会让 watchdog 补窗很慢（~132s）。下次 keyuyu 重启（plugin 侧修复生效）后建议复查：① 新窗口 `--window-position` 是否 `0,0`；② SIGKILL 主窗口后补窗延迟是否回到 ≤40s。
**再次如实记录**：⑤a 我第二次把 profile pattern 内联进"调用 petctl close 的同一条命令"，pgrep 自匹配又把我自己的 shell SIGTERM 了（close 本身完成、marker 写入）。已确认这是测试 harness 的坑，不是产品缺陷；后续同类操作会把 petctl 调用放在**不含 pattern 的独立命令**里。

---

## 9. ② 修复后复验（keyuyu 03:37:54 重启，detect_pos + mainWindowPids 生效）

**环境**：node 97222（plugin），sidecar **97295**（plugin child，env `MALLOC_ARENA_MAX=2`，token 291d9333），
主窗口 97335 **`--window-position=0,0`**（detect_pos 修复已生效）、parent=97222。

**测试**：`SIGKILL` 主窗口 97335（03:38:51）→ 观察补窗与新窗口 argv：

```
new main window pid=97713  after 17.34s        ← 期望 ≤40s，通过
new argv: --window-position=0,0 | --start-fullscreen | --deny-permission-prompts
          | mic=0 | 无 --remote-debugging-port | ppid=97222（plugin）
残留子进程采样（kill 前 children=9）:
  t=0.3s → children=0；t=2.4…15.2s → 0；t=17.3s（新窗出现）→ 3（新窗自己的）
```

**结论**：
- 补窗延迟从修复前的 **43s / 104s / 132s** 降到 **17.34s**（≤40s 达标）✅
- 新窗口 `--window-position=0,0` ✅（单屏 detect_pos 修复）
- 本次 SIGKILL 后**没有复现"11 个残留子进程"**（首采样就 0），所以无法把提速单独归因给 `mainWindowPids()`；
  但 `mainWindowPids` 已落地（三处判断都换），逻辑上直接消除了那个误判源；两条修复叠加效果符合预期。
- 终态：主窗口 97713（fullscreen、0,0、生产 argv）+ alt 90713（`:9224`）；sidecar 97295（plugin child，arena=2）；ws=2；`/api/health ok`；无 marker。
  截图 `docs/qa-shots/p1-watchdog-recheck.png`（864×1536 全屏）。

> 测试插曲（非产品问题）：我第一次跑 ② 时正好撞上 Lead 的另一次 keyuyu 重启（sidecar 一度消失），
> 等 ready 后在**新构建**上重跑，数据以本节为准。

**P3 建议状态更新**：上一版建议"watchdog 只看无 `--type=` 的主进程"——Lead 已实现
（`mainWindowPids()`，watchdog / spawnWindow / autoRestart 三处），本节即为该修复后的运行时验证。
