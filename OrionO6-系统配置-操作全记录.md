# Radxa Orion O6 系统配置 全部操作记录

- **时间**：2026-11-01 ~ 2026-11-05（Asia/Shanghai）
- **机器**：Radxa Orion O6，CIX P1（Cortex-A720×12 + A520），Mali-G720（Immortalis），15 GB，NVMe 234 GB
- **系统**：Debian 12 bookworm arm64，内核 `6.6.89-6-sky1`
- **桌面**：KDE Plasma 5.27（Wayland）；登录 **SDDM + Breeze**（2026-11-06 起，GNOME 已卸载）
- **独显**：NVIDIA GV100 [TITAN V] 12 GB，`0000:c1:00.0`，只做计算，显示始终走核显

> **本文写于 2026-11-05，记录当时的状态。2026-11-06 之后的变更**（登录换 SDDM、桌面改亮色、
> 刻鱼鱼转写改 GPU、NPU 关闭清理、GPT-SoVITS 引擎并入 `~/刻鱼鱼/GPT-SoVITS-engine`）
> **以 `2026-11-06-变更记录.md` 与 `AGENT-HANDOVER.md` 为准**；本文里的 GDM/GNOME 相关段落属历史。
>
> 本文只记录**实际执行过**的操作：命令、结果、踩过的坑、回滚方式。
> Waydroid 3D 相关内容见同目录 `OrionO6-Waydroid-3D-操作全记录.md`。

---

## 0. 一览

| # | 项目 | 结果 | 章节 |
|---|---|---|---|
| 1 | APT 换国内源 | 清华 TUNA，7.6 MB/s | §1 |
| 2 | 中文输入法 | fcitx5 + 拼音，Ctrl+Space | §2 |
| 3 | 桌面 | KDE Plasma 5.27，已设为默认会话 | §3 |
| 4 | 默认浏览器 | Firefox ESR（原 Chromium） | §4 |
| 5 | 桌面启动器 | DSH Web 双击启动 | §5 |
| 6 | NVIDIA 驱动 | 580.196.07，计算专用，显示仍走核显 | §6 |
| 7 | TTS 环境 | GPT-SoVITS v2Pro，venv + 依赖 | §7 |
| 8 | CUDA + PyTorch | CUDA 12.6 + 自编译 torch sm_70 | §8 |
| 9 | GPU 推理 | TITAN V 比 CPU 快 **17~20 倍** | §9 |
| 10 | 禁止熄屏 | 四层拦截（含 D-Bus 抑制锁） | §10 |
| 11 | 播放器 | Elisa + mpv，音频通路已验证 | §11 |
| 12 | 语音样张 | 3 个 wav 在桌面 | §12 |

---

## 1. APT 源换清华 TUNA

改了 4 个 Debian 官方源文件，**Radxa 板级源保持不动**（内核/驱动依赖它）：

| 文件 | 内容 |
|---|---|
| `/etc/apt/sources.list.d/50-bookworm.list` | `https://mirrors.tuna.tsinghua.edu.cn/debian bookworm main contrib non-free non-free-firmware` |
| `50-bookworm-updates.list` | 同上 `bookworm-updates` |
| `50-bookworm-backports.list` | 同上 `bookworm-backports` |
| `50-bookworm-security.list` | `https://mirrors.tuna.tsinghua.edu.cn/debian-security bookworm-security …` |

未改动：`70-radxa.list`、`80-radxa-cd8180.list`、`local-apt-repository.list`。

实测 `apt update` 拉 32 MB / 4 秒 ≈ **7.6 MB/s**（原 `deb.debian.org` 首包就要 2.3 秒）。

**回滚**：
```bash
sudo cp /root/apt-sources-backup-20261101-231900/*.list /etc/apt/sources.list.d/ && sudo apt update
```

---

## 2. 中文输入法 fcitx5

装：`fcitx5` 5.0.21 + `fcitx5-chinese-addons`（拼音/双拼/五笔）+ `fcitx5-frontend-gtk3/gtk4/qt5` +
`fcitx5-config-qt` + `fcitx5-material-color` + `im-config`。

用户配置：

| 文件 | 作用 |
|---|---|
| `~/.config/environment.d/95-fcitx5.conf` | `GTK_IM_MODULE` / `QT_IM_MODULE` / `XMODIFIERS` = fcitx |
| `~/.config/plasma-workspace/env/fcitx5.sh` | Plasma 会话专用（Plasma 不读 GNOME 那套） |
| `~/.config/fcitx5/profile` | 默认组 `keyboard-us` + `pinyin` |
| `~/.xinputrc` | `run_im fcitx5` |
| `~/.config/systemd/user/fcitx5.service` | 自启动（见下方坑） |

用法：**Ctrl+Space** 切换中英；`fcitx5-configtool` 图形设置。

### 坑 1：Plasma 下完全不启动

Plasma 5.27 把 XDG 自启动交给 systemd 的 `xdg-desktop-autostart.target`，
而 `systemd-xdg-autostart-generator` **会直接跳过带 `X-GNOME-Autostart-Phase` 的条目**（实测验证）：

| 桌面文件内容 | 是否生成自启动 unit |
|---|---|
| 带 `X-GNOME-Autostart-Phase=Applications` | ❌ 跳过 |
| 去掉该键 | ✅ `app-org.fcitx.Fcitx5@autostart.service` |

GNOME 是 gnome-session 自己跑 autostart 所以没事，换到 Plasma 就彻底没人启动。

**修法**：改用 systemd user service，两个桌面通吃，还能崩溃重启：

```ini
# ~/.config/systemd/user/fcitx5.service
[Unit]
Description=Fcitx5 中文输入法
After=graphical-session.target plasma-kwin_wayland.service
PartOf=graphical-session.target
[Service]
Type=simple
ExecStart=/usr/bin/fcitx5
Restart=on-failure
RestartSec=3
[Install]
WantedBy=graphical-session.target
```

之前的 `~/.config/autostart/org.fcitx.Fcitx5.desktop` 已移除。

验证：`Loaded addon wayland / waylandim / dbus / pinyin` 全部加载，
GTK 窗口里 `fcitx5-remote` 状态 1 → 切 pinyin 后 2。

---

## 3. KDE Plasma 5.27 桌面

装（`--no-install-recommends`，**避免 SDDM 顶掉 GDM**）：

```bash
sudo apt install -y --no-install-recommends \
  kde-plasma-desktop kwin-wayland kwin-x11 plasma-workspace-wayland plasma-nm plasma-pa \
  powerdevil kde-config-gtk-style kscreen systemsettings xdg-desktop-portal-kde \
  breeze-gtk-theme plasma-widgets-addons
```

- 下载 204 MB / 571 个包，磁盘 7.0 G → 8.3 G
- 会话：`/usr/share/wayland-sessions/plasmawayland.desktop`、`/usr/share/xsessions/plasma.desktop`
- ~~显示管理器仍是 **GDM**，GNOME 完整保留~~ → **2026-11-06 已变**：DM 换成 **SDDM + Breeze**，
  GNOME 应用卸载、会话改名 `.disabled`。本节后续的「GDM」相关说法仅作历史记录，
  当前状态以 `桌面与登录管理器-20261106.md` 与 `AGENT-HANDOVER.md` §10 为准。

### 坑 2：设了默认会话但登录还是 GNOME

GDM 读的是 AccountsService 的 **`Session`** 键，我第一次写的是 **`XSession`**（那是 LightDM 用的），
`Session=` 一直是空 → 回落 gnome。`Properties.Set` 对 `Session` 不开放，最后直接改文件 + 重启 accounts-daemon：

```bash
sudo sed -i 's/^Session=.*/Session=plasmawayland/' /var/lib/AccountsService/users/radxa
sudo systemctl restart accounts-daemon
gdbus call --system --dest org.freedesktop.Accounts \
  --object-path /org/freedesktop/Accounts/User1000 \
  --method org.freedesktop.DBus.Properties.Get org.freedesktop.Accounts.User Session
# → ('plasmawayland',)
```

### 坑 3：KWin 在 Mali 上起不来（关键）

`graphics-switch.sh` 之外，KWin 5.27 默认用桌面 OpenGL 2.0，而本机 Wayland 的 EGL **只暴露 OpenGL ES**：

```
kwin_scene_opengl: bind OpenGL API failed
kwin_scene_opengl: Creating the OpenGL rendering failed: Could not initialize egl
```

失败后 KWin 会退回软件渲染（4K 下卡成 PPT）。强制 GLES 后正常：

```bash
# ~/.config/plasma-workspace/env/kwin-gles.sh
export KWIN_COMPOSE=O2ES
```

实测拿到 `Mali-G720-Immortalis / OpenGL ES 3.2`，嵌套跑 kwin+plasmashell 时
`Aborting shell load` 出现 **0 次**。

**改回 GNOME**：~~登录界面右下角齿轮选「GNOME」~~ —— **2026-11-06 起此路已断**，
GNOME 应用已卸载、`gnome*.desktop` 已改名 `.disabled`，登录框里不再有 GNOME 选项。
现在只能选 `Plasma (Wayland)` / `Plasma (X11)`。原始会话配置备份仍在
`/root/radxa-accountsservice.bak`，但恢复它也不会让 GNOME 会话重新出现。

---

## 4. 默认浏览器改为 Firefox ESR

原默认是 Chromium。系统里 `firefox-esr` 140 已装。

```bash
xdg-mime default firefox-esr.desktop text/html x-scheme-handler/http x-scheme-handler/https
xdg-settings set default-web-browser firefox-esr.desktop
kwriteconfig5 --file kdeglobals --group General --key BrowserApplication firefox-esr.desktop
```

GNOME 和 KDE 两边都生效。

---

## 5. 桌面启动器：DSH Web

| 文件 | 作用 |
|---|---|
| `~/Desktop/DSH-Web.desktop` | 图标，`Exec=konsole --hold -e ~/.local/bin/dsh-web.sh` |
| `~/.local/bin/dsh-web.sh` | 加载 nvm → cd 工作区 → `npx --yes @deepseek-ai/dsh web` |

要点：

- `npx` 只在 nvm 里，而 `~/.bashrc` 对**非交互 shell 直接 return**，所以脚本里显式
  `. $NVM_DIR/nvm.sh`，否则双击必报 `npx: command not found`（`bash -lc 'which npx'` 也查不到）
- `--yes` 避免 npx 首次卡在 `Ok to proceed? (y)`
- `konsole --hold` 让窗口在退出后保留，能看到报错
- 关掉终端窗口 = 停掉服务；默认端口 3080，冲突时加 `--port`

验证：`dsh-web.sh --port 3081 --no-open` 起服务成功（HTTP 401 = 需要 token，正常）。

---

## 6. NVIDIA TITAN V 驱动（只做计算）

### 硬件

- 独显 `0000:c1:00.0` TITAN V，PCIe Gen3 **x8**（x16 槽降速），12 GB
- 核显 linlondp + Mali-G720，显示接 DP（`card1-DP-2`）
- 内核 6.6.89-6-sky1，headers 齐全，dkms 3.2.2

### 安装命令（5 个开关是关键）

```bash
sudo sh NVIDIA-Linux-aarch64-580.196.07.run \
  --silent --dkms \
  --no-drm --no-opengl-files --no-x-check \
  --no-distro-scripts --no-rebuild-initramfs --skip-module-load
```

| 开关 | 作用（省的后果） |
|---|---|
| `--no-drm` | 不编译 nvidia-drm → 不出现第二个 DRM 卡，合成器无法切走显示 |
| `--no-opengl-files` | 不动 libGL/libEGL/libGLX → **Mali/zink 图形栈一个字节不改** |
| `--no-rebuild-initramfs` + `--no-distro-scripts` | 不重建 initrd、不跑发行版钩子 → 引导文件不变 |
| `--skip-module-load` | 装完不自动加载，先手动验证 |
| `--dkms` | 内核升级自动重编 |

### 上次「装完开不了机」的原因（已规避）

1. 默认装 **nvidia-drm** → 多一个 DRM 卡，合成器有机会把显示挪到独显
2. 默认**覆盖 glvnd 的 EGL/GLX** → ARM 上系统 libEGL 被换掉，mutter/KWin 初始化 EGL 失败
   → 系统其实起来了，但没有图形
3. 默认**重建 initramfs** → nvidia 进 initrd，更早加载，出错更难救
4. 镜像自带 `/usr/bin/graphics-switch.sh`（`graphics-switch.service`，`Before=gdm.service`）：
   开机时若**没检测到核显上有显示器**、而 lspci 看到 NVIDIA，就 `disable_cix_driver` 并把 GDM 切成
   **Xorg-only** → 黑屏

针对第 4 条加了保险：`/usr/local/bin/keep-cix-graphics.sh` + `keep-cix-graphics.service`
（`After=graphics-switch.service`、`Before=gdm.service`），强制拨回「核显 + Wayland」。

### 模块加载策略

- `/etc/modprobe.d/zz-nvidia-noauto.conf`：`blacklist nvidia*` → **开机不自动加载**，
  手动 `modprobe nvidia` 不受影响
- `/etc/systemd/system/nvidia-compute.service`（`After=multi-user.target`）：桌面起来之后才
  `modprobe nvidia / nvidia-uvm`，加载慢也拖不累启动

### 实测

```
$ nvidia-smi
NVIDIA TITAN V | 580.196.07 | CUDA Version 13.0 | 12288MiB | 42C | 35W/250W
```

`glxinfo` 仍是 `zink Vulkan 1.4 (Mali-G720)`，`/dev/dri` 没多出 NVIDIA 的卡。

内核日志里这两行**无害**（仅说明 CIX P1 不在 NVIDIA ARM64 认证列表）：
`NVRM: CPUID: unknown implementer/part 0x41/0xd81` / `has not been qualified on this CPU`

### 恢复手段

- SSH 已启用（`systemctl enable --now ssh`）
- TTY：`Ctrl+Alt+F3`
- 一键卸载：`sudo /root/nvidia-rollback.sh`

---

## 7. GPT-SoVITS 语音合成环境

### 素材

- 程序：`/home/radxa/刻鱼鱼/GPT-SoVITS-engine/GPT-SoVITS-v2pro-20261006`（2026-11-06 迁移过来，原 `~/GPT-SoVITS-v5-20261005` 已删）
- 带 `runtime/` 是 **Windows 打包版**（python.exe/.pyd），Linux 下不能用，另建 venv
- 预训练：`s1v3.ckpt`、`v2Pro/s2Gv2ProPlus.pth`、BERT-large、HuBERT
- 自训练权重：`GPT_weights_v5dev/keqing-e*.ckpt`、`SoVITS_weights_v5dev/keqing_e*.pth`
- 参考音频：`tools/asr/models/speech_paraformer-.../example/asr_example.wav`（5.5 s，16 kHz）

### 环境

```bash
python3 -m venv /home/radxa/刻鱼鱼/GPT-SoVITS-engine/venv
./venv/bin/pip install -i https://pypi.tuna.tsinghua.edu.cn/simple \
  torch==2.6.0 torchaudio==2.6.0 numpy==1.26.4 scipy librosa==0.10.2 numba \
  transformers sentencepiece pyyaml tqdm psutil chardet "peft<0.18.0" \
  "pytorch-lightning>=2.4" "torchmetrics<=1.5" einops x_transformers rotary_embedding_torch \
  cn2an pypinyin jieba jieba_fast opencc wordsegment split-lang "fast-langdetect>=0.3.1" \
  g2p_en onnxruntime ffmpeg-python modelscope av matplotlib funasr
```

> 这一步装的是 **CPU 版 torch**，能先跑通流程；
> 后面 §8 会用自编译的 CUDA 版把 venv 里的 torch 替换掉（版本号同为 2.6.0，torchaudio 不用动）。

### 坑 4：transformers 5.x 不兼容

默认装到 `transformers 5.22`，要降级：

```bash
./venv/bin/pip install -i https://mirrors.tuna.tsinghua.edu.cn/simple "transformers>=4.51,<5" "tokenizers<0.22"
# → 4.55.4
```

### 坑 5：86 个源文件权限是 0222（不可读）

Windows 解压带过来的属性问题，`python` 直接 `Permission denied`：

```bash
find . -type f ! -perm -u+r -exec chmod u+r {} +
```

### 坑 6：`run()` 是生成器，不是普通函数

`TTS.run()` 内部 `yield`，必须迭代取最后一次：

```python
for sr, audio in tts.run(inputs):
    pass
# 或 sr, audio = list(tts.run(inputs))[-1]
```

### 参考音频的内容

用 funasr 的 paraformer 离线识别（模型在 `tools/asr/models/` 里）：

```
ASR: ['欢迎大家来体验达摩院推出的语音识别模型']
```

这句就是 `--prompt-text`。**prompt_text 必须和参考音频内容一致**，否则语速/停顿会乱，甚至停不下来。

### 坑 7：第一句太短会糊

「**晚上好呀。**现在是凌晨两点多……」三个不同 seed 生成，开头都被 ASR 识别成「**晚声讨厌**」。
去掉这个 3 字短句后完全正常——零样本推理对极短的首句很敏感（语义 token 太少，GPT 阶段跑偏，
还会带歪整段语气）。**经验：第一句别短于 8 个字，最好带完整主谓结构。**

---

## 8. CUDA 12.6 + 自编译 PyTorch（sm_70）

### 为什么要自己编

官方 aarch64 CUDA 轮子的 arch list：

| 版本 | arch list |
|---|---|
| `torch 2.6.0+cu126` (aarch64) | `sm_50, sm_80, sm_86, sm_89, sm_90, sm_90a` |
| `torch 2.9.1+cu128` (aarch64) | `sm_80, sm_90, sm_100, sm_120` |

**都没有 Volta 的 sm_70**。装上去 `torch.cuda.is_available()` 是 `True`（能识别卡），
但一跑 kernel 就 `CUDA error: no kernel image is available for execution on the device`。
强制 PTX JIT 也没用——`libtorch_cuda.so` 里 `compute_70` 出现 **0 次**。

cu118/cu121/cu124 的 aarch64 更是只有 CPU 轮子。结论：必须源码编译。

### CUDA 12.6 toolkit

```bash
# 用 NVIDIA 中国 CDN，实测 32 MB/s（.com 只有 2 MB/s）
curl -sSL -o cuda_12.6.3_sbsa.run \
  https://developer.download.nvidia.cn/compute/cuda/12.6.3/local_installers/cuda_12.6.3_560.35.05_linux_sbsa.run
# 3.76 GB，md5 = e1d1635339f41e46e2c45615f10520e0
sudo sh cuda_12.6.3_sbsa.run --silent --toolkit --toolkitpath=/usr/local/cuda-12.6 \
  --override --no-opengl-libs --no-man-page --no-drm
```

**坑 8**：.cn CDN 会中途断流（下到 3.28 GB 停住），`wget -c` 续传卡死不前进，
换 `curl -C -` 一次补齐。**坑 9**：runfile 在非真实终端里跑会自动
`konsole --xwin` 再执行一遍，桌面会弹终端窗口；想避免套一层 `script -qec "..."`。

### 编译 PyTorch 2.6.0

```bash
git clone --depth 1 --branch v2.6.0 --recurse-submodules --shallow-submodules \
  https://github.com/pytorch/pytorch.git     # gitee 镜像只有主仓库，submodule 还得走 GitHub

export CUDA_HOME=/usr/local/cuda-12.6
export TORCH_CUDA_ARCH_LIST="7.0"     # 只编 Volta，省 2/3 时间
export USE_CUDA=1 USE_CUDNN=0 USE_NCCL=0 USE_KINETO=0 BUILD_TESTING=0
export MAX_JOBS=8                     # 15G 内存下 12 会 OOM
python setup.py bdist_wheel --dist-dir /var/tmp/torch-wheel
```

结果：**88 分钟**（01:15:24 → 02:43:34），0 错误，
`torch-2.6.0-cp311-cp311-linux_aarch64.whl` 187 MB（`libtorch_cuda.so` 只有 177 MB，
因为单架构 + 无 cuDNN/NCCL）。

验证：`torch.cuda.get_arch_list() == ['sm_70']`，3000×3000 matmul **0.063 s**。

### 坑 10：`libnvrtc.so.12` 找不到

`RuntimeError: Error in dlopen for library libnvrtc.so.12` —— 自编译 wheel 不带 CUDA 运行库：

```bash
echo "/usr/local/cuda-12.6/lib64" | sudo tee /etc/ld.so.conf.d/cuda-12-6.conf
sudo ldconfig
```

加之前确认过 CUDA 的 lib64 里**没有** `libGL/libEGL/libGBM/libvulkan`，不会影响 Mali 桌面
（加完后 `glxinfo` 依然是 `zink Vulkan (Mali-G720)`）。

---

## 9. GPU 推理实测

同一段文本（v2ProPlus，32 kHz，`--steps 32`）：

| 设备 | 模型加载 | 推理 | 总耗时 |
|---|---|---|---|
| **TITAN V (fp16)** | 3.8 s | **6.4 ~ 7.4 s** | ~10 s |
| CPU（12 核） | 3 s | **130.3 s** | ~133 s |

**≈ 17~20 倍加速**。显存占用极低（模型小，`nvidia-smi` 基本 0 MiB）。

用法：

```bash
cd /home/radxa/刻鱼鱼/GPT-SoVITS-engine
./venv/bin/python tts_test.py --device cuda --half \
  --text "要合成的文字" \
  --prompt-text "欢迎大家来体验达摩院推出的语音识别模型" \
  --out 输出.wav
```

> ⚠️ **不要 `pip install -U torch`**，一升级就被官方轮子覆盖回 CPU 版。
> 重装自编译版：`pip install --no-deps --force-reinstall /var/tmp/torch-wheel/torch-2.6.0-*.whl`

---

## 10. 禁止自动熄屏 / 休眠

`powerdevilrc` 里的 `TurnOffDisplayWhenIdle=false` 写了但**没真正止住熄屏**
（Plasma 5.27 的 DPMS 定时器不完全跟随该配置项）。最终用「主动持锁」解决：

| 层 | 手段 |
|---|---|
| 抑制锁（核心） | `caffeine.service`（systemd user）持有 `ScreenSaver.Inhibit` + `PowerManagement.Inhibit` + powerdevil `PolicyAgent.AddInhibition(15)` |
| 空闲重置 | 每 60 秒调一次 `SimulateUserActivity()` |
| 配置 | `powerdevilrc` 不降亮度/不关屏/不挂起；`kscreenlockerrc` `Timeout=0`、`Autolock=false` |
| 系统层 | `sleep` / `suspend` / `hibernate` / `hybrid-sleep` 四个 target 全部 mask |

校验：

```bash
qdbus org.kde.Solid.PowerManagement /org/kde/Solid/PowerManagement/PolicyAgent \
  org.kde.Solid.PowerManagement.PolicyAgent.HasInhibition 2    # → true（2=降亮度，4=关屏）
```

停用：`systemctl --user disable --now caffeine.service`
撤销休眠屏蔽：`sudo systemctl unmask sleep.target suspend.target hibernate.target hybrid-sleep.target`

---

## 11. 音频播放

系统音频栈本来就是好的：**PipeWire 0.3.65 + WirePlumber**，
声卡 `card0 HDA ALC256 Analog` / `card1 cixsky1 I2S`，
默认 sink `alsa_output.platform-CIXH6020_00.HiFi__hw_HDA__sink`（Headphone + Speaker，41%，未静音）。

**缺的只是播放器**——原来只有 `ffplay` 和 `totem`（GNOME Videos，缺解码插件），双击 wav 没反应。

```bash
sudo apt install -y --no-install-recommends elisa mpv pulseaudio-utils
xdg-mime default org.kde.elisa.desktop audio/x-wav audio/mpeg audio/flac audio/ogg
```

验证：mpv 播放 6 秒，`pactl list short sink-inputs` 看到
`183 47 182 PipeWire s16le 1ch 32000Hz`，Mute: no → 通路正常。

切输出设备：`pactl list short sinks` 找名字 → `pactl set-default-sink <名字>`。

---

## 12. 桌面语音样张

`~/Desktop/` 下三个文件（双击用 Elisa 播放）：

| 文件 | 时长 | 内容 |
|---|---|---|
| `语音合成_长段落.wav` | 16.1 s | "现在是凌晨两点多，窗外很安静……效果怎么样？" |
| `语音合成_显卡.wav` | 6.5 s | "你好，这段语音是用独立显卡实时合成的，效果还不错吧？" |
| `语音合成_CPU对照.wav` | 9.1 s | 同一句的 CPU 合成版，用于对比语速/停顿 |

全部用 ASR 回读校验过，逐字吻合。

---

## 13. 速查表

### 关键路径

| 路径 | 内容 |
|---|---|
| `/home/radxa/刻鱼鱼/GPT-SoVITS-engine/venv` | TTS 的 Python 环境（含自编译 torch） |
| `/home/radxa/刻鱼鱼/GPT-SoVITS-engine/tts_test.py` | 合成脚本（`--device cuda --half`） |
| `/home/radxa/刻鱼鱼/GPT-SoVITS-engine/使用说明.md` | 参数与排错（若存在） |
| `/var/tmp/torch-wheel/torch-2.6.0-*.whl` | 自编译 wheel |
| `/usr/local/cuda-12.6` | CUDA 12.6.85 toolkit |
| `/root/nvidia-rollback.sh` | 一键卸载 NVIDIA 驱动 |
| `/root/apt-sources-backup-20261101-231900/` | 原始 apt 源 |
| `/root/radxa-accountsservice.bak` | 原始会话配置 |

### 常用服务

```bash
systemctl --user status fcitx5    caffeine
systemctl status nvidia-compute   keep-cix-graphics   ssh
```

### 关键校验命令

```bash
nvidia-smi -L                          # TITAN V 在不在
glxinfo -B | grep Device               # 应仍是 zink Vulkan (Mali-G720)
torch.cuda.get_arch_list()             # 应含 sm_70
qdbus ... PolicyAgent.HasInhibition 4  # 熄屏抑制是否生效
```

### 已知限制

- TITAN V 是 **Volta (sm_70)**，**CUDA 13 起不支持 Volta**，只能用 CUDA 12.x 工具链
  （PyTorch 用 cu121/cu126；`nvidia-smi` 显示的 "CUDA 13.0" 只是驱动上限）
- KWin 必须 `KWIN_COMPOSE=O2ES`，否则退回软件渲染
- Chromium/Electron 系在 Wayland 下可能打不出中文（GNOME 43 的 Mutter 缺 `input-method-v2`）
