# Waydroid on Radxa Orion O6 — 交接文档 v10（最终版）

- **版本**：v10，2026-11-03 03:35
- **状态**：功能、性能、编译机交接均已完成；本文是最终交接版
- **替代**：v1–v9（历史细节保留在旧文件里）
- **目标读者**：接手 Orion O6 的人，或下一台编译机上的 agent

---

## 0. 一句话现状

> **Waydroid 已经可用**：Android 13 窗口 `Waydroid|1280x720` 在 KWin 中可见、可交互，
> SurfaceFlinger 跑在 **Mali-G720** 上，HWC→KWin 是 **零拷贝 Mali dmabuf**，
> `stride=5120`，无 `importing dmabufs failed`。
>
> 编译机最终包已经交回，包内 `.so` 与 Orion 已装版本 SHA256 完全一致。

---

## 1. 机器与环境

| | Orion O6（目标机） | 编译机 |
|---|---|---|
| 硬件 | CIX P1，12 核 A720/A520，Mali-G720，15 GB RAM，238 GB NVMe | AMD EPYC 7B13，128 线程，83 GB RAM |
| 系统 | Debian 12 bookworm arm64 | Ubuntu x86_64 |
| 桌面 | KDE Plasma 5.27 Wayland（KWin） | — |
| GPU 设备 | `/dev/mali0`（kbase，无 DRM render node）；`/dev/dri/renderD128..132` 是 linlondp | — |
| AOSP | — | `android-13.0.0_r83`，103 GB |

关键事实：

- 内核 `6.6.89-6-sky1`
- `CONFIG_PSI_DEFAULT_DISABLED=y` → 真 lmkd 起不来，使用 overlay 里的 lmkd stub
- 没有 `/dev/host_binder`（不影响窗口；HWC 直接连宿主 Wayland）
- Waydroid 1.6.3；Android 13 / LineageOS 20
- system 镜像 `20260927 GAPPS arm64_only`
- vendor 镜像 `20261022 MAINLINE arm64_only`
- 旧 vendor 备份：`/home/radxa/vendor-20260927.img`

---

## 2. 已验证的最终状态

| 项 | 结果 |
|---|---|
| Android 启动 | `sys.boot_completed=1` |
| gralloc | `ro.hardware.gralloc=minigbm_gbm_mesa` |
| EGL / Vulkan | `mali` / `mali` |
| GPU 渲染 | `GLES: ARM, Mali-GPU, OpenGL ES 3.2 v1.r49p0-00eac0...` |
| HWC | `[wy-exp] use_cix_arm=1`；`[wy-arm] ... stride=5120 ...` |
| dmabuf | 无 `importing the supplied dmabufs failed` |
| 窗口 | `WAYDROID_WINDOW=Waydroid|1280x720`（KWin，未最小化） |
| 开关 | 全关（`knob.sh show` 输出“无”） |
| adb | `192.168.240.112:5555 device`（需手动开 adbd，见 §4） |
| screencap | 约 **332 ms**，PNG 1280×720，360 KB |
| Waydroid 重启恢复 | stop → restart container → session start → `show-full-ui`，窗口恢复 |
| 音频 HAL | `init.svc.vendor.audio-hal=running`；AudioFlinger 加载 r_submix / USB |
| 输入法 | `com.android.inputmethod.latin/.LatinIME` 已绑定 |
| 剪贴板服务 | `clipboard: [android.content.IClipboard]` 已注册 |

---

## 3. 最终产物包

### 3.1 HWC

`out-waydroid-hwc-arm-stride.tar.gz`（228,977 B）

- `files/vendor/lib64/hw/hwcomposer.waydroid.so`
  - **489,992 B**
  - SHA256 `27356baab5758eaddcdce678eaa9c1916f6a87933cd5b1b97ba8b04aaf2d05b5`
  - 与 Orion 已装版本**完全一致**
- `BUILD-INFO.txt`：
  - AOSP `android-13.0.0_r83`
  - upstream HWC `a575cfc1...`
  - 本机快照 `b8aab8f2...`，tag `wy-arm-stride-20261103`
  - CIX gralloc `a8fe1d9`
  - clang 14.0.6，aarch64-linux-android33
  - 干净重建验证通过
- `source/patches_final.py`：一条命令复现（幂等）
- `BUILD-QUICKSTART.md`、`MANIFEST.sha256`

### 3.2 Mali GPU

`out-waydroid-mali.tar.gz`（21,326,837 B）

- HIDL 4.0 allocator/mapper + Radxa Android 14 Mali 用户态 + gralloc XML
- `MANIFEST.sha256` 18 项全 OK
- `BUILD-INFO.txt` 记录源码/工具链

> 以包内 `MANIFEST.sha256` 为准；tarball 自身 SHA256 会因打包时间变化。

---

## 4. 快速启动 / 恢复

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0
```

### 4.1 正常启动

```bash
waydroid session start &
waydroid show-full-ui
```

期望：KWin 出现 `Waydroid|1280x720`。

### 4.2 容器 FROZEN / 重启后

```bash
waydroid session stop
sudo systemctl restart waydroid-container
waydroid session start &
waydroid show-full-ui
```

### 4.3 adb（当前默认未自动开）

```bash
sudo waydroid shell -- sh -c \
  'setprop service.adb.tcp.port 5555; stop adbd; start adbd'
adb connect 192.168.240.112:5555
adb devices
```

### 4.4 桌面 plasmashell 起不来

当前修复（已写入 systemd drop-in）：

```ini
# ~/.config/systemd/user/plasma-plasmashell.service.d/override.conf
[Service]
Environment=QT_OPENGL=software
Environment=QT_QUICK_BACKEND=software
Environment=WAYLAND_DISPLAY=wayland-0
```

```bash
systemctl --user set-environment WAYLAND_DISPLAY=wayland-0
systemctl --user daemon-reload
systemctl --user reset-failed plasma-plasmashell.service
systemctl --user start plasma-plasmashell.service
```

---

## 5. 已知限制 / 保底方案

| 项 | 说明 |
|---|---|
| 整机重启 | **未做完整 reboot 验证**；只验证了 Waydroid session/container 重启恢复。重启后按 §4.1/4.2 手动起 session 即可。 |
| 音频播放 | HAL 已 running、r_submix 已加载，但镜像里没有音乐播放器，**未做实际出声验证**；需装 APK 或 `am start` 播放器后测。 |
| 剪贴板 | 服务已注册，但无 host `wl-copy`/Android `cmd clipboard` 工具，**未做端到端验证**。 |
| 输入法 | LatinIME 已绑定；窗口内点击输入框才会 `mInputShown=true`。 |
| `wy_force_shm=1` | 保底：dmabuf 出问题时强制 CPU 拷贝，窗口仍可用但帧率下降。 |
| `wy_gralloc_gbm=1` | 只是对照实验，**不是修法**，会退回 import 失败。 |
| 重装 `out-waydroid-mali` | 会把 `gpu.xml/dpu.xml` 的 AFBC 删除覆盖回去，需要重新删 `AFBC_` 行。 |
| `waydroid init -f` | 会重置配置/镜像/overlay，**不要执行**。 |
| udev | 重启可能把 `/dev/dma_heap/*` 权限重置；重跑 `out-waydroid-mali/install.sh`（幂等）。 |
| adb | 重启后需要按 §4.3 手动开 adbd。 |

---

## 6. 编译机交接（已完成）

- 源码 tag：`wy-arm-stride-20261103`
- 最终补丁：`patches_final.py`（exp + ARM handle + stride）
- 干净重建 SHA256 与已装版本一致
- `BUILD-INFO.txt` / `BUILD-QUICKSTART.md` 齐全
- 最终包在 U 盘 / handover 目录
- 上游 PR 可选，不影响交付

详细构建记录见 `out-waydroid-hwc-arm-stride/BUILD-INFO.txt`。

---

## 7. 文件位置

### Orion

| 路径 | 说明 |
|---|---|
| `/var/lib/waydroid/overlay/vendor/lib64/hw/hwcomposer.waydroid.so` | 当前 HWC（SHA256 `27356baa...`） |
| `/var/lib/waydroid/backup-hwc-*/` | HWC 原版备份 |
| `/home/radxa/.local/share/waydroid/data/waydroid_hwc_wayland.log` | libwayland 错误日志 |
| `/home/radxa/Desktop/Waydroid-交接文档-v10.md` | 本文 |
| `/home/radxa/Desktop/Waydroid-handover/` | 产物包 + 配置备份 |

### U 盘

| 文件 | 说明 |
|---|---|
| `Waydroid-交接文档.md` / `-v10.md` | 本文 |
| `out-waydroid-hwc-arm-stride.tar.gz` | HWC 最终包 |
| `out-waydroid-mali.tar.gz` | GPU 最终包 |
| `Waydroid-编译机-交接清单.md` | 编译机一页清单 |

### 编译机

```
/run/media/yjsp/西数sn550/android编译/
├── aosp13/
├── aenv.sh
└── out-waydroid-hwc-arm-stride/   # 含 BUILD-INFO / patches_final.py
```

---

## 8. 风险与禁忌

- 不要 `waydroid init -f`。
- 不要手改 `vendor.img`；所有改动走 overlay。
- 改 prop / LXC 前备份 `waydroid_base.prop`、`lxc/waydroid/config*`。
- HWC 包是重新编的；若与 vendor 20261022 源码版本不一致，出问题用 `uninstall.sh` 回滚。
- `sudo` 密码在历史会话出现过，交接时建议改。

---

## 9. 可选后续

1. 整机重启验证（桌面 + Waydroid 自动/手动恢复）
2. 装一个播放器 APK 做音频实际出声测试
3. 装 `wl-clipboard` + 文本应用做剪贴板端到端
4. 视频/游戏帧率测试
5. 给 Waydroid 上游提 issue/PR（CIX ARM handle + `byte_stride`）
6. Android 14 / AIDL V2 版本（未来路线）

---

## 10. 本轮测试记录（2026-11-03 03:2x）

```text
sys.boot_completed = 1
GLES = ARM, Mali-GPU, OpenGL ES 3.2 v1.r49p0-00eac0...
[wy-arm] create_buffer: fd=31 1280x720 stride=5120 req_format=0x1 offset=0 byte_stride=5120
wayland-hwc: （无 importing dmabufs failed）
KWin: Waydroid|1280x720
adb devices: 192.168.240.112:5555 device
screencap: 332 ms, 1280x720 PNG, 360 KB
Waydroid restart: 窗口恢复成功
AudioFlinger: systemReady；audio-hal running
IME: com.android.inputmethod.latin/.LatinIME
Clipboard service: android.content.IClipboard
```

**结论：驱动/窗口/性能/编译机交接均完成；剩余为使用层可选验证。**
