# QA 证据审计（R1–R5 报告 vs `docs/QA-SUMMARY.md` / `docs/VERIFY.md`）

> 📌 **历史文档**。当前状态见 [README](../README.md) 与 [docs/LED-2026-11-20.md](LED-2026-11-20.md)；文档索引 [INDEX.md](INDEX.md)。

> 目的：按 Lead 要求，把 R1–R5 的"已修/已验"逐条对一遍证据强度，挑出**只在代码层确认、没有运行时验证**的，按补验优先级排。
> 本文只做审计，不改产品代码。审计时间：2026-11-16 22:4x（soak 60min 进行中）。

## 0. 证据分级（本文用）

| 级别 | 含义 |
|---|---|
| **E1 运行时** | 在生产环境（:8123 侧车 / :9223 窗口）用命令/截图/CDP 实测过行为 |
| **E2 单元/沙盒/独立实例** | 用 monkeypatch、假进程、独立端口实例（8127/8129）验证了逻辑，但**不是**生产进程端到端 |
| **E3 仅代码层** | 只 grep/读代码确认改动存在，未观察运行时行为 |
| **E4 未验证/待环境** | 需要 keyuyu 重启等前置条件，当前做不了 |

---

## 1. ⚠️ 已修但证据不足的清单（按补验优先级）

### P1 —— 一次 keyuyu 重启可以同时补验（约 5 分钟）

| # | 声称已修 | 当前证据 | 缺口 / 补验方法 |
|---|---|---|---|
| A1 | **插件侧车 kill -9 自愈**（退避 3s/10s/30s、第 3 次放弃） | **E3**：`index.js` `child.on('exit')`→`scheduleRestart`、`autoRestart` 先置 running、readiness 要求 `this.child.exitCode===null` 都在代码里 | 从未观察到真实重启。重启 keyuyu 后 `kill -9` 插件侧车 → 应 3s 内出 `pid 旧→新`、日志"3s 后自动重启侧车/侧车已自动恢复"、页面 0.7–3s 重连 |
| A2 | **插件窗口自愈**（watchdog 每 30s 补窗） | **E3**：watchdog 代码在；VERIFY §1 的"40s 内自动重开"是旧自述 | R3 我 kill 窗口后 50s 没重开，当时 plugin 已不认为自己 running（环境限制，不是反证）。重启 keyuyu 后 kill 窗口 → 应在 ≤40s 重开且新窗口无调试口 |
| A3 | **plugin `spawnWindow` 的"窗口已在"边界**（`( |$)`） | **E2**：代码已带边界；沙盒证明 pattern 不再命中 `chromium-alt` | 这个修好没修好，**keyuyu 重启本身就能验**：重启时 alt 窗口存在（现在就在）→ 若主窗口仍能正常打开 = 修复生效；若日志出现"窗口已在，跳过"且没有主窗口 = 没修好 |
| A4 | **生产窗口的 `--deny-permission-prompts`**（`if (!settings.mic) args.push(...)`） | **E3**：`index.js:349` 代码确认；只有 relaunch 窗口的 argv 实测过（E1） | 重启后 `ps -eo args \| grep remote-debugging` 不行（生产窗口无调试口），改用 `ps` 看 plugin 拉起的 chromium args 里有没有该 flag，且 URL 是 `mic=0` |
| A5 | **`window_closed` 主实例全局分支** | **E1（qa 分支）/ E3（主分支）**：`PET_INSTANCE=qa close` 只写 `window_closed-qa` 已实测；"主实例写全局 `state/window_closed`" 只读代码 | 低优先级；可在重启后顺手 `bash tools/petctl.sh close`（主实例）看是否写全局、watchdog 是否因此不补窗（验完删标记） |

### P2 —— 不依赖 keyuyu，可现在/稍后补

| # | 声称已修 | 当前证据 | 缺口 / 补验方法 |
|---|---|---|---|
| B1 | **记忆召回端到端**（`_looks_recall` + 召回片段注入） | **E2**：monkeypatch 抓真实 system，修后 669 字符含"具体片段/最近几轮"；单测 14 项过 | 没验过"真实 `/api/chat` 问一句召回型问题，回复是否真的用到旧片段而不再重复追问"。建议：用当前 pet.json 里已有的记忆（turns=11、summary 在），连续问 2 次召回型问题，看回复是否引用具体旧事、是否重复 |
| B2 | **`/api/keyuyu_audio` 64KB 分块后的内存** | **E4**：改动在 soak 期间落地，未测 | 等 23:33 soak 结束我测：5 次请求 10.3MB 文件，RSS delta 与旧"整文件读入"对照（旧实现已无 git 基线，用 delta 绝对值判断） |
| B3 | **VERIFY §1 "窗口自愈 40s 内"** | **无本轮证据**（旧自述）；代码层 watchdog 已改 | 同 A2，重启后一并验 |
| B4 | **`/api/chat` 首字延迟** 的"首字"语义 | **E3 文档 vs 代码**：`acceptance.py:111` 仍用**整条请求耗时**（`dt=time.time()-t0` 包住整个 chat）命名"首字" | 要么改断言（真·首 token 需要流式，当前桥非流式 → 建议改名"chat 总延迟"），要么改文档 |
| B5 | **表情不冻结** 判据 | **E3 代码 vs 文档**：`acceptance.py:213` 仍是 `max(ranges) > 0.003`（4 通道只要 1 个动），而 VERIFY 写"全部 > 0.004" | 建议断言改 "4 个通道都 > 0.003"（或文档改成实际判据） |

### P3 —— 文档层/旧功能，未独立运行时复验

| # | 内容 | 当前证据 | 说明 |
|---|---|---|---|
| C1 | 桌面菜单"启动桌宠" | **E3**（`petctl.sh:66` 已带 `PET_FORCE_OPEN=1`） | 没有真点 kdialog 菜单；逻辑与已验的 open 防护一致，风险低 |
| C2 | 打断 `speaking true→false`（VERIFY §4） | **E2/旧数据**：acceptance 的"打断接口"只断言 HTTP 200（`acceptance.py:139`），没有 speaking 断言；VERIFY 写的 `{speaking:true}→{speaking:false}` 是旧手工实测 | 可用 CDP 补一个小脚本（sayline 播放中 → interrupt → 读 `PET.audio.speaking`）；或至少把 acceptance 断言加强 |
| C3 | 偷看 B1（VERIFY §5） | **无运行时证据**（本轮没测过） | 需要模拟 `\|yaw\|>0.5`；可 CDP `PET.inject()` 造状态后看 `behaviour.mode/gaze` |
| C4 | 每日问候 / appear 触发（VERIFY §8） | **E3**（代码 `_maybe_greet` 逻辑 + 静音白名单） | 需要真实 appear 事件（可 `PET_FORCE_PRESENT` 不产生事件；要摄像头看到脸或造事件） |
| C5 | activity 的 read/doze/think 身体表现（VERIFY §10） | **E3/旧数据** | 本轮没复验 |
| C6 | 跨天 `midnight`（VERIFY §14） | **无运行时证据**（只验过 sit_long） | 需伪造日期/时间 |
| C7 | 浏览器侧夜间静音 `behaviour.quiet()`（VERIFY §15） | **E3**（代码在；服务端闸门是 E2） | 可 CDP 改本机时间不行，可用 `PET_FORCE_QUIET` 钩子 + 读 behaviour.quiet() |
| C8 | B 站 content 前端播放（气泡/口型/真出声） | **E2**：`/api/content/next` + WAV 有效性（PCM 16bit mono 48kHz 107.3s）验过；前端播放/口型/实际声音未 A/B 验 | 需要副屏窗口观察/录音 |
| C9 | QA-SUMMARY "六轮" | **E3 文档** | 实际是 5 轮（R1 全量 + R2/R3/R4/R5 回归，表里也只有 5 行）——措辞笔误 |
| C10 | QA-SUMMARY "约 26 个问题，全部已修或已判定" | **E3 措辞** | 与本文 A1–A5/B1–B5 的"代码级证据"并存；建议改成"全部已修，其中 N 条待运行时复验" |
| C11 | VERIFY §16 "只跑 25 分钟 soak（时间不够）" | **过时** | 已有 95 分钟归档 `state/soak-95min.csv`；60 分钟跑完后应更新 |

---

## 2. ✅ 已充分验证的项（E1，不再需要补）

| 项 | 证据 |
|---|---|
| caps 判定 / Mao MouthUp 兜底 | CDP：Mao missing=`[ParamMouthForm,ParamMouthOpenY]`；写入轨迹 `ParamMouthUp 0→0.752`；负向 mouthForm 97px 撇嘴；四模型 caps 表 |
| `_idSet` 换模型重置 | CDP：Mao→Haru→Hiyori→Wanko→Mao 的 missing 与 `_parameterIds` 完全一致（132/42/70/25） |
| 记忆水位 clamp（脏数据） | 单测 + 全量 acceptance 16/16 |
| 静音闸门（check/trigger/mind） | 单测 30 项 + 独立端口实例 8127/8128 端到端 |
| 摄像头不可用 | 独立实例 `/dev/video99`：stale/ok/fps/vision_age 正确、theme=dusk、页面零报错 |
| 端口冲突 | 独立实例占 8129：rc=3、单行错误、无 abort |
| HUD 对比度 | 截图取样：dusk 10.2 / day 11.3 / morning 14.9 / night 16.7 |
| 长文本气泡 / 未知 sayline | CDP：480→95 字、不遮脸；unknown id 不露 id |
| acceptance SKIP 计数 / memory SKIP | `--quick` 稳态 `10/10 通过，4 跳过` EXIT=0 |
| relaunch 边界（R4-01） | 运行时：主实例 relaunch 后 alt pid/13 进程不变 |
| petctl 多实例识别 / force-open 防护 | 运行时：default 未打开、alt=18936、无 force 时 rc=1 |
| 窗口 deny flag（relaunch 窗口） | 运行时：alt argv 有 flag、麦克风气泡消失（截图） |
| MouthUp 偏置无抖动 | CDP 写入序列：空闲 5.2s 翻转 0–1 次 |

---

## 3. 建议的补验顺序（给 Lead）

1. **用户预览结束后做一次 keyuyu 重启**（一次覆盖 A1–A4、B3），我 5 分钟内出结果；
2. 我随后做 **B2（audio 分块 RSS）**（soak 结束即可，不用重启）；
3. B1（记忆召回端到端）、C2（打断 speaking）我可以写小脚本补，半天内；
4. B4/B5/C9/C10/C11 是**文档/断言**问题，你改文字或我改测试脚本都行（B5 建议断言改"四通道都动"）；
5. C3–C8 属于"旧功能未复验"，不影响本次修复的信任度，可按需补。

## 4. 附：本轮审计用到的代码位置

- `tools/acceptance.py:111`（首字=总耗时）、`:139`（打断只断言 200）、`:213`（max(ranges)>0.003）
- `lib/host/pet/index.js:260-290`（scheduleRestart/autoRestart）、`:329`（spawnWindow 边界）、`:349`（deny flag）、watchdog `:313-315`
- `tools/petctl.sh:66`（menu start force flag）、`:83-88`（window_closed 主/副实例）
- `server/store.py:145-155`（水位 clamp）

---

## 5. 更新（2026-11-16 22:45，Lead 处理后的状态）

| 审计项 | 新状态 | 说明 |
|---|---|---|
| B1 记忆召回端到端 | **E1（Lead 侧）** | Lead 用新事实现场测：`成都/三天/行程表` 被后续召回问题正确引用且无重复追问（见 Lead 消息）。我仍会在 soak 结束后做一次**独立** E1 复跑（同一套问法，用 `pet.json` 现有记忆） |
| B4 "chat 首字" | **E3 代码已改** | `acceptance.py:115` 已改 "chat 总延迟 < 5s"；VERIFY §2 已改"总延迟 0.5~0.8s（没有流式，别叫首字）"。E1 待我重跑 acceptance |
| B5 表情不冻结判据 | **E3 代码已改** | `acceptance.py:217` 已改 `all(r > 0.002 for r in ranges)`、标签"四通道"；Lead 用 `PET_CDP_PORT=9224` 跑出 16/16、ranges=[0.011,0.010,0.014,0.017]。E1 待我重跑 |
| C9/C10/C11 文档 | **已改** | QA-SUMMARY 改为"五轮"、"5 条仍需运行时复验"；VERIFY §2 首字措辞已改 |
| 新残留（P3，代码层） | 新增 | ① `acceptance.py` 窗口断言 `pgrep -fc "user-data-dir=…/chromium"` **没有边界 `( |$)`** → 会子串命中 `chromium-alt/-qa/-main`，只有 alt 窗口时也会误判"副屏窗口存在"；② VERIFY §6 仍写 `# 全部 > 0.004`，与现断言 `> 0.002` 不一致 |
| 新增 | E1 | acceptance 支持 `PET_CDP_PORT`（`acceptance.py:19`），可对 alt 副窗口跑全量 |

---

## 6. 更新（2026-11-17 03:3x，keyuyu 重启后 P1 运行时复验完成）

详见 `docs/qa-p1-runtime-verify-2026-11-17.md`。

| 审计项 | 新状态 | 结果 |
|---|---|---|
| A1 侧车 kill -9 自愈 | **E1 ✅** | +3.32s 新 pid（plugin child，env arena=2），页面 +4.30s 恢复 |
| A2 窗口 watchdog | **E1 ⚠️ 部分** | 能补窗且是生产窗口，但 **SIGKILL 场景 43s/104s（>40s）**；marker 清除后正常补窗 28s。旁证：残留子进程 + stale SingletonLock 使 `pidsOf` 误判"窗口还在" |
| A3 生产窗口 argv | **E1 ✅** | deny flag / profile chromium / fullscreen 864×1536 / mic=0 / 无调试口 |
| A4 spawnWindow 边界 | **E1 ✅** | alt 存活时 plugin 两次正常拉起主窗口 |
| A5 window_closed 主分支 | **E1 ✅** | marker 期间 35s 不补窗；force open 清标记并 2s 开窗 |
| MALLOC_ARENA_MAX=2 | **E1 ✅** | 新侧车 env 实测已含 |
| 新增 P3 | — | VERIFY §1 "40s 内自动重开" 对 SIGKILL 不成立，建议限定为"正常关闭"或调整 watchdog 判定只看主进程 |

---

## 7. 更新（2026-11-17 03:39，② 修复后复验）

A2（窗口 watchdog）**E1 ✅（修复后）**：detect_pos + mainWindowPids 生效后，`SIGKILL` 主窗口 → **17.34s** 补窗（此前 43/104/132s），新窗 `--window-position=0,0`、生产 argv、parent=plugin。
详见 `docs/qa-p1-runtime-verify-2026-11-17.md` §9。**至此 P1 A1–A5 全部有 E1 运行时证据。**
