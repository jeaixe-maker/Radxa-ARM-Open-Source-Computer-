# RSS 对照组实验报告（2026-11-16 夜，soak 结束后）

> 📌 **历史文档**。当前状态见 [README](../README.md) 与 [docs/LED-2026-11-20.md](LED-2026-11-20.md)；文档索引 [INDEX.md](INDEX.md)。

> 目的：回答"侧车 RSS 阶梯式上涨是**分配器高水位**还是**逻辑泄漏**"。
> 授权：Lead 批准（soak 结束后跑 10 分钟对照组，允许短暂重启侧车）。
> 脚本：`tools/tests/rss_controls.py` / `rss_watch.py` / `analyze_soak.py` / `test_audio_rss.py`
> 数据：`docs/qa-data/r6-*`；本轮 soak 原始 CSV 也归档为 `docs/qa-data/r6-soak-60min.csv`。

## 结论（TL;DR）

**是分配器 / 视觉管线的高水位（阶梯式、有上限），不是逐帧逻辑泄漏。**

| 实验 | 时长 | RSS 变化 | 台阶 | 结论 |
|---|---|---|---|---|
| 默认（相机开，主 soak） | 60 min | 88.5 → 99.7 MB（+11.2） | +2.1 / +1.2 / +5.7 / +2.1，之后 **45 分钟纹丝不动** | 阶梯并非匀速 |
| **camera-off**（`PET_CAMERA=/dev/video99`） | 10 min | **54.8 → 54.8 MB（Δ0）** | 无 | 视觉管线贡献 ~28MB 基线；关掉后完全平 |
| **`MALLOC_ARENA_MAX=2`**（相机开） | 10 min | 56.8 → 82.7（+25.9，全部来自启动预热） | 仅 23:45:21 一次 +25.7，之后 **10 分钟平** | 限制 arenas 后不再出现后续台阶 |
| 附加（Lead 实验） | — | 30×`/api/state` + 60×`/api/health`：**Δ0** | — | HTTP/线程栈不是增长源 |
| **`/api/keyuyu_audio` ×5**（64KB 分块后） | ~5s | **99.7 → 99.7 MB（Δ0.0）**，线程 39→39 | — | 64KB 分块修复有效；每次 10.10MB 文件搬运不再累积 |

**判定逻辑**：
- 逻辑泄漏应表现为**每样本近似等量增长**；实测是"若干 +N MB 台阶 + 长平台"，且 45 分钟平台期分毫不动 → 不支持泄漏。
- 关掉视觉（camera-off）后 10 分钟完全平（54.8MB），说明台阶来自**视觉线程/OpenCV/V4L2 缓冲**在启动与运行初期按需增长。
- `MALLOC_ARENA_MAX=2` 后启动预热台阶之后不再有台阶（10min 平）→ 台阶与 **glibc/pymalloc arenas 高水位**一致。
- 量化：视觉管线常驻约 **+28MB**（54.8 → 82.7）；默认 arena 下高水位再多约 **+17MB**（82.7 → 99.7）。

---

## 1. 主 soak（60min，默认 env，pid=34941 全程未变）

```
样本 60，22:33:41–23:32:46，fps 14.8–15.6（均 15.1），崩溃 0
RSS: 88.5 → 99.7 MB
序列：88.5 90.6 91.8 91.8 91.8 91.9×10 … 97.6 97.6 99.7×46
最长平台：连续 46 个样本（22:47:42 起）|Δ|<0.3MB
台阶：22:34:41 +2.1 / 22:35:41 +1.2 / 22:45:42 +5.7 / 22:47:42 +2.1
```
`analyze_soak.py` 结论：存在 46 样本平台 → 更像阶梯/预热，而不是匀速泄漏。
（注：`state/soak-2233-contaminated.csv` 是 22:31 那次被重启污染的样本，已由 Lead 单独归档，不参与结论。）

## 2. camera-off 对照（10min，`PET_CAMERA=/dev/video99`）

```
起 pid=47890 ready=0.24s；采样 60 次/10s
rss 54.8 → 54.8 MB（Δ0.0），vdata 990.8MB 恒定，anon 29.0MB 恒定，threads 27–28
台阶：无
```
→ 没有视觉线程时 RSS 完全平，且总量比相机开时低 ~28MB。

## 3. `MALLOC_ARENA_MAX=2` 对照（10min，相机默认）

```
起 pid=49602 ready=0.24s
rss 56.8 →（23:45:21 一次 +25.7，视觉启动预热）→ 82.7，之后 10 分钟恒定
vdata 1110.4MB、anon 50.0MB 恒定，threads 39–40
台阶（除预热）：无
```
→ 限制 arenas 后，长时间运行没有后续台阶；预热台阶来自视觉管线初始化（与 camera-off 的差值一致）。

## 4. `/api/keyuyu_audio` 64KB 分块验证

```
pid=34941 bvid=BV1eyW46hEbe
#1..#5 每次 10.10MB，0.01–0.06s；RSS 99.7 → 99.7 MB（Δ0.0）；threads 39
```
→ 旧实现（整文件 `read()`）理论 5 次可暂增几十 MB；现实现 **delta 0.0**，分块有效。
（数据 `docs/qa-data/r6-audio-rss.json`。）

## 5. 顺带：alt 窗口全量 acceptance（`PET_CDP_PORT=9224 --allow-no-window`）

```
13/14 通过，1 跳过（EXIT=1）
PASS perform 前端执行 cheek=0.92 / sayline speaking=True / 表情不冻结 四通道 ranges=[0.01,0.006,0.01,0.013]
SKIP 副屏窗口存在  主窗口故意关着（--allow-no-window）      ← 新参数生效
FAIL content 有新片
```

**R6-01（P3，验收脚本时间感知问题，不是产品 bug）**：跑的时候是 **23:35（夜间静音 23:30–07:00）**，
`GET /api/content/next` 按设计返回 `content:null`（`link.trigger()` 先判 `quiet.can_speak("content")`）；
`/api/health.quiet.quiet=true` 可证。acceptance 的 content 断言没考虑静音，所以夜间跑必 FAIL。
建议：该断言用 `/api/content/next?force=1`（它本来就是"手动触发"语义），或静音时段 SKIP。
（为避免 alt 窗口真的播 107s review 音频，我没有跑 `?force=1` 做对照，结论来自代码+返回 null 的证据。）

## 6. 恢复后环境核验（⑥）

```
sidecar pid=51285（23:55:12 起，RSS 84.3MB @10s）
env: 仅 PET_HTTP_PORT=8123 / PET_WS_PORT=8124 —— 无 PET_CAMERA、无 MALLOC_ARENA_MAX（已恢复默认）
:8123 / :8124 监听=51285；:8125 桥=18434；alt 窗口 chromium-alt(32603) 存活，:9224 在
/api/whoami pid=51285 token=d487263e（= state/llm_token 指纹，与插件启动时一致）
/api/health ok，theme=night
pet.json: turns=22 / summarized_upto=22（acceptance 新增 1 轮对话；summary 未被破坏）
```

## 7. 建议

1. **不用为进一步"泄漏"改代码**；如果要压 RSS 高水位，可在 plugin 的侧车 env 里加 `MALLOC_ARENA_MAX=2`
   （实测 10min 稳态 82.7MB vs 默认 99.7MB，约省 17MB；代价：分配性能略降，可接受）。
2. 视觉线程贡献约 28MB 是合理的（OpenCV/V4L2 + 模型）；camera-off 54.8MB 可当"无视觉基线"。
3. 想彻底确认，可挂一个 4h soak（有 45 分钟平台数据，风险低）；有 `analyze_soak.py` 直接出结论。
4. **R6-01**：`acceptance.py` 的 content 断言改成 `?force=1` 或在 `quiet.quiet` 时 SKIP。
5. 证据都归档在 `docs/qa-data/r6-*`，可随时复跑 `tools/tests/rss_controls.py --phase camera-off|arena|restore`。

## 8. 实验期间影响（如实记录）

- 每组对照重启侧车 ~0.3s（含视觉重新初始化）；alt 窗口会短暂断线后自动重连。
- 对照组共用时约 21 分钟（camera-off 10 + arena 10 + 两次恢复）。
- 结束后已恢复默认侧车（无对照 env），alt 窗口、端口、token 均已核验。
