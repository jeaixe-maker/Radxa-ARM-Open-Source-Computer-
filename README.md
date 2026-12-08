# ARM 资料包（系统配置 + 桌面 + Waydroid + 刻鱼鱼）

> **2026-11-07 定稿 · 2026-11-29 更新。** 本机是本地 AI 工作站：**GPU 负责转写与合成**；
> **NPU 已于 2026-11-15 重新启用**（内存上限 1 GB；11-29 起用于桌宠人脸检测）。
> 主力应用刻鱼鱼自包含在 `~/刻鱼鱼/`，**登录桌面后自动启动**；**整盘镜像备份已完成并验证**。
> 当前完整口径见 `~/刻鱼鱼/Agent必读-这是ARM机器.md`；历史定稿清单见 `AGENT-HANDOVER.md` **§13**。

本目录记录 Radxa Orion O6 上的工作：**整机系统配置**、**桌面/登录管理器**、**Waydroid 3D 排查**，
以及这台机器真正的主业 —— **刻鱼鱼**（DeepSeek Harness 插件）与 **Live2D 副屏桌宠**；
算力分工：**GPU 转写/合成 + NPU 视觉**。

**这台机器是什么**：一台本地 AI 工作站。显示永远走核显（Mali），算力分两路：
**TITAN V 同时负责转写与合成**（NPU 于 2026-11-06 曾关闭清理，**2026-11-15 已重新启用、内存限 1 GB**，
11-29 起用于桌宠人脸检测，详见 `~/刻鱼鱼/Agent必读-这是ARM机器.md` §3.7）；不做 3D 游戏。


## 使用方法(以DeepSeek Harness为例子)
1.打包下载全部文件 
2.将解压后得到的文件夹设置成DeepSeek Harness的工作区
3.将操作权限设置为完全权限
4.告诉DeepSeek Harness Sudo权限：user:radxa passwd:radxa
5.让DeepSeek Harness仔细看所有.md文件
完成上诉操作后就可以提出你的问题 
例如：帮我安装配置这台机器能够启动的Waydroid 帮我安装配置语音合成 帮我安装配置语音转文字 帮我安装配置桌宠 


## 哪些文件没有包含？需要自己下载（前面读过了.md 喊DSH帮你下载即可）
1.GPT-SoVITS-engine（和语音模型）2.语音转文字 3.live2d相关的全部（涉及到商用授权）

## 先看

- **[2026-11-06-变更记录.md](2026-11-06-变更记录.md) —— 定稿那天改了什么**
  - 时间线、桌面/登录、刻鱼鱼 GPU 化、NPU 关闭→重新启用、DP 副屏坑、9 个坑与修法、验收命令
- **[系统镜像备份-说明.md](系统镜像备份-说明.md) —— 动系统之前先做整盘镜像**
  - ARM 板没有 x86 的救援体系：关机拆 NVMe → 另一台电脑的 PE 里 `RawCopy.exe` 整盘拷
  - **必看坑**：PE 会给所有分区挂盘符，先用 DG 看、再 `mountvol X: /d` 卸载，否则 START 报错
- **[AGENT-HANDOVER.md](AGENT-HANDOVER.md) —— 给下一位 Agent 的入口**
  - 30 秒状态、阅读顺序、**红线（11 条不能做的事）**、验证命令、故障恢复、未完成事项
  - 如果你是接手的 AI Agent，从这份开始；**ARM 特殊性**另见 `~/刻鱼鱼/Agent必读-这是ARM机器.md`
- **`~/刻鱼鱼/`（不在本包内，但最重要）—— 本机主力应用**
  - 源码版 Harness(:19487) + GPU 转写(:6017) + GPT-SoVITS 合成(:9880/:9881)
  - 启动：`cd ~/刻鱼鱼 && ./启动刻鱼鱼.sh`；细节见 `AGENT-HANDOVER.md` **§11**
- **[桌面与登录管理器-20261106.md](桌面与登录管理器-20261106.md) —— 桌面收敛成「只有 KDE」的完整记录**
  - GDM → SDDM(Breeze) 迁移、`xorg.conf` 绑 `card1`、`revert-to-gdm.sh` 把图形界面搞没的事故与修法
  - 改过桌面/登录界面、或要动显示相关配置，**先读这份**
- **[浏览器GPU加速-修复记录-20261130.md](浏览器GPU加速-修复记录-20261130.md) —— Firefox 硬件加速修复（2026-11-30）**
  - 修前 `Compositing: WebRender (Software)`、WebGL 创建失败、一页吃掉 130%+ CPU；修后 `WebRender` + `WebGL → zink/Mali-G720`
  - 两层根因：Firefox 把 TITAN V（0x10de:0x1d81）当系统显卡命中 OLD_NVIDIA 黑名单；Wayland 下 CIX EGL 默认选 ARM 专有 EGL（仅 GLES）
  - 复现/自检：`scripts/11-fix-firefox-gpu.sh --check`；证据：`captures/firefox-gfx-20261130.txt`
- [OrionO6-系统配置-操作全记录.md](OrionO6-系统配置-操作全记录.md)
  - 换国内源、中文输入法、KDE Plasma、Firefox 默认、桌面启动器
  - NVIDIA TITAN V 驱动（计算专用，显示留核显）、CUDA 12.6 + 自编译 PyTorch sm_70
  - GPT-SoVITS 语音合成环境、GPU 推理实测（比 CPU 快 17~20 倍）
  - 禁止熄屏/休眠、音频播放器、踩过的 10 个坑与回滚方式
- [NPU/NPU.MD](NPU/NPU.MD)
  - NPU（`/dev/aipu`）折腾记录：硬件正常、1.2 GHz 满频；ONNX 路线废，**`.cix` + libnoe 路线可用**
  - 2026-11-06 曾关闭清理（释放 7.7 GB）；**2026-11-15 已重新启用**（改 dkms 源码把 iova 从 3GB→2GB→1GB，`npu-top` 监控）
  - 历史结论：ONNX 路线实测算力 5~20 GFLOPS（标称 45/60 TOPS），只适合 CNN（YOLO 70 FPS）
- [OrionO6-Waydroid-3D-操作全记录.md](OrionO6-Waydroid-3D-操作全记录.md)
  - 全部操作、命令、日志证据、当前状态、已知限制
  - 结论：2D/零拷贝窗口正常；AnTuTu 1,395,336 / GPU 0；AnTuTu 3D 黑屏，卡在 Unreal 需要的 `VK_EXT_shader_viewport_index_layer`，Mali 驱动未暴露。

## 目录

| 路径 | 内容 |
|---|---|
| `2026-11-06-变更记录.md` | **定稿日变更台账**：时间线、改前改后对照、踩坑与修法 |
| `系统镜像备份-说明.md` | **定稿后第一件事**：**ARM 板没有 x86 的救援体系** → 关机拆 NVMe，接 x86 电脑用 PE 分区根目录的 `RawCopy.exe`（HDDGURU）整盘拷 `.img`；含为什么不同、校验与恢复 |
| `scripts/backup-system-image.sh` | **备选**（不拆盘时用）：`--check` 自检；在线 dd+zstd 镜像 + 校验 + 元数据 |
| `刻鱼鱼-文档/` | `~/刻鱼鱼` 里 6 份文档的快照（含 **`Agent必读-这是ARM机器.md`**）（含改动记录 **§36** 迁移篇）；项目本体 18 GB 留在机器上 |
| `桌宠-文档/` | **桌宠项目 `~/刻鱼鱼/live2d-pet` 下全部 29 份 `.md` 的只读快照**（2026-11-29，保留相对路径；含 README/计划/QA/灯带/语音/最新变更）。`README.md` 是快照索引、`项目README.md` 是项目原版 README；活动版本在 `~/刻鱼鱼/live2d-pet/` |
| `AGENT-HANDOVER.md` | **给下一位 Agent 的入口**：状态、**主要用途**、红线、验证、恢复、**§11 刻鱼鱼**、**§13 定稿清单** |
| `桌面与登录管理器-20261106.md` | **SDDM + Breeze 登录界面**：迁移过程、X 绑卡、事故复盘、恢复命令、**§12 拖拽卡顿修复** |
| `OrionO6-系统配置-操作全记录.md` | 整机系统配置全部操作（源、输入法、桌面、显卡、CUDA、TTS、电源、音频） |
| `state/system-info.txt` | **2026-11-07 系统状态快照**（内核/GPU/torch/服务/显存/应用能力/已删清单） |
| `NVIDIA驱动安装说明.md` | 驱动重装独立说明（5 个关键开关 + 回滚） |
| `NPU/` | 历史记录 + 现状注记：`NPU.MD`（ONNX 路线结论）、`cix-实测补记.md`（`.cix` 路线可行）。**NPU 已于 11-15 重新启用，11-29 起用于桌宠视觉** |
| `NPU-离线转写机.md` | 历史记录：当时基于 NPU 的批量转写机（已停用；NPU 现在只做视觉，不做转写） |
| `语音转写-配置说明.md` | ⛔ 历史：FireRedASR2 选型对比（未采用，权重已删；实际用 Paraformer GPU） |
| `浏览器GPU加速-修复记录-20261130.md` | **Firefox 硬件加速修复**：症状、两层根因（OLD_NVIDIA 黑名单 + CIX EGL 选 ARM）、3 个用户级文件、验证数据、回滚 |
| `scripts/11-fix-firefox-gpu.sh` | 重装/自检 Firefox 加速配置：`--check` / `--apply` / `--rollback` |
| `captures/firefox-gfx-20261130.txt` | Firefox `about:support` 修前/修后采样 + CPU/Mali 频率对比 |
| `GPU-升级选型讨论记录-20261201.md` | **GPU 升级选型讨论记录**：候选对比（TITAN V/V100/P100/T10/3080 20G/3090/4090/9070 XT）、否决理由、机主约束、**决定买二手 V100 16G PCIe** |
| `GPU-二手V100-购买与验收清单.md` | **闲鱼淘 V100 操作清单**：型号选择、买前必问（ECC 截图）、到货验收（ECC/gpu-burn/dmesg）、价格红线、上机注意 |
| `桌面GPU监视-20261130.md` | **桌面 Mali GPU 监视部件**：新增 applet、采样脚本、为什么是“估算”、安装/移动/回滚 |
| `桌面GPU部件/` | 部件源码副本（`org.radxa.maligpu/` + `mali-gpu-stat`），配合 `scripts/12-install-gpu-widget.sh` 恢复 |
| `scripts/12-install-gpu-widget.sh` | 安装/自检/移除 Mali GPU 桌面部件：`--install` / `--check` / `--remove` |
| `captures/mali-gpu-widgets-20261130.png` | 桌面 CPU / 内存 / Mali GPU 三个部件的实拍 |
| `终端GPU监视-20261130.md` | **终端「系统监视器」加 GPU**：btop + Mali/TITAN V 分屏，tmux 入口、指标、安装/回退 |
| `终端GPU监视/` | `mali-top` + `system-monitor.sh` + `sysmon.conf` + `btop-monitor.desktop` 源码副本 |
| `scripts/13-install-terminal-monitor.sh` | 安装/自检/回退终端监视器：`--install` / `--check` / `--remove` |
| `captures/terminal-gpu-monitor-20261130.png` | btop + GPU 分屏实拍 |
| `scripts/` | 可执行脚本：lmkd、外置存储、Vulkan ICD、AnTuTu、HWC/gralloc 补丁、状态/备份、**Firefox GPU 修复** |
| `captures/AnTuTu-得分-1395336.png` | AnTuTu 结果截图 |
| `out-waydroid-hwc-arm-stride.tar.gz` | 最终 HWC 包（489,992 B，SHA256 27356baa…） |
| `out-waydroid-mali.tar.gz` | Mali 用户态/gralloc 包 |
| `历史-Waydroid-交接文档-v10.md` | 之前的窗口/零拷贝交接文档 |
| `backups/` | 运行 `09-backup-restore-waydroid.sh backup` 后的备份 |

## 快速检查

```bash
sudo /home/radxa/Desktop/ARM/scripts/10-check-status.sh
```

## 快速启动

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0
sudo systemctl start waydroid-container
waydroid session start &
waydroid show-full-ui
```

## 交接须知

本目录可直接打包外发（`tar czf ARM-交接包-<日期>.tar.gz ARM`），注意事项：

- 包内**不含任何口令、密钥、token**；sudo 密码请通过安全渠道另行告知
- `scripts/` 下脚本按 `sudo` 运行设计，路径写死为 `/home/radxa/...`，换机器/换用户需改
- 系统配置文档里的路径、设备名（`0000:c1:00.0`、`card1-DP-2`）都针对这一台 Orion O6
- 完整性校验：`sha256sum -c MANIFEST.sha256`

## 重要提醒

- **Live2D 桌宠项目已迁入 `~/刻鱼鱼/live2d-pet`**（2026-11-29 从本目录移出，与 keyuyu 同目录）；
  启动/调试入口见 `~/刻鱼鱼/Agent必读-这是ARM机器.md` §3.4，本目录不再包含桌宠代码；
  文档快照在 **`桌宠-文档/`**。
- **GPU 升级决策（2026-12-01）**：决定闲鱼淘 **二手 Tesla V100 16GB PCIe（¥2000~3500）** 替换 TITAN V；
  预期 1.1~1.3×（买 16G HBM+带宽，不是翻倍）。9070 XT 在 ARM 上 AI 用不了；
  3080 20G、T10、P100、T4/P4、民间"Tesla V4"手搓卡均已否决（详见记录文档）。
  详见 `GPU-升级选型讨论记录-20261201.md`、验收清单 `GPU-二手V100-购买与验收清单.md`。
- **AMD RX 9070 借测结论**：**官方 Ubuntu 24 ARM64** 时期在本机可用（Waydroid 游戏正常，
  官方 HWE 内核 6.11/6.14 自带 RDNA4 支持）；现 Debian 12 内核 `6.6.89` 的 `amdgpu` 只到
  RDNA3（gfx11）、无 RDNA4 固件，**现在插 9070 不认卡**。
  与 Waydroid 重编译无关（那是 Mali 专用）。详见 `AGENT-HANDOVER.md` §17。
- **NPU 已于 2026-11-15 重新启用**（1 GB 上限，`npu-top` 可看）；2026-11-29 起桌宠人脸检测走 NPU。
  **不要再按"NPU 已关闭"处理**；ONNX 路线仍不可用，只能用 `.cix` + libnoe。
- **登录管理器是 SDDM(Breeze)**；`/root/revert-to-gdm.sh` 已在 2026-11-06 04:3x 重写（默认恢复 SDDM，`--gdm` 才回 GDM），旧版的「删别名导致完全没有图形登录」问题已修。
- **plasmashell 用硬件渲染**（Mesa EGL → zink → Mali），不要再给它加 `QT_QUICK_BACKEND=software` / `LIBGL_ALWAYS_SOFTWARE=1` —— 那样桌面拖拽会极其卡顿。详见 `桌面与登录管理器-20261106.md` §12。
- **Firefox 已开硬件加速（2026-11-30）**：`Compositing: WebRender` + `WebGL → Mesa zink/Mali`；靠 `~/.mozilla/firefox/0nuskp9n.default-esr/user.js` 的 4 条 pref + 启动时 `__EGL_VENDOR_LIBRARY_FILENAMES`（只给 Firefox，**不要写全局**，否则 KWin/Qt 会被换成 zink）。详见 `浏览器GPU加速-修复记录-20261130.md`。
- **网页视频仍是软解**：Mali 无 VA-API、CIX VPU 没暴露 V4L2 解码节点，H264/VP9 硬解不可用；这是平台限制，不是配置问题。
- **桌面新增 Mali GPU 监视部件（2026-11-30）**：CPU 下方第三个，**和 CPU 同一套 barchart 风格**（Total GPU Use、5 条网格、蓝条、两条图例）；数据来自 `~/.local/bin/mali-gpu-stat`（按 devfreq 调频估算——内核没暴露真实 busy 计数）。详见 `桌面GPU监视-20261130.md`；自检 `scripts/12-install-gpu-widget.sh --check`。
- **终端「系统监视器」也加了 GPU（2026-11-30）**：桌面图标打开的是 **btop + GPU 上下分屏**——上 btop，下 `mali-top`（Mali `Usage` 用 **braille 点阵图** + 百分比，从底部填充；<50 绿 / 50–80 黄 / ≥80 红，Freq 条与 History 同色联动；按 `q` 退出）。btop 1.2.13 没有 GPU 面板，所以用 tmux 分屏保留 btop。详见 `终端GPU监视-20261130.md`；自检 `scripts/13-install-terminal-monitor.sh --check`。
- `/etc/X11/xorg.conf` 是登录界面的命脉(把 X 绑到 `card1`),别删。
- 不要 `waydroid init -f`。
- 当前并非“3D 已修好”：GPU 分为 0，AnTuTu 3D 仍然黑屏。
- A14 源码构建未完成，构建机已关闭。
