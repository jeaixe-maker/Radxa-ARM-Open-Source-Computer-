# 交接给下一位 Agent（先读我）

> 这份文件是给**后续接手的 AI Agent**写的，不是给人看的概览。
> 目标：让你在 10 分钟内知道这台机器现在是什么状态、哪些坑不能再踩、怎么验证一切正常。
>
> **2026-11-07 定稿 · 2026-11-29 更新。** 本机是一台 **GPU + NPU 的本地 AI 工作站**：
> 转写与合成在 TITAN V 上；**NPU 已于 2026-11-15 重新启用（内存上限 1 GB）**，2026-11-29 起用于
> **Live2D 桌宠的人脸检测**（`.cix` + libnoe，7.3 ms/帧）。11-06 那轮曾按官方 FAQ 关闭清理；
> Waydroid 3D、FireRedASR2 仍未走通，只保留文档。
> 另：**Live2D 桌宠项目已迁入 `~/刻鱼鱼/live2d-pet`**（2026-11-29 从 `~/Desktop/ARM` 移出）。
> 最新完整口径见 `~/刻鱼鱼/Agent必读-这是ARM机器.md`。
> 主力应用 **刻鱼鱼** 自包含在 `~/刻鱼鱼/`（18 GB，含引擎），**登录桌面后自动启动**。
> **整盘镜像备份已于 11-07 完成并回写验证**（拆盘 + PE 里的 RawCopy，见 `系统镜像备份-说明.md`）。

---

## 0. 30 秒

| 项 | 值 |
|---|---|
| 机器 | Radxa Orion O6，CIX P1（Cortex-A720×12），Mali-G720，15 GB，NVMe 234 GB |
| 系统 | Debian 12 bookworm arm64，内核 `6.6.89-6-sky1` |
| 桌面 | **KDE Plasma 5.27（Wayland）**，登录管理器 **SDDM 0.19 + Breeze**（X11 greeter，见 §10）；配色 BreezeLight |
| 旧桌面 | GNOME 应用已卸载、会话已改名 `.disabled`，登录框里**不再出现 GNOME** |
| 独显 | NVIDIA TITAN V 12 GB（Volta，sm_70），**转写 + 合成都用它**；显示永远走核显 |
| 用户 | `radxa`（sudo 密码由机主提供，**不在本包内**） |
| 交接日期 | 2026-11-05 接手；2026-11-06 大改（桌面/GPU 化/瘦身）；**2026-11-07 最终定稿 + 镜像备份**；**2026-11-29 现状更新（NPU 重新启用 + 桌宠落地）** |

**一句话状态（定稿）**：整机配置完成并通过验收 —— 桌面只有 KDE（SDDM + Breeze 登录）、
中文输入法、TITAN V 计算、CUDA 12.6 + 自编译 PyTorch sm_70、刻鱼鱼全流程跑通
（GPU 转写约 73× 实时 + VAD/标点/纠错 + 双实例合成 1.44×）、**NPU 已于 11-15 重新启用（1 GB）**、防熄屏与音频正常。

**这台机器的主要用途**：一台**本地 AI 工作站**，不是通用办公机。

| 用途 | 跑在哪 | 入口 |
|---|---|---|
| **刻鱼鱼**（DeepSeek Harness 插件：以刻晴视角总结 B 站视频，五类总结 + 语音） | 源码版 Harness :19487 | `~/刻鱼鱼/启动刻鱼鱼.sh`，见 §11 |
| 本地语音转写（B 站音轨、会议录音、素材转录） | **TITAN V（GPU，Paraformer）** | 刻鱼鱼用 6017 |
| 语音合成（刻晴音色 TTS） | **TITAN V**（GPT-SoVITS + keqing2026 权重，双实例） | :9880 + :9881 |
| 通用 AI 对话 / 写代码 | DSH Web（TITAN V 不参与） | 桌面「DSH Web」图标 → :3080 |
| **不用于** | 3D 游戏、Waydroid 3D、NPU 跑大模型 | 都已验证撞墙，见 §7 |

**一句话分工**：显示走核显（Mali），**独显同时负责转写和合成**；**NPU 已于 2026-11-15 重新启用**
（内存上限 1 GB，改 dkms 源码重编；11-29 起只用于桌宠视觉）。

---

## 1. 阅读顺序

**接手先读这四份（按顺序）：**

0. `2026-11-06-变更记录.md` —— 11-06~11-07 的完整变更台账（时间线、坑、每步验证）
1. **本文件** —— 状态、红线、恢复手段、§11 刻鱼鱼、§13 定稿清单
2. `state/system-info.txt` —— **11-07 定稿快照**，逐项和当前机器对比
3. `~/刻鱼鱼/Agent必读-这是ARM机器.md` —— **ARM 特殊性**（为什么只能在这台机器跑、报错先编译源码、红线、诊断）

**按需要再查：**

| 文档 | 什么时候看 |
|---|---|
| `OrionO6-系统配置-操作全记录.md` | 要改系统（源/输入法/显卡/CUDA/电源）时；⚠️ 写于 11-05，顶部有"以变更记录为准"横幅 |
| `桌面与登录管理器-20261106.md` | 动 SDDM / 登录界面 / 显示绑卡 / 主题 / 应用 / **窗口吸附** 时（§12 拖拽卡顿、§13 应用与 EGL、§14 窗口行为） |
| `NVIDIA驱动安装说明.md` | 重装驱动、调计算卡参数 |
| `系统镜像备份-说明.md` | **动系统前必看**：拆盘 + PE 里 RawCopy 整盘镜像（含 `mountvol /d` 卸盘符的坑） |
| `scripts/backup-system-image.sh` | 不方便拆盘时的在线镜像（备选） |
| `刻鱼鱼-文档/` | 刻鱼鱼项目自身 6 份文档的快照（改动记录 §36 是迁 Linux 全记录） |
| `NPU/`、`NPU-离线转写机.md`、`语音转写-配置说明.md` | 历史记录（NPU 11-06 曾清理、**11-15 已重新启用**；FireRedASR2 未采用），追溯结论时看 |
| `OrionO6-Waydroid-3D-操作全记录.md`、`Waydroid/` | Waydroid 的历史与现状（能看 B 站、不能玩 3D）；`Waydroid/README-索引.md` 是入口 |


## 2. 环境事实（快照 2026-11-05）

```
内核    6.6.89-6-sky1（Radxa 定制，DKMS: cix-drivers / r8125 / r8126 / radxa-overlays / nvidia）
桌面    Plasma 5.27 Wayland，KWin 强制 KWIN_COMPOSE=O2ES（否则软件渲染）
GL      zink Vulkan 1.4 → Mali-G720-Immortalis（桌面 GL 走 zink，GLES 走 ARM 原生）
浏览器  Firefox ESR 140.12（Wayland；WebRender 硬件合成 + WebGL → zink/Mali；启动需 __EGL_VENDOR_LIBRARY_FILENAMES，见 §14）
CUDA    12.6.85 @ /usr/local/cuda-12.6
PyTorch 2.6.0（**自编译**，arch=['sm_70']）
GPU     TITAN V 580.196.07，空闲 26~35 W / 42~45 ℃（双 TTS 常驻时约 27 W）
磁盘    66 G / 234 G 已用（30%，2026-11-14；项目 19 G，含 24 条视频的音频）
```

关键服务（应全部 `active`）：

```bash
systemctl --user is-active fcitx5 caffeine        # 输入法 / 防熄屏
systemctl is-active nvidia-compute keep-cix-graphics ssh sddm
systemctl is-active display-manager                # 应同时 active（别名指向 sddm）
```

---

## 3. 已完成的事项

| # | 事项 | 怎么验证 |
|---|---|---|
| 1 | APT 换清华 TUNA（板级源未动） | `grep tuna /etc/apt/sources.list.d/50-*.list` |
| 2 | fcitx5 中文输入法 | `systemctl --user is-active fcitx5`，Ctrl+Space |
| 3 | KDE Plasma 5.27 为默认会话 | `grep '^Session=' /var/lib/AccountsService/users/radxa` → `Session=plasmawayland`；`loginctl show-session $(loginctl \| awk '$3=="radxa"{print $1}') -p Desktop` → `KDE` |
| 4 | Firefox 为默认浏览器 | `xdg-settings get default-web-browser` → `firefox-esr.desktop` |
| 5 | 桌面 DSH Web 启动器 | `~/Desktop/DSH-Web.desktop` 双击 |
| 6 | NVIDIA 驱动（计算专用） | `nvidia-smi -L`；`glxinfo -B \| grep Device` 仍是 Mali |
| 7 | GPT-SoVITS 环境（**2026-11-06 已并进刻鱼鱼**） | `~/刻鱼鱼/GPT-SoVITS-engine/`（venv + 代码 + 预训练模型） |
| 8 | CUDA + 自编译 PyTorch | `venv/bin/python -c "import torch;print(torch.cuda.get_arch_list())"` → `['sm_70']` |
| 9 | GPU 推理（比 CPU 快 17~20×） | `tts_test.py --device cuda --half` |
| 10 | 禁止熄屏/休眠（四层） | `qdbus ... PolicyAgent.HasInhibition 4` → `true` |
| 11 | 播放器 Elisa + mpv | 双击 wav |
| 12 | 桌面语音样张 | `~/Desktop/语音合成_*.wav` |
| 13 | 应用商店 **Discover** | 菜单搜「Discover」；`dpkg -l plasma-discover` |
| 14 | 资源监视（部件 + btop） | 桌面 CPU/内存/**Mali GPU** 三件套；`~/.local/bin/mali-gpu-stat` 看 GPU；「系统监视器（终端）」= **btop + GPU 分屏**（`mali-top`，11-30） |
| 15 | **Firefox GPU 硬件加速**（2026-11-30） | `about:support` → Graphics：`Compositing: WebRender`、WebGL 渲染器 `Mesa -- zink Vulkan … Mali-G720`；或 `scripts/11-fix-firefox-gpu.sh --check` |

---

## 4. 红线：**绝对不要**做的事

| ❌ 不要 | 为什么 | 正确做法 |
|---|---|---|
| `pip install -U torch` / 装官方 torch 轮子 | 官方 aarch64 CUDA 轮子**不含 sm_70**，一升就退回 CPU 版，GPU 白装 | `pip install --no-deps --force-reinstall /var/tmp/torch-wheel/torch-2.6.0-*.whl` |
| `apt full-upgrade` / `dist-upgrade` | 板级内核 + 5 个 DKMS 模块，升级可能编不过直接开不了机 | 只装需要的新包，别整体升级 |
| 不带参数跑 NVIDIA `.run` | 会装 nvidia-drm + 覆盖 glvnd EGL + 重建 initramfs → **黑屏** | 按 §6 的 5 个开关：`--no-drm --no-opengl-files --no-rebuild-initramfs --no-distro-scripts --skip-module-load` |
| 停用/删除 `keep-cix-graphics.service` | 镜像自带的 `graphics-switch.sh` 会在「核显没检测到显示器」时把 Mali 关掉并切 Xorg-only → 黑屏 | 保持它 `enabled` |
| 装 CUDA 13 工具链 | **CUDA 13 起不支持 Volta**，sm_70 编不出来 | 只用 12.x |
| 去掉 `KWIN_COMPOSE=O2ES` | KWin 用桌面 OpenGL 会 EGL 初始化失败 → 软件渲染，4K 卡成 PPT | 保留 `~/.config/plasma-workspace/env/kwin-gles.sh` |
| `waydroid init -f` | 会清掉现有 Android 镜像与已修的 HWC/gralloc | 见 Waydroid 文档 §6 |
| 在 Wayland 下指望 Chromium/Electron 打中文 | Mutter 43 缺 `input-method-v2` | 用 Firefox，或登录 X11 会话 |
| 不加参数跑 `/root/revert-to-gdm.sh` | 旧版脚本里 `systemctl enable gdm3` 对**没有 `[Install]` 段**的 unit 无效，而 `disable sddm` 会把 `display-manager.service` 别名删掉 → **重启后两个 DM 都没有，只剩 tty1**（2026-11-06 03:2x 真实发生过）。**已重写**：默认恢复 SDDM，回 GDM 要显式 `--gdm` | 直接跑即可（已修）；仍建议按 §10.5 手检别名 |
| 删 `/etc/X11/xorg.conf` | SDDM 的 X11 greeter 靠它把 X 绑到 `card1`（DP-2）。删了 X 会报 `Cannot run in framebuffer mode`，登录界面黑屏 | 保留；要改先 `cp` 备份 |
| 以为 `DisplayServer=wayland` 生效 | 本机是 `sddm 0.19.0-5`，该版本**只支持 X11 greeter**（0.20 才有 Wayland greeter） | 别在 `sddm.conf.d` 里写 wayland 选项，纯属误导 |
| 把 `__EGL_VENDOR_LIBRARY_FILENAMES` 写进全局环境（`environment.d` / Plasma session） | 会让 KWin / plasmashell / 所有 Qt 程序改用 Mesa zink；KWin 必须走原生 GLES（`KWIN_COMPOSE=O2ES`），换了会卡甚至坏桌面 | 只在 Firefox 自己的 desktop 条目 / wrapper 里局部设置，见 §14 |

---

## 5. 常用验证（跑一遍全绿 = 环境没坏）

```bash
# 显卡与计算
nvidia-smi -L
venv=/home/radxa/刻鱼鱼/GPT-SoVITS-engine/venv
$venv/bin/python -c "import torch;print(torch.__version__, torch.cuda.get_arch_list(), torch.cuda.is_available())"

# 显示仍在核显（关键！不能变成 nvidia）
glxinfo -B | grep Device        # 期望 zink Vulkan ... Mali-G720

# 浏览器硬件加速（2026-11-30 起）
~/Desktop/ARM/scripts/11-fix-firefox-gpu.sh --check   # 期望「配置齐全 ✔」

# 桌面 Mali GPU 部件（2026-11-30 起）
~/Desktop/ARM/scripts/12-install-gpu-widget.sh --check   # 期望「配置齐全 ✔」
~/.local/bin/mali-gpu-stat                               # {"usage":..,"freq":..}
~/Desktop/ARM/scripts/13-install-terminal-monitor.sh --check   # 终端 btop+GPU 分屏

# 中文输入法
systemctl --user is-active fcitx5; fc-list :lang=zh | wc -l   # 3x 个中文字体

# 防熄屏
qdbus org.kde.Solid.PowerManagement /org/kde/Solid/PowerManagement/PolicyAgent \
  org.kde.Solid.PowerManagement.PolicyAgent.HasInhibition 4     # true

# 语音合成（GPU，约 10 秒出一条）
cd /home/radxa/刻鱼鱼/GPT-SoVITS-engine
$venv/bin/python tts_test.py --device cuda --half \
  --text "测试一下，现在可以正常合成。" \
  --prompt-text "欢迎大家来体验达摩院推出的语音识别模型" \
  --out /tmp/check.wav
```

---

## 6. 出问题怎么救

### 图形起不来 / 黑屏

1. `Ctrl+Alt+F3` 切 TTY，或从别的机器 `ssh radxa@<IP>`（ssh 已启用）
2. 先看三处日志定位：

   ```bash
   systemctl status display-manager --no-pager -l
   sudo journalctl -u sddm -b --no-pager | tail -40
   sudo tail -40 /var/log/Xorg.0.log
   ```

3. **`ls -l /etc/systemd/system/display-manager.service` 报不存在** → 就是本文档记录过的坑，
   按 §10.5 重建别名，别再跑 `revert-to-gdm.sh`
4. 如果怀疑是 NVIDIA 驱动：`sudo /root/nvidia-rollback.sh` → 重启
5. 如果是会话问题：**GNOME 已经不是退路**（会话已改名 `.disabled`），
   登录框里只能选 `Plasma (Wayland)`（默认）或 `Plasma (X11)`

### 输入法没了

```bash
systemctl --user status fcitx5
systemctl --user restart fcitx5
# 还不行就看 ~/.config/environment.d/95-fcitx5.conf 和 plasma-workspace/env/fcitx5.sh
```

### GPU 用不了

```bash
lsmod | grep nvidia          # 没加载就 sudo modprobe nvidia
cat /etc/modprobe.d/zz-nvidia-noauto.conf   # 这是故意的：禁止开机自动加载
systemctl status nvidia-compute             # 它负责在桌面起来后加载
```

### 屏幕又开始自动熄

```bash
systemctl --user status caffeine
qdbus org.kde.Solid.PowerManagement /org/kde/Solid/PowerManagement/PolicyAgent \
  org.kde.Solid.PowerManagement.PolicyAgent.HasInhibition 2   # 2=降亮度 4=关屏
```

---

## 7. 未完成 / 已知限制（不是遗漏，是撞墙了）

| 事项 | 状态 | 结论 |
|---|---|---|
| Waydroid 3D / AnTuTu GPU | ❌ | 卡在 Unreal 需要的 `VK_EXT_shader_viewport_index_layer`，Mali 驱动未暴露；AnTuTu 得分 1,395,336，GPU 分 0 |
| Android 14 Waydroid 镜像 | ❌ | 源码构建未完成，构建机已关闭 |
| NPU | ✅ **已于 2026-11-15 重新启用（1 GB 上限）** | 11-06 曾关闭清理（原先只做 Whisper 编码器、对刻鱼鱼无用）。机主 11-15 要求重开：改 dkms 源码 `iova_region_size` 先 3GB→2GB（`0x80000000`）再压到 **1 GB（`0x40000000`，见变更记录 §37）** 重编后 **+1055 MB**，模块自加载、黑名单已删。**11-29 起桌宠人脸检测走 NPU**（centerface.cix，7.3 ms/帧，worker 子进程）；只适合 CNN 小模型，LLM/TTS 搬不动。ONNX 路线仍不可用，`.cix` 路线可用（见 `NPU/cix-实测补记.md`） |
| CUDA 13 | ⛔ | 不支持 Volta，永久放弃 |
| Chromium/Electron 下中文 | ⚠️ | Wayland 会话里不行，X11 会话可以 |

---

## 8. 关键路径

| 路径 | 内容 |
|---|---|
| `~/Desktop/ARM/` | 本资料包 |
| `~/刻鱼鱼/GPT-SoVITS-engine/` | **TTS+转写引擎**（venv + api_v2.py + 预训练模型 + tts_test.py）；原 `~/GPT-SoVITS-v5-20261005` 已删 |
| `/usr/local/cuda-12.6/` | CUDA toolkit |
| `/var/tmp/torch-wheel/` | 自编译 torch wheel（重装用；`/var/tmp` 重启可能被清，**建议备份到持久目录**） |
| `/root/nvidia-rollback.sh` | NVIDIA 一键卸载 |
| `/root/apt-sources-backup-20261101-231900/` | 原始 apt 源 |
| `/root/radxa-accountsservice.bak` | 原始会话配置 |
| `~/.local/bin/` | `dsh-web.sh`、`caffeine.py` |
| `~/.config/systemd/user/` | `fcitx5.service`、`caffeine.service` |
| `/etc/X11/xorg.conf` | **SDDM X11 greeter 的命脉**：把 `modesetting` 绑到 `card1`（DP-2），1920×1080。删了登录界面就黑 |
| `/etc/sddm.conf.d/10-plasma.conf` | SDDM 主题（`breeze`）与渲染变量；其中 `DisplayServer=wayland` **无效**，见 §10 |
| `/root/revert-to-gdm.sh` | ✅ **2026-11-06 已重写**：默认恢复 SDDM，`--gdm` 才回 GDM（旧版会造成「一个 DM 都没有」） |
| `~/Desktop/ARM/桌面与登录管理器-20261106.md` | 本次 SDDM 迁移与事故的完整记录 |
| **`~/刻鱼鱼/`** | **本机主力应用**：源码树 + keqing 权重 + 启动脚本，见 §11 |
| `~/刻鱼鱼/启动刻鱼鱼.sh` | 一键拉起「GPU 转写 + 双实例合成 + 界面（含桌宠插件）」，`--status/--stop/--restart/--asr` |
| `~/刻鱼鱼/scripts/fix-native-addon.sh` | 补装原生 `system.node`（flock）；`--check` 只报告 |
| `~/models/` | 已清空（Whisper 与 FireRedASR2 权重都已删除）；转写用 GPT-SoVITS venv 里的 Paraformer |

> ⚠️ `/var/tmp/torch-wheel/` 是临时目录。**接手第一件事建议**：
> `mkdir -p ~/keep && cp /var/tmp/torch-wheel/*.whl ~/keep/`，否则哪天 `/var/tmp` 被清，
> 重编一次要 88 分钟。

---

## 9. 使用本包

```bash
tar xzf ARM-交接包-20261106.tar.gz
cd ARM && sha256sum -c MANIFEST.sha256     # 31 个文件应全部 OK
```

包内**不含任何口令、密钥、token**。sudo 密码请向机主索取，不要写进文档。

---

## 10. 桌面与登录管理器（2026-11-06 大改，必读）

### 10.1 现状

| 项 | 值 |
|---|---|
| 登录管理器 | SDDM 0.19.0-5 + Breeze 主题（**X11 greeter**） |
| 会话 | `plasmawayland`（默认）/ `plasma`(X11) / sway / weston；GNOME 三个全部 `.disabled` |
| 显示 | X 绑 `card1`（DP-2，1920×1080）；card0/2/3/4 均 disconnected |
| 自启链路 | `graphical.target` → `Wants=display-manager.service` → 别名 → `/lib/systemd/system/sddm.service` |

验证（全绿 = 登录界面正常）：

```bash
systemctl is-enabled sddm                            # enabled
ls -l /etc/systemd/system/display-manager.service    # -> /lib/systemd/system/sddm.service
systemctl is-active sddm                             # active
sudo journalctl -u sddm -b --no-pager | tail -20     # 要看到 "Greeter session started successfully"
```

### 10.2 为什么必须走 X11 greeter

- `sddm 0.19.0-5` 的包描述就是 "modern display manager for **X11**"，**不支持 Wayland greeter**。
  `DisplayServer=wayland` / `[Wayland] CompositorCommand` 是 0.20 才有的配置项，0.19 里被静默忽略，
  所以 `/etc/sddm.conf.d/10-plasma.conf` 里那几行 wayland 设置**一直是无效的**（留着只为记录历史，别当依据）。
- 登录框用 Qt Quick 软件后端（`QT_QUICK_BACKEND=software`）绘制，绕开 Mali/zink，足够稳。

### 10.3 X 起不来的真实原因（不是驱动问题）

首次切 SDDM 时 X 报：

```
(II) modeset(G0..G4): using drv /dev/dri/card0..4
(EE) Screen 0 deleted because of no matching config section.
(EE) Cannot run in framebuffer mode. Please specify busIDs for all framebuffer devices
```

本机有 **5 张 DRM 卡**（card0–4，`linlondp` 驱动，对应 DP-1/DP-2/eDP-1/DP-3/DP-4），
X 不知道拿哪张做主屏。实测只有 **card1-DP-2 connected / 1920x1080**。

修复 = `/etc/X11/xorg.conf`：

```
Section "ServerLayout"
    Identifier     "Layout0"
    Screen      0  "Screen0" 0 0
EndSection

Section "Device"
    Identifier  "CIXO6-DP2"
    Driver      "modesetting"
    Option      "kmsdev" "/dev/dri/card1"
EndSection

Section "Screen"
    Identifier  "Screen0"
    Device      "CIXO6-DP2"
    DefaultDepth 24
    SubSection "Display"
        Depth   24
        Modes   "1920x1080"
    EndSubSection
EndSection
```

⚠️ 换显示器插口（比如改插 DP-1）时**必须同步改 `cardX`**，否则登录界面直接黑屏。
查插口对应的卡：

```bash
for f in /sys/class/drm/card*/status; do echo "$(dirname $f | xargs basename): $(cat $f)"; done
```

### 10.4 事故经过（「改桌面搞拉了」的完整链条）

2026-11-06 03:20 前后，前一个 Agent 把 DM 从 GDM 切到 SDDM，之后机主跑了
`/root/revert-to-gdm.sh`，重启后**图形界面彻底没有**，只剩 tty1。三层原因叠加：

1. `revert-to-gdm.sh` 执行 `systemctl enable gdm3`，但 Debian 的 `gdm3.service` **没有 `[Install]` 段**，
   只报一句 "The unit files have no installation config" 就结束了，**什么也没做**；
2. 它前一句 `systemctl disable sddm` 把 `/etc/systemd/system/display-manager.service` 这个别名删掉了；
3. 于是 GDM 没接上、SDDM 被摘掉，**一个 DM 都没有**。

### 10.5 正确恢复（替代 revert-to-gdm.sh）

```bash
# 回到 SDDM（推荐，这是现在的设计）
sudo systemctl enable sddm
ls -l /etc/systemd/system/display-manager.service   # 必须指向 sddm.service
sudo systemctl daemon-reload
sudo systemctl start sddm

# 万一真要回 GDM（不推荐：GNOME 应用已卸载，登录后也只能进 Plasma）
sudo ln -sf /lib/systemd/system/gdm3.service /etc/systemd/system/display-manager.service
sudo systemctl daemon-reload
sudo systemctl start gdm3
```

### 10.6 顺带修掉的隐患：`Before=gdm.service`

`graphics-switch.service` 与 `keep-cix-graphics.service` 原本都写 `Before=gdm.service`。
DM 换成 sddm 后 GDM 不再启动，这条排序约束形同虚设。已改为 `Before=display-manager.service`，
这样无论 DM 是 gdm 还是 sddm 都成立。若开机时发现显示被切到独显或 Xorg-only，先查这两条。

### 10.7 plasmashell 稳定 + 性能配置（**渲染已改回硬件**，别删）

| 文件 | 作用 |
|---|---|
| `~/.config/systemd/user/plasma-plasmashell.service.d/override.conf` | `Restart=always` + `StartLimitIntervalSec=0` + `LimitCORE=infinity`；**不设** `QT_QUICK_BACKEND` / `LIBGL_ALWAYS_SOFTWARE`（走硬件），**只保留** `QSG_RENDER_LOOP=basic` |
| `~/.config/plasma-workspace/env/kwin-gles.sh` | `KWIN_COMPOSE=O2ES`，让 KWin 走 GLES 硬件加速 |
| `~/.config/kwinrc` `[Plugins]` | 关掉 9 个 GL 重特效（模糊/对比/滑动弹窗/缩放/淡入淡出/魔术灯/摇摆/鼠标点击/变暗） |

另外，**同时跑两个 plasmashell 会让面板一点就崩**（两个实例抢同一套弹窗表面）。
排查：`ps -ef | grep plasmashell`，正常只应有一个，父进程是 `systemd --user`。

#### 10.7.1 2026-11-06 04:2x：从「软件光栅」改回「硬件渲染」

**现象**：机主反馈「桌面上拖拽文件极其卡顿」。

**实测定位**（全部在 1920×1080 下）：

| 指标 | 结果 | 结论 |
|---|---|---|
| GPU 频率 / 中断 | 72 MHz（最低档） / **0 次/秒** | GPU 空闲，不是合成器在空转 |
| KWin 空闲 CPU | ~15% | 是 `mali-cp` 线程在忙等（驱动怪癖），**不是拖拽卡顿主因** |
| plasmashell 渲染库 | `swrast`/llvmpipe | **主因**：桌面图标是 plasmashell 自绘的 QML，软件光栅下每移动一次指针就要整屏重绘 |

**修复**：`override.conf` 里去掉 `QT_OPENGL=software`、`QT_QUICK_BACKEND=software`、
`LIBGL_ALWAYS_SOFTWARE=1`、`MESA_LOADER_DRIVER_OVERRIDE=llvmpipe`，**保留 `QSG_RENDER_LOOP=basic`**
（多线程渲染循环才是 Mali 上容易崩的那个）。改完 plasmashell 走 Mesa EGL → zink → Mali，
空闲 CPU 1%，拖拽恢复流畅。

> 教训：软件光栅是**治崩溃的权宜手段**，代价是交互卡顿。真正治好「一点就崩」的是
> 「单实例 + 关特效 + Restart=always」这三条，不是软件渲染。


---

## 11. 刻鱼鱼（本机主力应用，2026-11-06 迁到 Linux）

### 11.1 是什么

DeepSeek Harness 的一个插件：读 B 站视频的**音轨转写 + 弹幕 + 评论**，以刻晴视角产出
**五类总结**（刻鱼鱼点评 / 视频内容 / 弹幕 / 评论 / 重点），并把点评合成为刻晴的声音。
它**不看画面**，只处理文字。项目根目录 `~/刻鱼鱼/`（原 Windows `D:\刻鱼鱼`）。

### 11.2 现在的架构（和 Windows 版的差别）

| 环节 | Windows 原方案 | 本机方案 |
|---|---|---|
| 转写 | CapsWriter `start_server.exe` :6016 | **`scripts/keyuyu-asr.py` :6017**（Paraformer-large + VAD + 标点 + 正则纠错，**跑 GPU**，约 73× 实时） |
| 合成 | `runtime\python.exe api_v2.py` :9882/9883 | **GPT-SoVITS venv + api_v2.py :9880 + :9881**（TITAN V，双实例并行，keqing2026 权重） |
| 转写引擎 | — | Paraformer-large **跑在 GPU**（CPU 的 5~27 倍）；NPU 版已弃用（NPU 现在只做桌宠视觉，不做转写） |
| 界面 | `node apps/cli/src/bin.ts` :19487 | 同一条命令，`DSH_HOME=~/刻鱼鱼/.dsh-src-run` |
| 启动器 | `.vbs` / `.bat` / `start-keyuyu.ps1` | **`./启动刻鱼鱼.sh`**（bash） |

### 11.3 启动与停止

```bash
cd ~/刻鱼鱼
./启动刻鱼鱼.sh                 # 默认：GPU 转写 + 双实例合成 + 界面，开浏览器
./启动刻鱼鱼.sh --status        # 只看状态与带 token 的入口地址
./启动刻鱼鱼.sh --restart       # 改完配置用这个
./启动刻鱼鱼.sh --stop          # 全停
./启动刻鱼鱼.sh --asr paraformer  # 识别临时退回 CPU 版（快 10 倍）
```

脚本会做四件事：预检（`nvidia-smi` 显存、keqing 权重、`node_modules`）
→ 自动 `chmod 600` 凭据 → 幂等跳过已在跑的服务 → **先把 `settings.json` 的 `asrBase` 写好再起界面**
（顺序不能反，否则插件会把旧值读进内存）。

合成默认起 **两个实例**（`:9880` + `:9881`），插件按句切块后轮流发，实测 1.44× 加速。

**自启（已备好，当前故意不启用）**

单元文件已写好：`~/.config/systemd/user/keyuyu.service`（`Type=oneshot` + `RemainAfterExit`，
`ExecStop` 调 `--stop`，`TimeoutStartSec=300`）。**当前已 `enabled`**：登录桌面后自动拉起
（转写走 GPU，不会长期占 NPU）。

```bash
# 手动启用 / 重启
systemctl --user enable --now keyuyu
journalctl --user -u keyuyu -f

# 要「开机就跑、无需登录」：再加 linger 并把 WantedBy 改成 default.target
sudo loginctl enable-linger radxa
```

> ✅ **NPU 已于 2026-11-15 重新启用（1 GB 上限，见 §7 / §13.1）**；以下是 11-06 的清理记录：
> ⚠️ **NPU 相关的一切曾在 2026-11-06 清理**：`aipu` 模块（`rmmod` + blacklist）、
> `:6018` 的 Whisper 转写服务、`npu-asr.service`、`~/asr-env`、`~/npu-env`、`~/转写`、
> `~/models/whisper-*` 与 `~/models/whisper-cix`（共约 4.6 GB）全部删除，`--asr npu` 已不可用。
> 2026-11-06 之后又删掉了 `~/models/firered`（2.5 GB）与 `~/asr/`（FireRedASR2S），`~/models` 已清空。
> 需要恢复 NPU 时看 §7 的说明（要重新下载模型与 .cix）。

### 11.4 迁移时改过的配置（排错先看这里）

| 文件 | 改动 | 不改会怎样 |
|---|---|---|
| `audio-segments` API | `GET /api/keyuyu/audio-segments?bvid&kind` → 逐句时间戳（`audio/<bvid>.<kind>.json`，`[{text,start,end}]` 秒）；界面据此做"念到哪句染哪句"（刻晴紫 `#a78bfa`）。没有该文件时前端按 4.6 字/秒估算 |
| `.dsh-src-run/keyuyu/settings.json` | `asrProvider=api`、`asrBase=http://127.0.0.1:6017/v1`、`asrModel=paraformer`、`ttsBase=http://127.0.0.1:9880`、`ttsApiVersion=v2`、`ttsRefAudio=/home/radxa/刻鱼鱼/GPT-SoVITS-engine/keqing2026/ref/keqing-ref.wav`、`apiKey=local`、`capsDir` 清空 | 识别报「连不上 CapsWriter」、合成报「连不上」；**CapsWriter-Offline 目录已删（1.5 GB Windows 二进制）** |
| `.dsh-src-run/.credentials.yaml` | 权限 `777 → 600` | DSH 直接拒绝启动：`readable beyond its owner` |
| `.dsh-src-run/storages/workspace.json` | 默认工作区 `C:\Users\WorkStation\…` → `/home/radxa/刻鱼鱼` | **点「＋新会话」报错、建不出会话** |
| `GPT-SoVITS-engine/keqing2026/tts_infer_keqing2026.linux.yaml` | 新建，权重路径改 Linux 绝对路径（2026-11-06 晚随 keqing2026 一起并入引擎目录） | 合成起不来（找不到 `D:\…` 权重） |
| `deepseek-harness-master/node_modules` | `CI=true pnpm install` 重装（11 分钟） | 从 NTFS 拷来的 pnpm 软链接全断，`node_modules/tsx` 不存在 |
| `packages/plugin/keyuyu/lib/client.js` | 「在右侧打开鱼塘」失败时**抛真实错误并弹提示**（原来异常被吞，点了没反应） | 面板没挂上时按钮没反馈 |
| `native/system/packages/linux-arm64/bin/glibc/system.node` | `scripts/fix-native-addon.sh` 自动补（本地 → npx 缓存 → `npm pack` 三级兜底，校验能 `require` 才落位）；启动器预检会调用 | 缺它时任何写库操作都报 `Cannot find module .../system.node`（flock 不可用），看视频直接 "This turn failed"；**`pnpm install` 或重建源码树后可能再次丢失，重跑脚本即可** |

### 11.5 已知限制

| 限制 | 说明 |
|---|---|
| **NPU 转写只有 0.5× 实时** | 5 s 音频约 10.5 s，10 分钟视频约 20 分钟；要快就 `--asr paraformer`（1.1 s / 5 s）。**历史口径：NPU 现已重新启用但只用于视觉，转写仍走 GPU** |
| **Whisper 中文专名会错** | 「刻鱼鱼」→「客于于」；项目内有同音纠正表机制 |
| **medium 的 `.cix` 不可用** | 与 HF whisper-medium **不同源**（线性探针留出集 R²=−273）；small 的 `.cix` 正常（相关系数 0.89） |
| B 站 Cookie | `SESSDATA/bili_jct/buvid3` 是 2026-10 的，可能已过期；过期后「开渔」会报错 |
| 「在右侧打开鱼塘」 | 必须**先有已挂载的会话**（右侧面板依附会话），否则只弹提示 |

### 11.6 相关文档

| 文件 | 内容 |
|---|---|
| `~/刻鱼鱼/Linux迁移说明.md` | Windows→Linux 的完整改动清单与踩坑 |
| `~/Desktop/ARM/NPU-离线转写机.md` | NPU 转写机（看门目录、输出 txt/srt/json） |
| `~/Desktop/ARM/语音转写-配置说明.md` | ⛔ 历史：FireRedASR2 的选型对比（权重已删，未采用） |
| `~/Desktop/ARM/Waydroid/` | **Waydroid 全部历史文档（v1→v10）+ 编译机清单 + 索引**；结论：能看 B 站、不能玩 3D，保留不动 |
| `~/刻鱼鱼/Agent必读-这是ARM机器.md` | **给 Agent 的 ARM 必读**：为什么只能在这台机器跑、红线、报错先编译源码、诊断命令、备份流程 |
| `~/Desktop/ARM/刻鱼鱼-文档/` | `~/刻鱼鱼/*.md` 的快照（**改动记录 §36 = 迁 Linux 的完整记录**）；项目本体不在包内 |
| `~/Desktop/ARM/NPU/cix-实测补记.md` | `.cix` 路线为什么通、`libaipudrv.so` 符号链接、`npu-top` 监控 |


---

## 12. 实测：90 分钟视频全流程（2026-11-06）

样本：`BV1pwxm6qEEs`（直播录像，**5408 秒**）。配置：GPU 转写 + 双实例 TTS + `ttsKinds=all`。

| 阶段 | 耗时 | 说明 |
|---|---|---|
| 取信息 + 弹幕 + 评论 | 3 s | 弹幕 6 条、评论 3 条 |
| **转写（GPU）** | **26.8 s** | 90 段 × 60 s，产出 **24562 字**，约 **200× 实时** —— ⚠️ 这是 **VAD/标点升级前**的数据；升级后同一素材约 **75 s（73×）** |
| 五类总结 | 9 s（热缓存） | 3 路并发 + 重点 + 点评 |
| **TTS 五类** | **15 分 26 秒** | 视频内容 8m42s / 点评 2m08s / 重点 1m54s / 评论 1m34s / 弹幕 1m08s |
| **合计** | **15 分 38 秒** | **TTS 占 99%** |

结论：

1. **转写已经不再是瓶颈**（升级后 73× 实时；升级前 200×），瓶颈完全在 TTS；
2. 双实例实测 **1.44×**（单实例 148.8 s → 双实例 103.1 s，同一段 411 字）——
   没到 2× 是因为两个实例抢同一块 GPU；
3. 想再快只有两条：把 `ttsKinds` 从 `all` 改成 `review`（五类→一类，TTS 降到约 2 分钟），
   或换更强的显卡（GPT 语义 token 阶段是单流，换代收益有限）。

### 12.1 跑这条流水线时踩到并修掉的坑

| 现象 | 根因 | 修法 |
|---|---|---|
| `CUDA out of memory`，要申请 120 GB | 90 分钟音频一次喂给 Paraformer，`batch_size_s` 没切开 | ASR 服务端先按 60 s 切段再逐段识别 |
| 插件报「音轨转写失败：接口返回 500」但服务端日志是 200 | 偶发；请求重试缺失、错误正文被丢掉 | `ai.js` 加 5xx 重试一次 + 把响应正文写进报错 |
| 流程卡死 5 分钟无任何动作 | `bili.js` 三个 fetch **都没有超时** | 分别加 20 s / 20 s / 600 s 超时 |
| 插件一直连已关闭的识别端口 | 启动器先起界面、后写 settings，插件启动时读旧值 | 把 `point_plugin` 提到 `start_web` 之前 |

### 12.2 关于告警

最后一轮（复用缓存转写）**零告警**，五类总结与五段音频全部产出。
此前那条「转写失败 500」是偶发，且同一时刻服务端记录为 200；已加防护，复现时可从报错正文直接定位。


---

## 13. 定稿清单（2026-11-07 最终版）

### 13.1 冻结的技术选型

| 决策 | 定稿值 | 理由 |
|---|---|---|
| 桌面 | KDE Plasma 5.27 Wayland + SDDM(Breeze) | 只有 KDE；GNOME 应用已删、会话已 `.disabled` |
| 配色 | **BreezeLight** | 机主要求改亮色 |
| 窗口管理 | **半屏/最大化吸附开启，四角触发关闭**：`ElectricBorderTiling=true`、`ElectricBorderMaximize=true`、**`ElectricBorderCornerRatio=0`**（四角不触发）、`[Tiling] padding=0` | 机主要求：要 Windows 式「拖边缘半屏/拖顶最大化」，**不要** macOS 式四角触发。padding 必须为 0，否则平铺窗口差 4px 贴不到底 |
| plasmashell 渲染 | 硬件（Mesa EGL → zink → Mali）+ `QSG_RENDER_LOOP=basic` | 软件光栅拖拽极卡（§10.7.1） |
| 转写引擎 | **Paraformer-large + VAD + 标点 + 正则纠错，跑 GPU**（:6017） | 约 **73× 实时**（90 分钟视频约 75 秒）；同模型 GPU 比 CPU 快 5~27 倍 |
| 合成引擎 | GPT-SoVITS v2pro + keqing2026（**v5dev 微调**），**双实例**（:9880/:9881） | 双实例 **1.63×**；**v5 CFM 批量补丁后单请求 2.05×**（105 字 29.99s→14.65s）；五类全合成端到端 8m17s→6m19s。关批量：`GPT_SOVITS_V5_CFM_BATCH=0` |
| 合成范围 | `ttsKinds = all`（五类全合成） | 机主明确要求保留 |
| NPU | **重新启用（2026-11-15），内存上限 1 GB** | 机主要求用 NPU；驱动源码里 `aipu_mm_add_iova_region()` 写死分配 3 GB，`iova_region_size` 先 2 GB 再压到 **1 GB（`0x40000000`）** 重编后实测 **+1055 MB**。模块：`/lib/modules/6.6.89-6-sky1/updates/dkms/aipu.ko`（自编译），自加载 `/etc/modules-load.d/aipu.conf`，黑名单已删 |
| 项目位置 | **全部在 `~/刻鱼鱼/`（18 GB，含引擎/模型/权重/源码树/数据）** | 自包含；系统只需 ffmpeg + node + NVIDIA 驱动 + systemd 单元 |
| 开机自启 | `keyuyu.service`：**登录桌面后拉起**（`WantedBy=graphical-session.target`），`PartOf` 让注销即停；**linger 关闭**。另由 `~/.config/autostart/keyuyu-console.desktop` → `scripts/开机窗.sh` 弹 **Konsole 状态窗口 + 浏览器界面**（服务本身 `--no-browser`）。**`TimeoutStopSec=180`**（停四服务约 40s，60s 会判 timeout failed） | 机主明确：没有桌面也不会用，不提前占资源。需要"开机即跑"时：`loginctl enable-linger` + `WantedBy=default.target` |
| Waydroid | **保留不动**（2026-11-06 机主决定）：能启动、能看 B 站；**玩不了 3D 游戏**（原因见 §7）。容器服务 `waydroid-container` 常驻，会话用 `waydroid session start` / 菜单里 Android 图标 | 别删：菜单里那 20 个 Android 图标是它的入口，不是垃圾 |
| 备份（**ARM 特殊性**） | 这块板**没有 x86 那套救援体系**（无 BIOS 菜单/WinRE，也跑不了 x86 的 exe）：备份只能**关机拆 NVMe → 接到 x86 电脑 → PE 分区根目录的 `RawCopy.exe` 整盘拷成 `.img`**；恢复用同一工具反向写回，目标盘 ≥ 238.5 GB。详见 `系统镜像备份-说明.md` §0.1 |
| 备份（通用） | **动系统前先做整盘镜像** —— 本机标准流程（**机器 A = O6，机器 B = 另一台 x86 电脑**）：A 关机 → A 拆 NVMe → **B 插 EasyU PE U 盘、同时把拆下的 NVMe 用硬盘盒也接到 B** → B 进 PE 运行根目录的 `RawCopy.exe`（HDDGURU）→ SOURCE 选整块 SSD、TARGET 选 File，镜像存进 **B 的本地硬盘**（`.img`，未压缩 238.5 GB，需 ≥240 GB 空闲）。**PE 里务必先卸盘符**：PE 会自动给 ext4/EFI 分区挂 `C:` `D:` 等，RawCopy 会报错；用 DG 看盘符后 `mountvol X: /d` 逐个卸载再点 START；`scripts/backup-system-image.sh` 只是"不拆盘"的备选 | 已有 65 GB 数据在盘上，一次 SDDM/EGL 级别的改动就可能进不了桌面。**恢复必须整盘**（`/config` 与 `/boot/efi` 也在盘上） |
| 桌面应用 | 应用商店 **Discover**（`plasma-discover`，QtWidgets，正常）；监视器用**桌面部件**（systemmonitor.cpu / .memory）+ **btop**（`系统监视器（终端）`启动器） | `gnome-software`/`gnome-system-monitor`/`plasma-systemmonitor` **均已卸载**；后者的菜单残留项用 `~/.local/share/applications/org.kde.systemmonitor.desktop`（`NoDisplay=true`）隐藏 |

### 13.1.1 应用内的最新能力（2026-11-07 定稿）

| 能力 | 状态 |
|---|---|
| 逐句高亮 | 合成时按句切块记录时间戳（`audio/<bvid>.<kind>.json`），播放时当前句染 `#a78bfa`；无时间戳的老音频按 4.6 字/秒估算 |
| 音频 Range | `/api/keyuyu/audio` 支持 206 分段，大 WAV 不再"播到一半停" |
| TTS 截断 | `ttsChars=4000` + 按句末截断；超出会在进度里提示 |
| 总结顺序 | 点评 → 视频内容 → 重点片段 → 弹幕 → 评论 |
| 合成实例 | 2 个（三实例快 19% 但显存峰值 98%，已回退） |
| 鲸鱼挂件 | 两个 profile 都装了 `dsh-whale-widget@0.4.2`；DSH(:3080) 需重启生效；**余额需要 API Key**，没有就显示 `—`（账号路由会 429） |
| **中间阅读视图** | 注册为 `conversation.view` 页签「阅读」（和「聊天」并列）；点左侧鱼塘条目 → 自动切过去显示五类总结 + 音频。**注意**：页签条只在有"视图操作按钮"时才展开，所以另注册了头部「阅读」按钮 |
| **合成看门狗** | `scripts/tts-watchdog.sh`：每 180s 探活两个 TTS 实例，连续 2 次失败自动重启（实例偶发卡死：端口在听、GPU 0%、请求不回） |
| **「（音）」标记已去除** | 提示词不再要求模型给不确定专名加「（音）」；`util.js` 的 `stripPhoneticMarks()` 在**保存总结前**与**合成前**各清一次；历史 120 段总结里 34 段已清洗。**旧音频不批量重做**（机主决策，需要时 `scripts/resynth.mjs <bvid> <kind>`） |
| **数据规模（2026-11-14）** | 24 条视频记录（全部 done），`audio/` 1.4 GB，项目 19 GB |

### 13.2 一条命令验收

```bash
cd ~/刻鱼鱼 && ./启动刻鱼鱼.sh --status
# 期望：识别·GPU OK :6017 / 合成·A OK :9880 / 合成·B OK :9881 / 界面 OK :19487
```

再跑一次端到端（可选，约 2 分钟）：

```bash
# 转写
curl -s -X POST http://127.0.0.1:6017/v1/audio/transcriptions \
  -F "file=@/home/radxa/Desktop/语音合成_显卡.wav" -F "model=paraformer"
# 合成
curl -s -X POST http://127.0.0.1:9880/tts -H 'Content-Type: application/json' \
  -d '{"text":"定稿验收","text_lang":"zh",
       "ref_audio_path":"/home/radxa/刻鱼鱼/GPT-SoVITS-engine/keqing2026/ref/keqing-ref.wav",
       "prompt_text":"——说出你想要的报酬吧，因为那是你应当收取的。","prompt_lang":"zh"}' \
  -o /tmp/t.wav -w "%{http_code}\n" && head -c4 /tmp/t.wav
```

### 13.3 已知限制（定稿时仍存在）

| 项 | 说明 |
|---|---|
| 合成慢 | 五类全合成 **实测 15 分 26 秒/条**（双实例；单实例 23 分钟左右）。瓶颈是 GPT 语义 token 单流：双实例 1.63×、三实例 1.95×，但三实例显存峰值 98%，已回退到双实例 |
| 内存偏紧 | 双 TTS 各约 3.0~3.3 GB（显存）+ 转写 1.5 GB；15 GB 内存可用约 3.5~4.8 GB。**别起第三个合成实例**（峰值 12.05 GB / 12.29 GB） |
| B站限流 | 20 分钟内连跑 5 条会被卡在抓取步；正常节奏无问题 |
| 专名错字 | 已用**服务端正则纠错**兜住（`[克课可刻][鱼玉雨][鱼羽玉与雨] → 刻鱼鱼` 等）；专名仍可能漏，遇到就往 `_HOTFIX_RULES` 加 |
| 登录界面 | X11 greeter 绑 `card1`（DP-2）；换显示器插口必须同步改 `/etc/X11/xorg.conf` |
| **阅读视图要开会话** | 中间「阅读」页签只在**打开会话后**才出现（DSH 空白页没有页签条）；左侧点条目会自动切过去，若被折进「更多」菜单，头部还有「阅读」按钮兜底 |
| 鲸鱼余额可能显示 `—` | 挂件优先用 `DEEPSEEK_API_KEY`（本机未配）；没 key 时走账号态，`platform.deepseek.com` 会 429 限流 → 显示超时。**不影响刻鱼鱼** |
| **QtQuick 应用可能白屏** | 本机 QtWayland 只有 `wayland-egl` 缓冲集成，Mesa/zink 的 EGLConfig 匹配不上 → QtQuick 窗口创建得到但画不出来（`plasma-systemmonitor` 实测白屏；QtWidgets 的 Discover 正常）。绕法：用桌面部件、终端工具（btop），或等 Qt/驱动更新 |

### 13.4 定稿这轮做的事

1. 转写/合成引擎**搬到 `~/刻鱼鱼/GPT-SoVITS-engine`**（26 GB），删掉旧路径与 18 GB 的 Windows 发行版；
2. NPU 相关（模型 4.6 GB、环境、服务、命令、桌面图标）**全部删除**，`aipu` blacklist 保留（**2026-11-15 已重新启用，见 §7 / §13.1**）；
3. FireRedASR2 半成品权重（2.5 GB）与 `~/asr/` 删除；
4. 文档全面改口径：NPU/FireRedASR2 的章节加「历史记录」横幅，路径全部指向新位置。

---

## 14. 浏览器 GPU 硬件加速（2026-11-30）

**结论**：Firefox ESR 修前是 **纯软件渲染**（`Compositing: WebRender (Software)`，WebGL 直接创建失败），
修后 **`Compositing: WebRender`（硬件）+ `WebGL → Mesa zink → Mali-G720`**。
只改了 3 个用户级文件，没动系统 / 驱动 / KWin。完整过程、日志与 CPU 数据见
**`浏览器GPU加速-修复记录-20261130.md`**，采样在 `captures/firefox-gfx-20261130.txt`。

**两层根因**：

1. **gfxInfo 认错卡**：TITAN V（`0x10de:0x1d81`）在 PCI 上、显示却走 Mali（platform device，不在 `/dev/dri/cardN`）。
   Firefox 取到 NVIDIA 的 PCI ID → 命中 `FEATURE_FAILURE_OLD_NVIDIA` 黑名单 → WebRender / WebGL / WebGPU / DMABUF 全被拉黑。
2. **Wayland 下 EGL 选错后端**：CIX 的 EGL 分发在 Wayland/GBM 平台默认选 **ARM 专有 EGL**（`EGL vendor: ARM`，只有 GLES）。
   合成器要的 EGLConfig 给不出 → `Failed to create EGLConfig for WebRender!` → `Fallback WR to SW-WR`。
   指定 `__EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json` 后走 Mesa EGL（zink）即正常。

**修法（`scripts/11-fix-firefox-gpu.sh --apply` 可重复执行）**：

- `~/.mozilla/firefox/0nuskp9n.default-esr/user.js`
  → `gfx.webrender.all=true`、`gfx.webrender.software=false`、`layers.acceleration.force-enabled=true`、`webgl.force-enabled=true`
- `~/.local/share/applications/firefox-esr.desktop`（覆盖系统同名条目，只影响 Firefox）
  → `Exec=env __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json /usr/lib/firefox-esr/firefox-esr %u`
- `~/.local/bin/firefox-esr` → 终端启动也带同样环境

**验证**：

```bash
~/Desktop/ARM/scripts/11-fix-firefox-gpu.sh --check    # 期望「配置齐全 ✔」
# about:support → Graphics：Compositing=WebRender；WebGL 渲染器=Mesa -- zink … Mali-G720
pid=$(pgrep -f '^/usr/lib/firefox-esr/firefox-esr$' | head -1)
ls -l /proc/$pid/fd | grep -E 'mali0|dma_heap'          # 应有 /dev/mali0
cat /sys/class/misc/mali0/device/devfreq/*/cur_freq     # 空闲 72 MHz，干活 216~600 MHz
```

**仍未解决（平台限制）**：网页视频 **没有硬解** —— Mali 没有 VA-API 驱动、CIX P1 的 VPU 没暴露
V4L2 解码节点（`/dev/video*` 只有 ISP/摄像头），Firefox ARM64 也不支持 V4L2 解码；H264/VP9 仍走 CPU。
**合成/缩放/WebGL 已经走 GPU**，视频解码这台机器没有可用通路。

**回滚**：`scripts/11-fix-firefox-gpu.sh --rollback`（或删那 3 个文件），重启 Firefox。

---

## 15. 桌面 Mali GPU 监视部件（2026-11-30）

**结论**：桌面 CPU 下方新增 **Mali GPU 使用率** 部件（applet 30，运行时 `1726,326 180×260`），
**与 CPU 同一套 barchart 风格**：`Total GPU Use`、100/75/50/25/0 刻度、5 条网格、蓝条、两条图例（总使用率/频率）。
完整说明见 **`桌面GPU监视-20261130.md`**，定稿实拍 `captures/desktop-gpu-final-20261130.png`。

**为什么是估算**：本机 mali_kbase 没有暴露非 root 可读的 busy 计数——
`/sys/kernel/debug/mali0` 只有 root 能进；`/sys/class/misc/mali0/device/` 没有 utilisation；
devfreq 没有 `load`；`/proc/interrupts` 没有 GPU 行；tracefs 没有 mali 事件。
所以按 simple_ondemand 的调频做时间加权：`usage ≈ (平均频率-72)/(1000-72)×100%`，
数据源是 `/sys/class/devfreq/CIXH5000:00/trans_stat`（当前状态的 time 实时增长）。

**组成**：

| 路径 | 作用 |
|---|---|
| `~/.local/share/plasma/plasmoids/org.radxa.maligpu/` | QML 部件（每 1 s 跑一次 helper） |
| `~/.local/bin/mali-gpu-stat` | 采样，输出 JSON：`usage/freq/avg/min/max/status` |
| `~/Desktop/ARM/桌面GPU部件/` | 源码副本（恢复用） |
| `~/Desktop/ARM/scripts/12-install-gpu-widget.sh` | `--install` / `--check` / `--remove` |

**验证**：

```bash
~/Desktop/ARM/scripts/12-install-gpu-widget.sh --check   # 期望「配置齐全 ✔」
~/.local/bin/mali-gpu-stat                               # 空闲 {"usage":0,"freq":72,...}
cat /sys/class/devfreq/CIXH5000:00/cur_freq              # 干活时会升到 216~1000 MHz
```

**注意**：

- 0% 可能是“GPU 在 72 MHz 就干完了”，不等于没渲染；重载时频率会升、点阵会往上走。
- 只覆盖 Mali；TITAN V 用 `nvidia-smi`，NPU 用 `npu-top`。
- 改了 `main.qml` 要 `systemctl --user restart plasma-plasmashell`；改坐标要先停 plasmashell 再改
  `ItemGeometries-1920x1080`（config→runtime 有 +14/+54/-28/-28 的边距差）。
- 如果以后能拿到 root，读 `/sys/kernel/debug/mali0/gpu_utilisation` 可把估算换成真实 busy%，
  只需替换 `mali-gpu-stat` 的输出。

---

## 16. 终端「系统监视器」加 GPU（2026-11-30）

**结论**：桌面图标「系统监视器（终端）」现在打开的是 **btop + GPU 上下分屏**——
上 btop（CPU/内存/磁盘/网络/进程），下 `mali-top`（Mali `Usage` 用 braille 点阵图 + 百分比（btop CPU 每核同款，从底部填充；<50 绿 / 50–80 黄 / ≥80 红，Freq 条与 History 同色联动）；
另附 Freq / TITAN V / History / 温度功耗）。
实拍 `captures/terminal-gpu-monitor-20261130.png`，完整说明 `终端GPU监视-20261130.md`。

**为什么分屏**：btop 1.2.13 没有 GPU 面板（1.3+ 也只认 NVIDIA/AMD/Intel）；`ksystemstats` 的 GPU 插件同样不认 Mali。
所以保留 btop，用 tmux 在同一个 Konsole 窗口里切一块 GPU 面板，Mali 数据复用 `mali-gpu-stat`。

**组成**：

| 路径 | 作用 |
|---|---|
| `~/.local/bin/system-monitor.sh` | tmux 入口：`btop` + `split-window -v -l 9 mali-top` |
| `~/.local/bin/mali-top` | GPU 面板（`Usage` braille 点阵；`q`/Ctrl-C 退出） |
| `~/.config/tmux/sysmon.conf` | 关状态栏、鼠标、蓝色分隔（colour39）、标题 |
| `~/.local/share/applications/btop-monitor.desktop` | `Exec=konsole -e /home/radxa/.local/bin/system-monitor.sh` |
| `~/Desktop/ARM/终端GPU监视/` | 以上源码副本 |
| `~/Desktop/ARM/scripts/13-install-terminal-monitor.sh` | `--install` / `--check` / `--remove` |

**验证**：

```bash
~/Desktop/ARM/scripts/13-install-terminal-monitor.sh --check   # 期望「配置齐全 ✔」
~/.local/bin/mali-top --once                                   # 一次性打印 Mali + TITAN V
tmux list-panes -a -F "#{pane_index} #{pane_current_command} h=#{pane_height}"   # 运行时应有两 pane
```

**注意**：Mali 使用率仍是 devfreq 调频估算（`0%` 可能只是 72 MHz 轻载）；
TITAN V 是 `nvidia-smi` 原始值；不显示每进程 GPU 占用（Mali 无该计数）。
`--remove` 会把桌面条目退回 `konsole -e btop` 并删除新增文件。

---

## 17. AMD RX 9070（借测）说明（2026-11-30 澄清）

**背景**：机主曾把朋友的 **RX 9070（非 XT，RDNA4 / gfx1201）** 插在本机（Orion O6）上，
当时装的是 **官方 Ubuntu 24 ARM64 版**（UEFI+ACPI 直接安装，**不是** Radxa/CIX 镜像），
**Waydroid 跑手机游戏一切正常**（含鸣潮安卓版）。

> 为什么官方 Ubuntu 能驱动而现在的 Debian 12 不行：官方 Ubuntu 24 的通用 arm64 内核
> （HWE 6.11/6.14）+ `linux-firmware` 带 RDNA4（gfx1201 / gc_12 / navi48）支持；
> 而本机现在的 Debian 12 是 CIX BSP 内核 `6.6.89-6-sky1`，`amdgpu` 只到 gfx11、固件也没有 RDNA4。

**现在（Debian 12）为什么不能用**：
本机 11-01 后重装为 Debian 12，内核 `6.6.89-6-sky1`：

| 检查 | 结果 |
|---|---|
| `amdgpu.ko` 支持的代际 | 只有 **gfx10 / gfx11（RDNA1~3）**，没有 gfx12/RDNA4 字符串 |
| `/lib/firmware/amdgpu/` | 没有 `gc_12 / navi48` 等 RDNA4 固件 |
| 结论 | **现在插 RX 9070 大概率不认卡**（`lspci` 能看到设备，但 `amdgpu` 不绑定） |

**与 Waydroid 重编译无关**：`out-waydroid-hwc-*.tar.gz`、`patches_arm_stride.py`、
`scripts/08-build-a14-waydroid.sh`、`vendor_a.img`、Vulkan ICD 等，都是为 **Mali 图形栈 / Waydroid**
做的（见 §7 与 `OrionO6-Waydroid-3D-操作全记录.md`），**不是为 AMD 卡准备**。

**ROCm / PyTorch**：机主从未走过这条路。ROCm 官方只支持 x86_64（arm64 无官方构建），
GPT-SoVITS / Paraformer 继续跑在 TITAN V（CUDA）。

**以后想在本机用 9070**：装 **官方 Ubuntu 24 ARM64**（推荐 24.04.3+，HWE 内核 6.14 自带 RDNA4 支持）
+ `linux-firmware` + Mesa 25.x 即可（机主已实测）；在现有 Debian 12/CIX 内核上换内核风险高，不推荐。
要拿 AMD 卡跑 **AI（ROCm/PyTorch）**，请换 **x86 机器**（ROCm 官方支持 gfx1201；CUDA 路线用 NVIDIA）。

---

## 18. GPU 升级选型（2026-12-01 决定）

- 机主目标：给 TTS/ASR 换张更快的卡。**最终决定：闲鱼淘二手 Tesla V100 16GB PCIe（¥2000~3500）**。
- 完整讨论、候选卡对比、否决理由（9070 XT 在 ARM 无 ROCm、3080 20G 魔改不值、T10 算力减半且不亮、
  P100 无张量核心、T4/P4 算力低、民间"Tesla V4"手搓卡 70W 锁功耗风险高）见 **`GPU-升级选型讨论记录-20261201.md`**；验收流程见 **`GPU-二手V100-购买与验收清单.md`**。
- 硬约束：**音质不能降**（不做低步数提速）；**不碰 BIOS/UEFI/内核/vBIOS**；二手 HBM 必须过 ECC 验收。
- 现有 TITAN V 保留作回退（V100 同驱动、同 sm_70，torch 不用重编）。

