# 2026-11-29 变更记录

> 一天做完的事：定稿模型接入并命名 **keyuyu**、人脸检测跑上 **NPU**、新增**桌宠后台网页**
> （心情/状态/记忆管理/全部对话）、对话保留放宽到 200 条、桌宠窗口调试期**窗口化不钉死**、
> HUD 加**粉色活动字**与角色下方**科幻直角内心话长条**、桌面「桌宠后台」图标。

---

## 1. 模型：定稿版接入并命名为 keyuyu

| 项 | 内容 |
|---|---|
| 来源 | `/home/radxa/Desktop/ARM/Live2D_Export_20261127/char2_purple_sword/runtime_neck_ai_v3`（2026-11-27 最终版 v3） |
| 安装位置 | `web/models/keyuyu/`（moc3 v5、3 张 4096 贴图、5 动作 + 5 表情、EyeBlink/LipSync 分组齐全） |
| 改名 | 原 `purple_sword` → **`keyuyu`**（目录 + `keyuyu.model3.json`；内部文件引用不变） |
| 设置 | `petModel = keyuyu`；插件默认值 = `keyuyu` |
| 设置页模型列表 | **只保留 3 个**：`keyuyu`（显示「刻鱼鱼」）、`Hiyori`、`Mao`（Haru/Wanko 目录保留但不在列表） |
| 验证 | 窗口 URL `?model=keyuyu`、侧车 `PET_MODEL=keyuyu`、全屏/窗口化渲染正常 |

## 2. 视觉：NPU 人脸检测（强制）

| 项 | 内容 |
|---|---|
| worker | `server/npu_detect_worker.py`：`.venv-npu` + `libnoe` + `centerface.cix`，Unix socket `/tmp/pet_npu_detect.sock` |
| 主进程 | `server/vision.py` 新增 `NpuFaceDetector` + `_detect()`；输出格式与 YuNet 一致（下游零改动） |
| 切换 | `PET_DETECTOR=npu`（插件启动侧车时写死；异常自动回退 CPU YuNet） |
| 性能 | 纯推理 **7.3ms/帧**（~137 FPS @640×640）；整链路 22~25ms；CPU YuNet 对照 ~30ms |
| 分辨率结论 | 1080p 整帧 36.9ms（27 FPS），但模型输入固定 640 → 精度不随输入分辨率提升；小脸需分块（89ms）或重编大输入模型 |
| 健壮性 | 父进程看门狗（父死即退）；NPU 运行时析构崩溃隔离；空检测 postprocess 崩溃已捕获 |
| 关键坑 | heat 输出需乘 `scale/255` 恢复置信度；输入必须 uint8 RGB NCHW |
| 工具 | `tools/npu_vision_demo.py`（可视化）、`tools/test_npu_vision.py`（ALL PASS） |

## 3. 桌宠后台网页（新）

`http://127.0.0.1:8123/admin.html`（`web/admin.html`，侧车静态服务，无需重启）

- **状态**：视觉 / 主题 / 静音时段 / B站联动 / 久坐 / 灯带
- **心情**：心情值（条形图 + 开心/平静/低落）、精力、好感、当前活动、内心话（2.5s 刷新）
- **语音 / 配置**：语音对话开关、麦克风、最近听到 / 最近回复
- **记忆管理**：对话轮数、摘要水位、记忆摘要；压缩记忆 / 清空摘要
- **灯带**：在线状态、帧数、当前模式；6 色块手动试灯 + 关灯
- **说过的话**：**全部对话记录**（时间正序、`#序号 + 月-日 时:分`），单条 ✕ 删除、「清空全部对话」；页内可直接发消息
- 截图：`docs/images/admin-page.png`

## 4. 记忆 / 对话管理 API

```
POST /api/chat/history/delete {"index":N}   删单条（摘要水位自动 -1）
POST /api/chat/history/clear                清空全部对话
POST /api/memory/clear                      只清摘要（水位推到末尾）
GET  /api/chat/history                      返回项带绝对下标 i，n 上限 500
```

- `server/store.py` 新增 `chat_delete / chat_clear / summary_clear`
- 保留上限：`store.remember` 40 → **200 条**
- 说明：40 条上限时代被裁掉的老对话无法恢复

## 5. 桌宠窗口：调试期不再钉死

- 插件 `spawnWindow` 默认**窗口化**：440×800，摆当前屏右侧（x = 屏宽−440−20，y 居中），不再 `--start-fullscreen`
- 窗口可拖动/缩放/关闭；补窗看门狗只在启动后**前 5 分钟**生效，之后手动关掉就保持关闭
- 以后买 DP 口副屏要钉住：设 **`PET_WINDOW_FULLSCREEN=1`** 恢复 864×1536 + 全屏（落副屏/主屏原点）
- 尺寸可临时用 `PET_WINDOW_WIDTH` / `PET_WINDOW_HEIGHT` 覆盖
- 截图：`docs/images/pet-windowed.png`

## 6. HUD：时间旁边显示当前活动（粉色）

- `web/index.html` HUD 时钟旁新增 `<span id="activity">`；`web/style.css` 粉色 `#ff9ecb` 微光小字
- `web/app.js` 映射：`rest→休息 / watch→看视频 / read→读书 / think→思考 / doze→打盹 / play→玩 / sit→坐着 / chat→聊天`
- 数据源：`/api/mind` 的 `activity`；加载时 + 每 30s 补拉（mind 广播 40~120s 一次），WS `mind` 到达也更新
- 截图：`docs/images/pet-activity.png`

## 7. 角色下方「内心话」科幻直角长条

- 位置：角色脚下（`#thought`，fixed `bottom:24px` 居中）；数据 = `/api/mind` 的 `thought`
- **最终形态（用户选型：科幻直角长条）**：
  - 直角矩形（`border-radius: 0`）、粉色霓虹细边框 + 外发光
  - 左上 / 右下切角刻度（`::before`/`::after` 直角括号）
  - 背景横向扫描线纹理（`repeating-linear-gradient`）
  - 等宽字体 + 字距（`Noto Sans Mono CJK SC`），前面三根柱状均衡器（`steps()` 跳动）
  - 单行不换行，超长省略号
- 行为：thought 变化时出现，**12 秒淡出**；她开口说话时自动让位；加载 / 每 30s 轮询补拉
- 调试接口：`window.PET.showThought(text, hold)`、`window.PET.setThoughtStyle('')`
- 其他形态（保留）：`cloud` 云朵光环 / `mist` 云雾渐隐 / `glossy` 糖瓷胶囊 —— `data-style` 切换
- 截图：`docs/images/pet-thought.png`、形态对比 `docs/images/thought-styles.png`

## 8. 桌面入口

| 图标 | 作用 |
|---|---|
| **桌宠后台**（新） | `tools/open_admin.sh` → 浏览器打开 `admin.html`；侧车没跑会弹提示但页面照开 |
| 桌宠控制（原有） | `petctl.sh menu`：状态 / 开关 / 换模型 |

- 桌面文件 `~/Desktop/桌宠后台.desktop`（chmod +x、gio `metadata::trusted=true`）
- 应用菜单副本 `~/.local/share/applications/桌宠后台.desktop`
- 支持 `./tools/open_admin.sh --no-open` 只打印 URL

## 9. 其它修复

- 摄像头自动探测：跳过无名虚拟节点（`video-cixdec0`），无摄像头时报「没找到摄像头」
- 静态资源缓存：`server/app.py` 对非 `/api/` 响应加 `Cache-Control: no-store`（此前旧 `index.html` 被缓存，改页面要硬刷新）
- 调试口：桌宠窗口启动加 `--remote-debugging-port=9224`，配合 `tools/cdp.py --port 9224`（eval / reload / shot / console）

## 10. 桌宠项目迁入 `~/刻鱼鱼/live2d-pet`（03:15）

- 整个项目（1.1 GB：server / web / models / firmware / docs / tools / 两个 venv / state）从
  `~/Desktop/ARM/live2d-pet` **移动到 `~/刻鱼鱼/live2d-pet`**，与 keyuyu 同一目录。
- 同步修改：插件 `DEFAULTS.dir` 与 `settings.js petDir`、`~/.dsh-src-run/keyuyu/settings.json` 的 `petDir`、
  桌面图标「桌宠控制 / 桌宠后台 / 摄像头预览」的 `Exec`、应用菜单副本；
  项目内部所有旧绝对路径（含两个 venv 的 shebang / activate）已批量替换。
- 移动后验证（全部通过）：
  - 服务：6017 / 9880 / 9881 / 19487 / 8123 / 8124 / 8125 全在听
  - 桌宠：窗口 440×800 打开、模型 keyuyu 正常渲染、HUD「03:15 休息」
  - 后台页 `admin.html` 200；`/api/health`、`/api/mind`、`/api/led`（144 颗 / `/dev/ttyACM0`）正常
  - `tools/acceptance.py` **11/11 通过**（4 跳过）
  - `tools/test_npu_vision.py` **ALL PASS**（检测器 = npu）
  - `tools/test_led_effects.py` **21/21 通过**
- 顺带修：灯效测试的「纯呼吸」阈值原来写死 `min >= 190`，与 11-21 起的深呼吸配置（`breath_low=90`）冲突，
  已改成跟随配置的 `breath_low`。

## 涉及文件

```
server/npu_detect_worker.py      新增（NPU centerface worker）
server/vision.py                 NPU 检测器 + CPU 回退 + 摄像头探测 + 无名节点过滤
server/store.py                  chat_delete / chat_clear / summary_clear；保留 200
server/app.py                    历史带下标 + 删除/清空接口 + 静态 no-store
web/admin.html                   新增（桌宠后台）
web/index.html                   HUD 活动 + 内心话元素 + 资源版本号
web/style.css                    活动粉字 + 内心话科幻长条 + 三种变体
web/app.js                       活动标签/轮询 + 内心话显示逻辑 + 样式切换
web/models/keyuyu/               定稿模型（7.4MB）
tools/open_admin.sh              新增（桌面入口）
tools/npu_vision_demo.py         新增
tools/test_npu_vision.py         新增
tools/restart_sidecar.sh         PET_DETECTOR=npu
packages/plugin/keyuyu/lib/host/settings.js   白名单 keyuyu/Hiyori/Mao + 默认 keyuyu
packages/plugin/keyuyu/lib/host/pet/index.js  窗口化 + 看门狗 5min + CDP 9224
packages/plugin/keyuyu/lib/client.js          模型下拉 刻鱼鱼/Hiyori/Mao
```

## 验证

| 项 | 结果 |
|---|---|
| 模型 | 窗口 `?model=keyuyu` 正常渲染（`docs/images/keyuyu-window.png`） |
| NPU | `tools/test_npu_vision.py` ALL PASS；Lena 1 脸 score 0.8；demo 2 脸 22ms |
| 后台页 | headless 截图正常；记忆接口单测（增删/越界/清摘要/清对话）全过 |
| 桌面图标 | 双击实测 → 浏览器打开后台页 |
| HUD 活动 | CDP 核实 `activity="休息"`，样式 `rgb(255,158,203)` |
| 内心话 | CDP 核实 `#thought.show` + 真实 mind tick 文本，截图确认科幻长条 |
| 窗口 | `440x800` 窗口化、可拖动、关闭不再自动弹回 |

## 最终状态（收工）

```
侧车 :8123 ✅   Harness :19487 ✅   ASR :6017 ✅   TTS :9880 ✅
模型：keyuyu    视觉：NPU（强制）   窗口：窗口化 440×800（调试期不钉死）
后台：http://127.0.0.1:8123/admin.html（桌面图标「桌宠后台」）
HUD：时间+粉色活动字；角色下方科幻直角长条显示内心话
待办：买 DP 口副屏后设 PET_WINDOW_FULLSCREEN=1 钉到副屏；摄像头插回后视觉自动恢复
```
