# 刻鱼鱼

> ⚠️ **本文件写于 Windows 时期（2026-10-30/31），保留的是「功能与行为契约」的历史口径。**
> **当前实况（Linux / Radxa Orion O6，2026-11-07 定稿）以 `Linux迁移说明.md`、`Agent必读-这是ARM机器.md`、
> `刻鱼鱼-改动记录.md` 为准。** 关键对照：
>
> | 项 | 本文（Windows 时期） | 现在（Linux） |
> |---|---|---|
> | 识别 | CapsWriter-Offline `:6016`（`start_server.exe`） | **Paraformer-large + VAD + 标点 + 正则纠错**，`:6017`（GPU，约 73× 实时） |
> | 合成 | `runtime\python.exe api_v2.py`，`:9882/:9883` | **`GPT-SoVITS-engine/venv/bin/python api_v2.py`**，`:9880/:9881`（双实例，1.63×） |
> | 启动 | `启动刻鱼鱼识别.vbs` / `启动刻鱼鱼合成.vbs` / `start-keyuyu.ps1` | **`./启动刻鱼鱼.sh`**（全部 `.vbs/.ps1` 已删除） |
> | 引擎位置 | `D:\刻鱼鱼\...` | `~/刻鱼鱼/GPT-SoVITS-engine/`（含 venv + 模型 + keqing2026） |
> | 自启 | 手动双击脚本 | `keyuyu.service`（登录桌面后自动启动） |
> | 新增能力 | — | 逐句高亮（刻晴紫）、音频 HTTP Range、TTS 上限 4000 字、总结顺序（点评→视频→重点→弹幕→评论）、**中间「阅读」视图**（点左侧条目直接看文章）、**合成看门狗**、**已去掉「（音）」标记**（不显示也不合成） |
>
> 下文里凡是写 `D:\`、`.vbs`、`:6016`、`:9882/9883`、whisper、CapsWriter 的地方，都请按上表换成 Linux 的对应物。

以**刻晴**的视角替你看 B 站：订阅分区与 UP 主，把视频**音轨**下载下来转成文字，
再**分别**总结视频内容、弹幕、评论与重点，并把每一类合成为可播放的语音。

不是「看画面」：全程不分析视频帧，只看文字（音轨转写 + 弹幕 + 评论）。
**识别默认在本机跑 whisper.cpp，不联网、不花钱。**

- 插件源码：[`keyuyu/`](keyuyu)（junction 指向 `deepseek-harness-master/packages/plugin/keyuyu`）
- 已装进本机 Harness：`$DSH_HOME/profiles/desktop` 里多了一条 `@keyuyu/dsh-keyuyu`
- **交接从这里开始**：[`刻鱼鱼-交接文档.md`](刻鱼鱼-交接文档.md)（功能、流程、红线、注意事项、待办）
- 完整功能说明：[`刻鱼鱼-功能总结.md`](刻鱼鱼-功能总结.md)；改动全过程：[`刻鱼鱼-改动记录.md`](刻鱼鱼-改动记录.md)
- **状态：功能与流程已定稿**，只差语音合成。下面「行为契约」每一条都不得改动，除非明确要求。

## 行为契约（改代码前先看这张表）

| # | 规则 |
|---|---|
| 1 | **只读**：不发评论、不发弹幕、不点赞投币、不上传；B 站侧请求全部 GET；`bili_jct` 不随请求发出 |
| 2 | **看 = 音轨转文字，默认本地**（**Windows 时期**）：CapsWriter（Paraformer）离线识别；**Linux 上改为 `:6017` 的 GPU Paraformer + VAD + 标点**，可切 whisper.cpp；音轨不出本机；不许把默认改回云端 |
| 3 | **弹幕去重**：去空格标点后相同的只留第一条，其余完全不送进模型；刷屏压缩成 `？？？…`；单条截到 60 字 |
| 4 | **五类硬约束**：专名听不清加「（音）」、数字不许自相矛盾、引用单条 ≤20 字、刷屏写「（刷屏）」 |
| 5 | **重点**：3~6 条、每条一句、≤400 字；以「视频内容」为事实基准，不许另做判断 |
| 6 | **五类必须分开**：刻鱼鱼点评 / 视频内容 / 弹幕 / 评论 / 重点，各自一次请求、各自一段文字、各自一段音频，不许合并 |
| 7 | **刻鱼鱼点评**：以刻晴的立场写，200~500 字，先结论后理由；只依据转写＋弹幕＋评论，不许编造视频里没有的事实，数字与专名以已写好的三类总结为准 |
| 8 | **分区**：只认 15 个父分区 + 9 个实测子分区（子分区靠父分区 `tname` 过滤），不许凭文档改表 |
| 9 | **失败降级**：任一环节失败只记告警并降级，不许让整轮失败 |
| 10 | **密钥与 Cookie**：明文只存本机、接口不回传、密码框留空 = 不修改 |

## 现在能做什么

| 你的要求 | 实现 |
|---|---|
| 指定分区、关注 UP 主 | 15 个父分区 + 9 个实测子分区芯片，或自定义父分区号；UP 主按 mid 添加 |
| 看 UP 的新长视频 | 每个 UP 每轮取最新投稿，按时长门槛（默认 ≥10 分钟）筛 |
| 「看」= 音轨转文字 | `playurl` 取 dash 音轨 → ffmpeg 转 PCM → **CapsWriter 本地服务**（中文更准、快一个量级）/ whisper.cpp / 接口，三选一 |
| 视频内容 / 弹幕 / 评论**分开**总结 | 四类各一次模型请求，互不混淆（外加「重点片段」） |
| 刻鱼鱼点评 | 以刻晴的立场单独写一段判断，素材是转写＋弹幕＋评论，排在卡片最前 |
| 分开合成音频 | 默认只合成「刻鱼鱼点评」（RTF≈2.9，省时间），可切五类全合成；鱼塘里就地播放 |
| 专门的设置页填 API 地址与 Cookie | 设置 → 刻鱼鱼，`SESSDATA` / `bili_jct` / `buvid3` 只报「已保存」，不回显 |
| 同内容弹幕只看一条 | 去标点比对指纹，重复的完全不看 |
| 角色音色模型 | **GPT-SoVITS（自训 keqing 权重）**：2024 年训好的 `keqing-e10.ckpt` + `keqing_e8_s1280.pth`，参考音频只用来定调，不联网 |

## 怎么用

1. **重启桌面版 Harness**（宿主代码改动要重启才生效；只改配置才会热加载）。
2. 打开 **设置 → 刻鱼鱼**。
3. 填三块：接口（地址/密钥/模型）、B 站凭据（三项 Cookie）、订阅（分区与 UP 主）。
4. 点 **「准备本地识别」**：下载 ffmpeg + whisper + 模型（约 200 MB，一次就够）。
5. 点「测试接口」「测试 B 站」确认，再「开渔一轮」；也可以直接填 BV 号看单个视频。
6. 在对话框里也可以直接说「开渔」「看看 BV1xx…」——模型会调用 `keyuyu_*` 工具。

### 一键启动（源码版）

双击 **`启动刻鱼鱼源码版.vbs`**（隐藏窗口，不弹黑框）或 **`启动刻鱼鱼源码版.bat`**（控制台里看进度）：

- 依次拉起 CapsWriter（`6016`）、GPT-SoVITS v2pro（`9882`）、源码版 Harness（`19487`）；
- 已经在跑的服务会跳过，不会重复起；
- 三个都起来后自动用默认浏览器打开带 token 的地址；
- 排障时可以直接跑脚本：`powershell -File scripts\start-keyuyu.ps1 -NoBrowser`（只起服务不开浏览器）、`-Restart`（先停再起）。
- 要停就双击 **`关闭刻鱼鱼源码版.bat`**（停掉三个服务）。
- 工作区里带了一份 Node 兜底（`.tools\node`）；默认仍用 Harness 运行时那份，系统里没有了才用它。

## 本地方案

| 环节 | 用什么 | 落点 |
|---|---|---|
| 转码 | ffmpeg（自动下载的静态版） | `bin/ffmpeg.exe` |
| 识别（默认推荐） | CapsWriter-Offline：`start_server.exe`，`:6016` WebSocket，Paraformer + 标点模型 | `D:\刻鱼鱼\CapsWriter-Offline` |
| 识别（备选） | whisper.cpp（`whisper-cli.exe`，9 MB）+ ggml 模型 | `bin/whisper/`、`models/` |
| 合成 | **GPT-SoVITS**（`D:\刻鱼鱼\GPT-SoVITS-beta0217`，`:9880` + `:9881` 双实例，自己的 keqing 权重，RTF 0.58~0.99），或 OpenAI 兼容接口（IndexTTS2 已删） | `audio/<bvid>.<kind>.wav` |

- 识别三选一：`asrProvider = caps`（CapsWriter，中文更准、快一个量级）/ `local`（whisper）/ `api`。
- 用 `caps` 之前要**双击 `启动刻鱼鱼识别.vbs`**（在工作区根目录，后台启动不弹黑框）；否则会报「连不上 CapsWriter」。
  插件不自动启动它——PyInstaller 控制台程序从常驻进程拉起一定会弹黑框。

- 模型档位 `tiny` / `base` / `small-q5_1` / `small`，设置页直接切。
- whisper 线程数 = 核数减 4，最多 16。
- CapsWriter 的 ONNX 线程数是 `CapsWriter-Offline/config.py` 里的 `num_threads`（本机已从 6 调到 16，改完要重启服务）。
- 实测：29 分钟视频转写 7442 字、全流程 336 秒；40 分钟 9635 字、450 秒。
- 识别方式可切回接口（`asrProvider = api`）。

## 性能（2026-10-29 本机实测）

机器：Xeon E5-2698B v3（16 核 32 线程）/ 64 GB / Tesla T10 16 GB（sm_75；2026-10-30 由 Titan V 12 GB 换过来）/ Win10 19045 / D 盘 SSD / 高性能电源计划。

| 环节 | 改之前 | 现在 | 做了什么 |
|---|---|---|---|
| CapsWriter 转写（4 分 24 秒素材） | 9.8 秒 | **7.2 秒** | `num_threads` 6 → 16 |
| 转写 30 分 51 秒音频 | 50.7 秒 / 峰值内存 **624 MB** | 50.6 秒 / 峰值内存 **128 MB** | 流式：ffmpeg 边解码边按 60 秒发给 CapsWriter，不再把整段 PCM + base64 攒在内存里 |
| 五类总结 | 5 次串行请求 | 视频 / 弹幕 / 评论 **3 路并发**，再重点、再点评 | 五类仍然各自一次请求，只是不再互相等 |
| 弹幕 / 评论 / 音轨 | 串行 | 同时开工 | 转写不再排在两次网络请求后面 |
| 重看同一个视频 | 重新合成语音 | 文字没变就复用已有音频 | 记录文字指纹（sha1），比对一致就跳过合成 |
| 本轮综述 | 没填接口密钥时静默丢掉 | 和五类一样走已登录模型 | 修掉只走 HTTP 的旧逻辑 |

- 转写速度已经到 **37 倍实时**（30 分 51 秒音频 50.6 秒出字，RTF≈0.027），再往上调线程收益很小。
- **TTS 已换成 GPT-SoVITS**（2026-10-30）：IndexTTS2 的 RTF≈2.8、GPT 阶段占九成，已随引擎一起删掉，不再是备选。
- **GPT-SoVITS v2pro 实测**：用 `keqing2026` 的 v5dev 权重（`GPT_weights_v5dev\keqing-e15.ckpt`
  + `SoVITS_weights_v5dev\keqing_e8_s816_l32.pth`），单实例 RTF≈2.1；
  T10 显存够，启动器会自动开两个实例（`:9882` + `:9883`），长文本切块并行，603 字 RTF **1.17**（约 1.56 倍）。
  觉得还是慢就把 `ttsKinds` 改回 `review`，只合点评。
- **流水线并行**：视频/弹幕/评论一写完就开始合成，重点与点评并发（点评不依赖重点）——
  五类全合时预计省 1~3 分钟，只合点评也能省一轮模型调用。见改动记录 §31。
- **转写缓存**：同一个视频重看直接复用 `transcripts\<bvid>.txt`，不再下载 + 识别（省 1~3 分钟）。
- 改了 `lib/host/*.js` 要**重启 Harness** 才生效；只改设置会热加载。
- **换卡不提速**：Tesla T10 与 Titan V 跑同一段 143 字，推理 68.9 秒 vs 66.8 秒（RTF 2.87 vs 2.73）。
  T10 推理时 GPU 利用率只有 39%、功耗 46 W（上限 150 W）——瓶颈是 GPT 单流解码，不是算力。

## 只读保证

没有发评论、发弹幕、点赞、投币、收藏、关注、上传的任何入口：B 站侧请求全部 GET，
`bili_jct`（写操作的 csrf token）只存本机、从不随请求发出。

由 `tests/read-only.test.mjs` 强制执行：GET-only、主机白名单、11 条读接口白名单、
URL/头/体里出现 `csrf` 即失败、工具表只许那 4 个只读工具。

**唯一离开本机的数据**：交给模型做总结的文本（标题、简介、转写、弹幕样本、评论样本），
发往你自己在设置页填的接口地址。音轨不出本机。

## 安装 / 卸载（换机器时）

```powershell
# 安装
.\keyuyu\scripts\install.ps1
# 卸载
.\keyuyu\scripts\install.ps1 -Uninstall
```

脚本会自动找 `resources\runtime\cli\bin\dsh.cmd`，执行
`dsh plugin --profile desktop add "link:<插件目录>"`。

## 数据在哪

`$DSH_HOME/keyuyu/`（默认 `C:\Users\<你>\.dsh\keyuyu`，合计约 281 MB）：

- `settings.json` —— 设置（含 Cookie 与密钥，仅本机；固定放这里，不随数据目录搬家）
- `library.json` —— 鱼塘，每个视频一条记录
- `audio/<bvid>.<kind>.mp3` —— 五类合成都在这
- `bin/ffmpeg.exe`、`bin/whisper/`、`models/ggml-*.bin` —— 本地识别三件套
- `tmp/` —— 下载与转码的临时文件，用完即删

## 结构

```
keyuyu/
  cordis.patch.yml      插入 keyuyu 行，关掉官方品牌行与「轨迹」行
  src/event-types.ts    声明 keyuyu/video 事件（读取端白名单由它生成）
  lib/index.js          插件入口：提示词 + 工具 + 路由
  lib/host/bili.js      B 站：分区/UP/详情/弹幕/评论/音轨（含 wbi 签名，只读）
  lib/host/zones.js     实测的分区表（15 父 + 9 子）与子分区解析
  lib/host/media.js     ffmpeg 查找、下载、转码、通用下载
  lib/host/asr-local.js 本地 whisper：自动准备二进制与模型、跑识别
  lib/host/ai.js        接口模式：总结 / 接口识别 / 语音合成（OpenAI 兼容）
  lib/host/llm.js       Harness 模式：用登录的模型写总结（不用填密钥）
  lib/host/pipeline.js  开渔流水线、弹幕清洗与去重
  lib/host/prompt.js    刻晴人设 + 五类口径（含点评）+ 三条硬约束
  lib/host/routes.js    /api/keyuyu/*（走 connection.fetch，只对 owner 开放）
  lib/host/tools.js     keyuyu_state / fish / watch / summaries
  lib/assets/logo.png   品牌头像（128×128，同时内联进 client.js）
  lib/client.js         设置页 + 左侧鱼塘 + 对话卡片 + 右侧面板（手写 lazy-CJS bundle，仅依赖 react）
```

命令行工具（排障用）：

```powershell
node scripts\probe.mjs                          # 全链路自检（脱敏）
node scripts\zone-check.mjs 17 230 4            # 分区列表能不能取到
node scripts\watch-once.mjs BV1FbnS6FE3e        # 完整看一个视频（默认不合成）
node scripts\watch-once.mjs BV1FbnS6FE3e --tts  # 连合成一起
```

## 自测

```powershell
node --test keyuyu\tests\smoke.test.mjs keyuyu\tests\client-render.test.mjs keyuyu\tests\tools.test.mjs keyuyu\tests\routes.test.mjs keyuyu\tests\asr-local.test.mjs keyuyu\tests\read-only.test.mjs keyuyu\tests\contract.test.mjs
```

**50 个用例全过**：流水线（含弹幕去重 4→2、五类总结含点评）、真 React 渲染设置页与鱼塘三处（左侧、对话卡片、右侧），
宿主 11 条接口（含 `/select`、`/show`）、whisper 参数与二进制优先级、只读白名单，以及**行为契约**（上面那张表的机器版）。

契约测试 `tests/contract.test.mjs` 把「不许改」的规则写成断言：谁把默认识别改回云端、
把弹幕去重去掉、把重点改成整段复述、动分区表，测试立刻变红。测试把 `DSH_HOME` 指到临时目录。

## 已知限制

- **分区只给父分区提供「最新」列表**：子分区靠父分区 `tname` 过滤，翻 3 页仍为空会退回父分区并记日志。
  自定义分区号必须是那 15 个父分区之一。
- **弹幕是采样集**；有的视频官方统计就只有个位数弹幕，抓到的自然少。
- **专有名词仍有同音错误**（如「递归」听成「地规」）；现在会标「（音）」不假装听清。
- **语音合成要自己起服务**：双击 `启动刻鱼鱼合成.vbs`（引擎在 `D:\刻鱼鱼\GPT-SoVITS-beta0217`，`:9880` + `:9881`）。
  合成默认**只做「刻鱼鱼点评」**；要五类全合把 `ttsKinds` 切成 `all`（双实例下约 3~4 分钟）。
  音色来自自训权重，参考音频 + `ttsPromptText` 只用来定调。
- **本地方案只有 Windows 二进制**；其他平台把 `asrProvider` 切到 `api`。
- 单视频转写上限 `maxMinutes`（默认 90）。
- 只读：不写评论、不发弹幕、不点赞。
