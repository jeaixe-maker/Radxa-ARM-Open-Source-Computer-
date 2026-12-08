# v5：桌宠接入刻鱼鱼（DSH 插件），随 Harness 一起启动

> 📌 **历史文档**。当前状态见 [README.md](README.md) 与 [docs/LED-2026-11-20.md](docs/LED-2026-11-20.md)；文档索引 [docs/INDEX.md](docs/INDEX.md)。

> 2026-11-16 05:55｜状态：**待确认**
> 上级文档：`PLAN-LLM桌宠.md`（心智架构 v4.1）、`REVIEW-v4-评审.md`（6 处修正）
> 本文只解决一件事：**它是刻鱼鱼的一部分，不是一个独立程序。**

---

## 0. 一句话

把桌宠做成 `@keyuyu/dsh-keyuyu` 插件里的一个**宿主模块**：
`keyuyu.service` 起 Harness → 插件 `apply()` → 拉起 Python 视觉服务 + 副屏窗口；
LLM 走 Harness **已登录的模型**（`host.summarize`），**不再需要 API key**。

---

## 1. 为什么这样最好（对比三个方案）

| 方案 | LLM | 启动 | 工作量 | 结论 |
|---|---|---|---|---|
| A. 独立进程 + 自己配 key | 要 key | 自己写 systemd | 中 | ❌ 卡在 key |
| B. 新插件 `@keyuyu/dsh-pet` | **免 key** | 随 Harness | 大（pnpm link + profile + 构建） | 可行但重 |
| **C. 并入 keyuyu 插件（推荐）** | **免 key** | **随 Harness** | 小 | ✅ |

**选 C 的理由**：
1. keyuyu 插件已经注册了 `/api` 路由、有设置页、有 `host.summarize`、能 `spawn` 子进程（`asr-caps.js` 已在用）；
2. 生命周期天然对齐：`keyuyu.service` 起来它就起来，`--stop` 它就停；
3. 不用动 `pnpm install` / `tsdown` / profile 补丁，只加几个 `.js` 文件；
4. 后期要拆成独立插件，把 `lib/host/pet/` 整目录搬走即可。

---

## 2. 拓扑

```
keyuyu.service（已存在，登录后自启）
  └─ Harness 进程（node, :19487）
       ├─ @keyuyu/dsh-keyuyu 插件
       │    ├─ 原有：鱼塘 / 总结 / TTS / ASR
       │    └─ 新增：PetHost（lib/host/pet/）
       │         ├─ 内部 HTTP 桥 :8125  ── POST /complete → host.summarize()
       │         ├─ spawn: python server/app.py（:8123 页面 / :8124 WS）
       │         └─ spawn: chromium --app=:8123（副屏 864×1536 全屏）
       └─ …
```

**为什么要有内部桥（8125）**：Harness 的 `/api` 路由只对"宿主认可的页面"开放（owner peer），
Python 进程调不进去。所以插件自己起一个**只监听 127.0.0.1** 的小 HTTP 服务，
Python 的 `mind.py` 调它拿补全。它不需要 token，因为端口只在本机、只回纯文本。

---

## 3. 启动与停止（关键：幂等 + 不拖垮 Harness）

### 3.1 启动时序

```
plugin apply()
  └─ settings.petEnabled ? PetHost.start() : skip
       ├─ 1. 探测 :8123：已在服务 → 复用，不重复拉起
       ├─ 2. 生成 run-id，写 state/pet.pid
       ├─ 3. spawn python（cwd=live2d-pet，env 见下）
       ├─ 4. 轮询 /api/state 直到 ready（≤15s），失败则记日志并放弃（不抛）
       ├─ 5. spawn chromium（仅当 DISPLAY 存在且窗口未在）
       └─ 6. 起内部桥 :8125（若端口占用则报错但继续）
```

环境变量传给 Python：

```
PET_LLM_URL=http://127.0.0.1:8125/complete     # 心智用的模型桥
PET_LLM_TIMEOUT=8000
PET_HTTP_PORT=8123 / PET_WS_PORT=8124
PET_CAMERA=/dev/video3
```

### 3.2 停止

- `ctx.effect(() => () => pet.stop())`：插件卸载（systemctl stop / 重启 Harness）时执行。
- 停止顺序：先杀 chromium（避免黑屏残留）→ 再 SIGTERM python → 2s 后 SIGKILL。
- **只杀自己拉起的子进程**（记 pid + 启动时间），绝不 `pkill -f chromium`。
- Harness 崩溃时子进程成孤儿：Python 侧加"父进程 watchdog"（`os.getppid()` 变了就自杀）。

### 3.3 幂等

- 端口已占用且 `/api/state` 可读 → 认为"已在跑"，只补起缺失的窗口。
- 同一 profile 内重复 apply（热重载）不重复 spawn。

---

## 4. 心智怎么拿到模型（免 key）

`lib/host/pet/bridge.js`：

```js
createServer(async (req, res) => {
  // 只接受 127.0.0.1，且路径必须是 /complete
  const { system, user, json } = await readJson(req)
  const text = await host.summarize({ system, user, maxTokens: json ? 220 : 160 })
  res.end(JSON.stringify({ text }))
})
```

- `host.summarize` 就是 keyuyu 现在用的通道，路由自动选 `deepseek-account / deepseek-flash`。
- 支持 `json: true` 时在 system 里追加"只输出 JSON"的约束（Harness 不保证 `response_format`，所以**校验在 Python 侧**）。
- 失败/超时 → Python 退回规则心智，不阻塞。

> 这也是为什么不需要 key：Harness 用的是登录态 token，不是 API key。

---

## 5. 设置项（加到 keyuyu 设置页）

| key | 默认 | 说明 |
|---|---|---|
| `petEnabled` | `true` | 随刻鱼鱼启动 |
| `petScreen` | `2` | 副屏序号（1=主屏） |
| `petModel` | `Mao` | 桌宠模型 |
| `petMind` | `harness` | `harness`（免 key）/ `http`（自带 base+key）/ `rules`（纯规则） |
| `petTickSec` | `25` | 生活通道心跳 |

设置页只加一个「桌宠」小节：开关 + 模型下拉 + "现在打开/关闭"。

---

## 6. 文件改动

### 插件侧（`deepseek-harness-master/packages/plugin/keyuyu/`）

| 文件 | 改动 |
|---|---|
| `lib/host/pet/index.js`（新） | `PetHost`：start/stop/status、幂等、子进程管理 |
| `lib/host/pet/bridge.js`（新） | 内部 LLM 桥（127.0.0.1:8125） |
| `lib/host/pet/launch.js`（新） | 拼命令行、探测端口、等 ready |
| `lib/host/settings.js` | 加 5 个 `pet*` 字段（含默认值与校验） |
| `lib/index.js` | `apply()` 里实例化 PetHost + `ctx.effect` 清理 |
| `lib/host/routes.js` | `/api/pet/status`、`/api/pet/start`、`/api/pet/stop` |
| `lib/client.js` | 设置页加「桌宠」小节（第二阶段） |

### 桌宠侧（`/home/radxa/刻鱼鱼/live2d-pet/`）

| 文件 | 改动 |
|---|---|
| `server/mind.py`（新） | 心智循环：`PET_LLM_URL` 有值走桥，否则规则 |
| `server/app.py` | 读 env 端口；加 `/api/llm` 代理（可选，供调试） |
| `run.sh` | 保留（手动调试用），插件启动走 `python server/app.py` 直连 |
| `state/pet.pid` | 由 Python 自己写，父进程 watchdog 用 |

**不动**：`vision.py`、`web/*`、TTS 预渲染、副屏全屏参数。

---

## 7. 风险与对策

| 风险 | 对策 |
|---|---|
| 插件里 spawn 失败拖垮 Harness | 全部 try/catch；启动失败只记日志，设置页显示"桌宠未启动" |
| Harness 热重载重复 spawn | 端口探测 + pidfile 幂等 |
| Harness 崩了留孤儿进程 | Python 监视 `os.getppid()`，变了就退出 |
| 8123/8125 端口被占 | 探测后改用 8125+1..+9，写回 env |
| 副屏没接/没 DISPLAY | 跳过窗口，只跑服务；日志提示 |
| 与 keyuyu 的 TTS 抢 GPU | 桌宠只用预渲染台词；实时 TTS 复用现成实例，不新起 |
| 改插件包影响主线 | 新代码全放 `lib/host/pet/`，`index.js` 只加 3 行；可一键关 `petEnabled` |

---

## 8. 里程碑（接入部分）

| 步骤 | 内容 | 工期 |
|---|---|---|
| **I0** | `PetHost` 骨架：spawn/stop + 幂等 + 端口探测 | 0.5 天 |
| **I1** | 内部 LLM 桥 + Python `mind.py` 打通（先用规则、再切 harness） | 0.5 天 |
| **I2** | 设置项 + `/api/pet/*` + 设置页小节 | 0.5 天 |
| **I3** | 生命周期打磨：父进程 watchdog、崩溃重启、日志 | 0.5 天 |

> 和 v4.1 的心智开发（D0–D7）可以并行：接入先做 I0，心智先做 D0，两边在 I1 汇合。

---

## 9. 待你确认

1. **改 keyuyu 插件包**（推荐，加 `lib/host/pet/`）还是**新建独立插件**？
2. 桌宠**默认随刻鱼鱼启动**，还是设置里默认关、手动开？
3. 副屏固定第 2 块屏，还是要能在设置里选？
4. 心智默认走 `harness`（免 key）——确认这符合你的预期？
5. 现在开始 I0 + D0，还是等你把这版计划看完？
