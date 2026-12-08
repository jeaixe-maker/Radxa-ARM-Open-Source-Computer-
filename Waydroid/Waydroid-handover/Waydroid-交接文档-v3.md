# Waydroid on Radxa Orion O6 — 交接文档 v3.1

- **版本**：v3.1，2026-11-03 02:30
- **替代**：`Waydroid-交接文档-v2.md`（构建机摘要）和 `Waydroid-交接文档.md`（v1 历史记录，仍保留）
- **本文新增**：HWC 调试版在 Orion 上的实测结论 —— 窗口问题已从“属性嫌疑”收敛到
  “HWC 建出真窗口后 KWin 以 Wayland protocol error 断开”
- **目标读者**：接手这台 Orion O6 的人，或下一台构建机上的 agent

---

## 0. 一句话现状

> **Android 13 在 Waydroid 里已经跑在 Mali-G720 上**（SurfaceFlinger GLES = ARM Mali-GPU），
> **但仍然没有宿主窗口**。HWC 已经能进入 full-ui 模式、创建真正的 `xdg_toplevel("Waydroid")`
> （`calibrating=0`），随后 KWin 以 `protocol error: interface ?, object id 0, code 7`
> 断开 Wayland 连接 —— 问题在 HWC↔KWin 这一跳，不在安装、gralloc 或 EGL。

---

## 1. 机器与环境

| | Orion O6（目标机） | 构建机（另一台） |
|---|---|---|
| 硬件 | CIX P1，12 核 Cortex-A720/A520，Mali-G720，15 GB RAM，238 GB NVMe | AMD EPYC 7B13，128 线程，83 GB RAM |
| 系统 | Debian 12 bookworm arm64 | Ubuntu x86_64 |
| 桌面 | KDE Plasma 5.27 Wayland（KWin，`KWIN_COMPOSE=O2ES`） | — |
| 关键设备 | `/dev/mali0`（kbase，无 DRM render node）；`/dev/dri/renderD128..132` 是 linlondp | — |
| AOSP | — | AOSP 13 `android-13.0.0_r83`，103 GB，`/run/media/yjsp/西数sn550/android编译/aosp13` |

内核事实（决定所有方案）：

- `6.6.89-6-sky1`
- `CONFIG_PSI_DEFAULT_DISABLED=y`，没有 `/proc/pressure` → 真 lmkd 起不来
- 没有 `/dev/host_binder`
- Mali 只有 misc 设备 `/dev/mali0`，没有 DRM render node

软件：

- Waydroid **1.6.3**（最新 release）
- Android 13 / LineageOS 20
- system 镜像 `20260927 GAPPS arm64_only`
- vendor 镜像 **`20261022 MAINLINE arm64_only`**（`vendor.img` 235,610,112 B）
- 旧 vendor 备份：`/home/radxa/vendor-20260927.img`

---

## 2. 已验证基线（别再怀疑）

| 层 | 验证命令 | 当前结果 |
|---|---|---|
| 容器 | `waydroid status` | `Session: RUNNING`；可能 `Container: FROZEN`，见 §9 |
| Android 启动 | `sudo waydroid shell -- getprop sys.boot_completed` | `1` |
| gralloc 通道 | `getprop ro.hardware.gralloc` | `minigbm_gbm_mesa` |
| EGL / Vulkan | `getprop ro.hardware.egl` / `ro.hardware.vulkan` | `mali` / `mali` |
| GPU 渲染 | `dumpsys SurfaceFlinger \| grep GLES` | `GLES: ARM, Mali-GPU, OpenGL ES 3.2 v1.r49p0-00eac0.8c132d3fd50a1a12fb7d1153b74ffb32` |
| gralloc 分配 | `logcat \| grep mali_gralloc` | `RGBA_8888 + UNORM`（AFBC 已在 XML 里关掉） |
| HAL 注册 | `lshal \| grep graphics` | `allocator@4.0`、`mapper@4.0`，allocator `-arm` 实现已加载 |
| display/window HAL | `lshal \| grep waydroid` | `display@1.0/1.1`、`window@1.0/1.1` 均为 `Y`（composer 注册） |
| 宿主窗口 | KWin `workspace.clientList()` | **没有 Waydroid** |
| adb | `adb devices` | 目前为空，先用 `sudo waydroid shell` |

**结论：内核 → gralloc → HIDL HAL → EGL/Mali 这条链全部通了。卡点只在 HWC→KWin 最后一跳。**

---

## 3. 已安装的两个产物包

### 3.1 `out-waydroid-mali.tar.gz`（21 MB，已安装）

把 CIX 开源 gralloc 编成 Android 13 的 **HIDL 4.0 HAL**，再配 Radxa Android 14 的 Mali 用户态。

| 装到 Waydroid `/vendor/` | 来源 |
|---|---|
| `bin/hw/android.hardware.graphics.allocator@4.0-service.minigbm_gbm_mesa` | 构建机编的（覆盖 Waydroid Mesa 版） |
| `lib64/hw/android.hardware.graphics.allocator@4.0-impl-arm.so` | 构建机编的 |
| `lib64/hw/android.hardware.graphics.mapper@4.0-impl.minigbm_gbm_mesa.so` | 构建机编的（故意用这个文件名，抢占 passthrough 加载顺序） |
| `lib64/arm.graphics-V5-ndk.so` | 构建机编的 |
| `lib64/egl/libGLES_mali.so`、`lib64/hw/vulkan.mali.so` | Radxa A14 `vendor_a` |
| `lib64/arm.mali.platform-V2-ndk.so`、`allocator-V2-ndk.so`、`common-V5-ndk.so` | Radxa A14 `vendor_a` |
| `etc/gralloc/{gpu,dpu,vpu}.xml` | Radxa A14 `vendor_a`（**AFBC 行已手工删除**，强制 linear） |

它还会：

- 改 `waydroid_base.prop`：`ro.hardware.gralloc=minigbm_gbm_mesa`、`ro.hardware.egl=mali`、
  `ro.hardware.vulkan=mali`、`ro.opengles.version=196610` + 56 条 `ro.vendor.arm.*`
- 改 `config_nodes`：绑 `/dev/mali0`、`/dev/dma_heap`
- chmod `/dev/mali0`、`/dev/dma_heap/*` 为 0666

### 3.2 `out-waydroid-hwc-debug.tar.gz`（211 KB，已安装）

构建机从源码重编的 `hwcomposer.waydroid.so`：

- vendor 原版：485,848 B
- 调试版：**485,888 B**，MD5 `9670935f340c51a9eac3eac5c546d7e3`
- 只加 `[wy-debug]` 日志，不改逻辑
- 已装到 `/var/lib/waydroid/overlay/vendor/lib64/hw/hwcomposer.waydroid.so`
- 原版备份：`/var/lib/waydroid/backup-hwc-20261103-021315/hwcomposer.waydroid.so`

日志 tag 是 `hwcomposer`，前缀 `[wy-debug]`：

```
[wy-debug] hwc_open: active_apps=...
[wy-debug] hwc_open: background_start=...
[wy-debug] hwc_open: multi_windows=...
[wy-debug] hwc_open: use_subsurface=...
[wy-debug] hwc_open: no_background_subsurface=...
[wy-debug] hwc_open: should_compose=...
[wy-debug] select_mode: active_apps=... layers=...
[wy-debug] window::create appID=... taskID=... calibrating=...
[wy-debug] window::~window appID=... taskID=...
[wy-debug] clear_open_windows: 正在销毁 N 个窗口
```

回滚：

```bash
cd /home/radxa/Desktop/Waydroid-handover
tar -xzf out-waydroid-hwc-debug.tar.gz
cd out-waydroid-hwc-debug
sudo ./uninstall.sh
```

### 3.3 当前 overlay / 配置

```ini
# /var/lib/waydroid/waydroid_base.prop
ro.adb.secure=0
ro.debuggable=0
ro.hardware.gralloc=minigbm_gbm_mesa
ro.hardware.egl=mali
ro.hardware.vulkan=mali
ro.opengles.version=196610
ro.hardware.camera=v4l2
waydroid.updater.disabled=true
ro.vndk.lite=true
debug.sf.nobootanimation=1
+ 56 条 ro.vendor.arm.*
```

```ini
# /var/lib/waydroid/lxc/waydroid/config_nodes
lxc.mount.entry = /dev/dri dev/dri none bind,create=dir,optional 0 0
lxc.mount.entry = /run/user/1000 run/user/1000 none bind,create=dir,optional 0 0
lxc.mount.entry = /dev/mali0 dev/mali0 none bind,create=file,optional 0 0
lxc.mount.entry = /dev/dma_heap dev/dma_heap none bind,create=dir,optional 0 0
```

overlay：

- `system/bin/lmkd` + `system/etc/init/lmkd.rc`：绕过 PSI 的静态 lmkd stub
- `vendor/...`：3.1 的 graphics HAL + Mali 库 + 3.2 的 HWC 调试版
- `vendor/etc/init/zz-wayland-env.rc`：给所有 vendor 服务 export
  `WAYLAND_DISPLAY=/run/xdg/wayland-0`、`XDG_RUNTIME_DIR=/run/xdg`
- `vendor/etc/init/android.hardware.graphics.composer@2.1-service.rc`：同一组 env
- `vendor/etc/gralloc/gpu.xml`、`dpu.xml`：AFBC 行已删（linear）

> 注意：重装 `out-waydroid-mali` 会把带 AFBC 的 XML 覆盖回来；
> 要保留 linear，装完需要重新删 `AFBC_` 行。

---

## 4. 窗口问题：最新结论（v3 的核心）

### 4.1 v2 的假设

v2 文档怀疑 `waydroid.active_apps` 不是 `Waydroid`，HWC 停在 closed 模式，
所以创建的是“初始化校准窗口”，销毁是设计行为。

### 4.2 实测结果：属性没问题，是真窗口被 KWin 断开

在 Orion 上安装 HWC 调试版后，`waydroid show-full-ui` 能正常把属性设成 `Waydroid`，
HWC 日志：

```
[wy-debug] hwc_open: active_apps=Waydroid
[wy-debug] hwc_open: background_start=true
[wy-debug] hwc_open: multi_windows=0
[wy-debug] hwc_open: use_subsurface=false
[wy-debug] hwc_open: no_background_subsurface=false
[wy-debug] select_mode: active_apps=Waydroid ... layers=2
[wy-debug] window::create appID=Waydroid taskID=0 calibrating=0
```

紧接着：

```
*** hwc_wayland_thread(): Wayland client was disconnected:
    protocol error: interface ?, object id 0, code 7
```

KWin 侧同时记录：

```
kwin_wayland_wrapper: error in client communication (pid ...)
```

`WAYLAND_DEBUG` 抓到的最后请求序列（校准窗口）是：

```
xdg_toplevel@28.configure(1920, 1080)
xdg_surface@27.configure(12426)
-> ack_configure
-> wp_fractional_scale_manager_v1.get_fractional_scale
-> wl_shm_pool.create_buffer(1x1)
-> wl_surface.attach / wp_viewport.set_destination(1920,1080) / commit
-> wl_display.sync
（然后连接被 KWin 以 code 7 断开）
```

### 4.3 因此

- **不是** `active_apps` 属性 / closed 模式
- **不是**“初始化校准窗口被设计性销毁”
- 是 **HWC 与 KWin 的 Wayland 协议在窗口/缓冲区建立阶段失败**
- 头号嫌疑：
  1. `wp_fractional_scale_v1` / `wp_viewporter` 的组合
  2. KWin 对 Mali dmabuf 的导入（嵌套 sway 已暴露
     `Failed to query number of dmabuf formats`，`wlr_linux_dmabuf_v1 feedback_compile` 断言失败）
  3. HWC 在 `commit` 后发了 KWin 不接受的请求（protocol error 的 `interface ?`、
     `object id 0` 说明错误落在 display 对象上，具体请求没被 libwayland 记录）

---

## 5. 复现 / 诊断命令

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0

# 1) 恢复 FROZEN
waydroid session stop
sudo systemctl restart waydroid-container
waydroid session start &

# 2) 确认基线
waydroid status
sudo waydroid shell -- getprop sys.boot_completed
sudo waydroid shell -- getprop ro.hardware.gralloc
sudo waydroid shell -- dumpsys SurfaceFlinger | grep GLES:

# 3) 触发窗口
waydroid show-full-ui
sudo waydroid shell -- getprop waydroid.active_apps

# 4) HWC 调试日志
sudo waydroid shell -- logcat -d -s hwcomposer | grep wy-debug | tail -40

# 5) KWin 窗口（注意用 clientList，不是 windowList）
cat > /tmp/wins.js <<'EOF'
var ws = workspace.clientList();
print("WINDOWCOUNT=" + ws.length);
for (var i = 0; i < ws.length; i++) print("WINDOW=" + ws[i].caption + " | " + ws[i].resourceClass);
EOF
qdbus org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript /tmp/wins.js
qdbus org.kde.KWin /Scripting org.kde.kwin.Scripting.start
journalctl --user -n 30 --no-pager | grep WINDOW
```

---

## 6. 下一步：构建机上的对照实验

目标：确认 code 7 到底是 **fractional-scale/viewporter** 还是 **dmabuf 导入**。

### 6.1 补丁 A：跳过 fractional-scale / viewporter

在 `aosp13/hardware/waydroid/hwcomposer/wayland-hwc.cpp` 里加一个调试属性，例如：

```cpp
static bool wy_skip_fractional() {
    return property_get_bool("persist.waydroid.wy_skip_fractional", false);
}
```

- registry 里遇到 `wp_fractional_scale_manager_v1` / `wp_viewporter` 时，如果开关为真就**不绑定**
- `window::create()` 里所有 `wp_viewport_*` 调用加 `if (!wy_skip_fractional())`
- 重新编 `hwcomposer.waydroid`

判读：

- 如果 code 7 消失、窗口出现 → 根因就是 fractional-scale/viewporter 组合
- 如果仍然 code 7 → 继续补丁 B

### 6.2 补丁 B：强制 `wl_shm` / 绕开 dmabuf

- 让 HWC 在 `GRALLOC_CROS` 分支不创建 `zwp_linux_buffer_params`，改用 `wl_shm`
- 或强制 `get_gralloc_type()` 返回 `GRALLOC_DEFAULT`，走 ashmem/`android_wlegl`
  （但 KWin 不实现 `android_wlegl`，需要确认）

判读：

- 如果 `wl_shm` 能出窗口 → 根因是宿主导入 Mali dmabuf
- 如果 `wl_shm` 也不行 → 问题在更早的 shell/viewport 协议

### 6.3 构建命令（构建机）

```bash
source /run/media/yjsp/西数sn550/android编译/aenv.sh

# 只重编 HWC
m -j128 hwcomposer.waydroid

# 产物
out/target/product/generic_arm64/vendor/lib64/hw/hwcomposer.waydroid.so
```

把它按 `out-waydroid-hwc-debug` 的方式放进 overlay，重启容器，重复 §5 的日志。

### 6.4 还要验证的

- KWin 自己的 EGL 是否能 import Mali 的 linear dmabuf
  （`wayland-info` 显示 KWin 有 `zwp_linux_dmabuf_v1` v4、`wp_viewporter` v1、
  `wp_fractional_scale_manager_v1` v1；但支持 global 不等于能 import）
- 是否可以把 KWin 换成另一个对 dmabuf 支持更完整的合成器（sway gles2/pixman 已证明不行）
- 是否要给 KWin 打 Mali buffer sharing 补丁（KWin 已暴露 `mali_buffer_sharing` v5，
  但 Waydroid HWC 不使用它）

---

## 7. 备选路线

| 路线 | 代价 | 说明 |
|---|---|---|
| 修 HWC/KWin 这一跳 | 需要构建机继续编 HWC，可能还要改 KWin | 最接近“Waydroid + GPU”的目标 |
| 换 Android 14 镜像（LineageOS 21 + Waydroid A14） | 再拉 ~120 GB，重编 AIDL V2 gralloc | 与 Radxa A14 Mali 二进制同代，但窗口问题不一定消失 |
| 原生 Android 14（U 盘 `Radxa-orion-android14-r3.4-*.img`） | 刷 Android BIOS、清空一块 ≥128 GB NVMe | 最稳，Mali/显示原生；但没有 Waydroid |
| 退回软件渲染 + VNC/ADB 取画面 | 零成本 | 性能差；GPU 已通，没必要退 |

---

## 8. 文件索引

**Orion 桌面 / 交接目录**

| 路径 | 说明 |
|---|---|
| `/home/radxa/Desktop/Waydroid-交接文档-v3.md` | 本文 |
| `/home/radxa/Desktop/Waydroid-交接文档.md` | v1 详细历史（含 11.6 节） |
| `/home/radxa/Desktop/Waydroid-交接文档-v2.md` | 构建机摘要 |
| `/home/radxa/Desktop/Waydroid-handover/out-waydroid-mali.tar.gz` | GPU 栈产物 |
| `/home/radxa/Desktop/Waydroid-handover/out-waydroid-hwc-debug.tar.gz` | HWC 调试版 |
| `/home/radxa/Desktop/Waydroid-handover/vendor-20261022.zip` | 当前 vendor 镜像 zip |
| `/home/radxa/Desktop/Waydroid-handover/configs/` | prop / lxc / lmkd 配置备份 |

**Orion 系统路径**

| 路径 | 说明 |
|---|---|
| `/var/lib/waydroid/` | rootfs、overlay、lxc、prop |
| `/var/lib/waydroid/backup-hwc-20261103-021315/` | HWC 原版备份 |
| `/home/radxa/vendor-20260927.img` | 旧 vendor 备份 |
| `/usr/share/waydroid-extra/images/` | system.img / vendor.img |

**构建机（来自 v2）**

| 路径 | 说明 |
|---|---|
| `aosp13/` | AOSP 13 源码树（103 GB） |
| `aosp13/vendor/cix/gralloc/` | CIX gralloc + Android 13 HIDL 补丁 |
| `aosp13/hardware/waydroid/hwcomposer/` | HWC 源码（含 `[wy-debug]`） |
| `aenv.sh` | 构建环境脚本 |

---

## 9. 风险与禁忌

- **不要 `waydroid init -f`**：会重置 `waydroid.cfg`、镜像和部分 overlay。
- 改配置前备份 `waydroid_base.prop`、`lxc/waydroid/config*`。
- 重启/挂起后 `Container: FROZEN` 是正常的（宿主 suspend 冻结），
  用 §5 的 `session stop + restart container` 恢复。
- udev 可能把 `/dev/dma_heap/*` 权限重置回 0600；重跑 `out-waydroid-mali/install.sh` 即可（幂等）。
- HWC 调试版只加日志；但它是重新编的，若 vendor 20261022 的 HWC 源码版本不同，
  可能出现新问题；回滚用 `uninstall.sh`。
- 重装 `out-waydroid-mali` 会覆盖 `gpu.xml/dpu.xml` 的 AFBC 修改，需要重新删 `AFBC_` 行。
- `sudo` 密码在历史会话里出现过，交接时建议改。
- 设备节点、prop、vendor 镜像三者版本要对应（当前对应 vendor 20261022）。
- `screencap` 在 GPU 正常工作时应是秒级；如果又变几十秒，说明退回软渲染了。

---

## 10. 命令速查

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0

# 会话
waydroid session start &
waydroid session stop
sudo systemctl restart waydroid-container

# 状态
waydroid status
sudo waydroid shell -- getprop sys.boot_completed
sudo waydroid shell -- getprop ro.hardware.gralloc
sudo waydroid shell -- getprop ro.hardware.egl
sudo waydroid shell -- lshal | grep -iE "graphics|waydroid"
sudo waydroid shell -- dumpsys SurfaceFlinger | grep GLES:

# 窗口
waydroid show-full-ui
sudo waydroid shell -- getprop waydroid.active_apps
sudo waydroid shell -- logcat -d -s hwcomposer | grep wy-debug | tail -40

# 两个包
cd /home/radxa/Desktop/Waydroid-handover/out-waydroid-mali && sudo ./install.sh
cd /home/radxa/Desktop/Waydroid-handover/out-waydroid-hwc-debug && sudo ./install.sh && ./diag.sh
sudo ./uninstall.sh
```

---

## 11. 当前状态（交接时）

- `sys.boot_completed=1`
- `GLES: ARM, Mali-GPU, OpenGL ES 3.2 v1.r49p0-00eac0.8c132d3fd50a1a12fb7d1153b74ffb32`
- `ro.hardware.gralloc=minigbm_gbm_mesa`，`ro.hardware.egl=mali`
- `waydroid.active_apps` 在 `show-full-ui` 后为 `Waydroid`
- HWC 能创建 `xdg_toplevel("Waydroid")`（`calibrating=0`），随后 KWin 以
  `protocol error: interface ?, object id 0, code 7` 断开
- KWin 里仍然没有 Waydroid 窗口
- `Container` 可能显示 `FROZEN`，按 §5 恢复即可

---

## 12. 状态更新（2026-11-03 02:30，U 盘同步）

- U 盘已重新挂载检查：根目录**没有新的 v4 或新 HWC 包**，最新仍是
  `Waydroid-交接文档-v3.md` 和 `out-waydroid-hwc-debug.tar.gz`
- HWC 调试版已安装（485,888 B，MD5 `9670935f340c51a9eac3eac5c546d7e3`），
  原版备份在 `/var/lib/waydroid/backup-hwc-20261103-021315/`
- 调试用 composer wrapper 已删除；调试版 HWC 仍留在 overlay，方便继续抓 `[wy-debug]`
- 当前状态：`boot=1`，`GLES: ARM, Mali-GPU`；`Container` 冻结时 `active_apps` 可能为空，
  `waydroid show-full-ui` 后会变成 `Waydroid`；KWin 仍无窗口
- 下一步仍是构建机补丁 A / B（§6）：
  1. 跳过 `wp_fractional_scale_v1` / `wp_viewporter`
  2. 强制 `wl_shm` 或绕开 Mali dmabuf
- 本文已同时放在：
  - 桌面：`/home/radxa/Desktop/Waydroid-交接文档-v3.md`
  - 交接目录：`/home/radxa/Desktop/Waydroid-handover/README.md`
  - U 盘：`Waydroid-交接文档.md` 和 `Waydroid-交接文档-v3.md`（同一份）
