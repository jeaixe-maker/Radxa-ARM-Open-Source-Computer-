# 交接给下一位 Agent（先读我）

> 这份文件是给**后续接手的 AI Agent**写的，不是给人看的概览。
> 目标：让你在 10 分钟内知道这台机器现在是什么状态、哪些坑不能再踩、怎么验证一切正常。

---

## 0. 30 秒

| 项 | 值 |
|---|---|
| 机器 | Radxa Orion O6，CIX P1（Cortex-A720×12），Mali-G720，15 GB，NVMe 234 GB |
| 系统 | Debian 12 bookworm arm64，内核 `6.6.89-6-sky1` |
| 桌面 | **KDE Plasma 5.27（Wayland）**，GNOME 43 保留可切 |
| 独显 | NVIDIA TITAN V 12 GB（Volta，sm_70），**只做计算，显示永远走核显** |
| 用户 | `radxa`（sudo 密码由机主提供，**不在本包内**） |
| 交接日期 | 2026-11-05 |

**一句话状态**：系统配置全部完成并验证通过；桌面、输入法、显卡（计算）、
CUDA + PyTorch、TTS 语音合成、音频播放都可用；Waydroid 3D 和 NPU 两个方向已试过、
**受硬件/驱动限制走不通**，不是没做完。

---

## 1. 阅读顺序

1. **本文件** —— 状态、红线、恢复手段
2. `OrionO6-系统配置-操作全记录.md` —— 12 章，所有系统改动的命令与理由（**最重要**）
3. `state/system-info.txt` —— 2026-11-05 的真实状态快照，可直接和当前机器对比
4. `NPU/NPU.MD` —— NPU 可行性结论（跑不动，别再试）
5. `OrionO6-Waydroid-3D-操作全记录.md` —— Waydroid 3D 现状与未解问题
6. `历史-Waydroid-交接文档-v10.md` —— 更早的窗口/零拷贝交接

---

## 2. 环境事实（快照 2026-11-05）

```
内核    6.6.89-6-sky1（Radxa 定制，DKMS: cix-drivers / r8125 / r8126 / radxa-overlays / nvidia）
桌面    Plasma 5.27 Wayland，KWin 强制 KWIN_COMPOSE=O2ES（否则软件渲染）
GL      zink Vulkan 1.4 → Mali-G720-Immortalis（桌面 GL 走 zink，GLES 走 ARM 原生）
CUDA    12.6.85 @ /usr/local/cuda-12.6
PyTorch 2.6.0（**自编译**，arch=['sm_70']）
GPU     TITAN V 580.196.07，空闲 ~35 W / 42 ℃
磁盘    88 G / 234 G 已用
```

关键服务（应全部 `active`）：

```bash
systemctl --user is-active fcitx5 caffeine        # 输入法 / 防熄屏
systemctl is-active nvidia-compute keep-cix-graphics ssh gdm
```

---

## 3. 已完成的事项

| # | 事项 | 怎么验证 |
|---|---|---|
| 1 | APT 换清华 TUNA（板级源未动） | `grep tuna /etc/apt/sources.list.d/50-*.list` |
| 2 | fcitx5 中文输入法 | `systemctl --user is-active fcitx5`，Ctrl+Space |
| 3 | KDE Plasma 5.27 为默认会话 | `loginctl show-session $(loginctl \| awk '$3=="radxa"{print $1}') -p Desktop` → `KDE` |
| 4 | Firefox 为默认浏览器 | `xdg-settings get default-web-browser` → `firefox-esr.desktop` |
| 5 | 桌面 DSH Web 启动器 | `~/Desktop/DSH-Web.desktop` 双击 |
| 6 | NVIDIA 驱动（计算专用） | `nvidia-smi -L`；`glxinfo -B \| grep Device` 仍是 Mali |
| 7 | GPT-SoVITS 环境 | `~/GPT-SoVITS-v5-20261005/使用说明.md` |
| 8 | CUDA + 自编译 PyTorch | `venv/bin/python -c "import torch;print(torch.cuda.get_arch_list())"` → `['sm_70']` |
| 9 | GPU 推理（比 CPU 快 17~20×） | `tts_test.py --device cuda --half` |
| 10 | 禁止熄屏/休眠（四层） | `qdbus ... PolicyAgent.HasInhibition 4` → `true` |
| 11 | 播放器 Elisa + mpv | 双击 wav |
| 12 | 桌面语音样张 | `~/Desktop/语音合成_*.wav` |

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

---

## 5. 常用验证（跑一遍全绿 = 环境没坏）

```bash
# 显卡与计算
nvidia-smi -L
venv=/home/radxa/GPT-SoVITS-v5-20261005/venv
$venv/bin/python -c "import torch;print(torch.__version__, torch.cuda.get_arch_list(), torch.cuda.is_available())"

# 显示仍在核显（关键！不能变成 nvidia）
glxinfo -B | grep Device        # 期望 zink Vulkan ... Mali-G720

# 中文输入法
systemctl --user is-active fcitx5; fc-list :lang=zh | wc -l   # 3x 个中文字体

# 防熄屏
qdbus org.kde.Solid.PowerManagement /org/kde/Solid/PowerManagement/PolicyAgent \
  org.kde.Solid.PowerManagement.PolicyAgent.HasInhibition 4     # true

# 语音合成（GPU，约 10 秒出一条）
cd /home/radxa/GPT-SoVITS-v5-20261005
$venv/bin/python tts_test.py --device cuda --half \
  --text "测试一下，现在可以正常合成。" \
  --prompt-text "欢迎大家来体验达摩院推出的语音识别模型" \
  --out /tmp/check.wav
```

---

## 6. 出问题怎么救

### 图形起不来 / 黑屏

1. `Ctrl+Alt+F3` 切 TTY，或从别的机器 `ssh radxa@<IP>`（ssh 已启用）
2. 如果怀疑是 NVIDIA 驱动：`sudo /root/nvidia-rollback.sh` → 重启
3. 如果是会话问题：登录界面齿轮选「GNOME」，或
   `sudo dbus-send --system --dest=org.freedesktop.Accounts /org/freedesktop/Accounts/User1000 \
      org.freedesktop.Accounts.User.SetXSession string:gnome`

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
| NPU 推理（TTS/ASR） | ❌ | `/dev/aipu` 正常满频，但公开软件栈驱动不了；实测算力 5~20 GFLOPS（标称 45/60 TOPS），差 3000 倍 |
| CUDA 13 | ⛔ | 不支持 Volta，永久放弃 |
| Chromium/Electron 下中文 | ⚠️ | Wayland 会话里不行，X11 会话可以 |

---

## 8. 关键路径

| 路径 | 内容 |
|---|---|
| `~/Desktop/ARM/` | 本资料包 |
| `~/GPT-SoVITS-v5-20261005/` | TTS 项目 + `venv/` + `tts_test.py` |
| `/usr/local/cuda-12.6/` | CUDA toolkit |
| `/var/tmp/torch-wheel/` | 自编译 torch wheel（重装用；`/var/tmp` 重启可能被清，**建议备份到持久目录**） |
| `/root/nvidia-rollback.sh` | NVIDIA 一键卸载 |
| `/root/apt-sources-backup-20261101-231900/` | 原始 apt 源 |
| `/root/radxa-accountsservice.bak` | 原始会话配置 |
| `~/.local/bin/` | `dsh-web.sh`、`caffeine.py` |
| `~/.config/systemd/user/` | `fcitx5.service`、`caffeine.service` |

> ⚠️ `/var/tmp/torch-wheel/` 是临时目录。**接手第一件事建议**：
> `mkdir -p ~/keep && cp /var/tmp/torch-wheel/*.whl ~/keep/`，否则哪天 `/var/tmp` 被清，
> 重编一次要 88 分钟。

---

## 9. 使用本包

```bash
tar xzf ARM-交接包-20261105.tar.gz
cd ARM && sha256sum -c MANIFEST.sha256     # 27 个文件应全部 OK
```

包内**不含任何口令、密钥、token**。sudo 密码请向机主索取，不要写进文档。
