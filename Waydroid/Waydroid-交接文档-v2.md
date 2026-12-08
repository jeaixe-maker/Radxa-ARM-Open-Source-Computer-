# Waydroid on Radxa Orion O6 — 交接文档 v2

- **版本**：v2，2026-11-03 02:10
- **替代**：`Waydroid-交接文档.md`（v1，2026-11-02/03，仍是详细的历史记录，建议保留）
  和 `Orion-O6-Mali-交接文档.md`（v1.5，写给 Orion 上 agent 的安装/排障手册）
- **本文目的**：把「到 2026-11-03 02:10 为止**已确认的事实**、**两个产物包**、**当前唯一卡点**、
  **下一步该怎么试**」收在一份文档里，让接手的人（或 agent）不用翻三份文档就能继续

---

## 0. 一句话现状

> **Android 13 在 Waydroid 里已经跑在 Mali-G720 上了**（SurfaceFlinger GLES = ARM Mali-GPU），
> **但还没有宿主窗口**。剩下的问题定位在 Waydroid 的 HWC / 宿主合成器这一层，不是安装问题。

---

## 1. 机器与环境

| | Orion O6（目标机） | 构建机（本机） |
|---|---|---|
| 硬件 | CIX P1，12 核 Cortex-A720/A520，Mali-G720，15 GB RAM，238 GB NVMe | AMD EPYC 7B13，128 线程，83 GB RAM |
| 系统 | Debian 12 bookworm arm64 | Ubuntu（x86_64），内核 7.0.0-38 |
| 关键设备 | `/dev/mali0`（kbase，无 DRM render node）；`/dev/dri/renderD128..132` 是 linlondp | — |
| 磁盘 | — | AOSP 13 源码树 103 GB，在 `/run/media/yjsp/西数sn550/android编译/aosp13` |
| 桌面 | KDE Plasma 5.27 Wayland（KWin 用 `KWIN_COMPOSE=O2ES`） | — |

内核事实（决定了所有方案）：`6.6.89-6-sky1`；`CONFIG_PSI_DEFAULT_DISABLED=y`（没有
`/proc/pressure` → 真 lmkd 起不来）；**没有 `/dev/host_binder`**；Mali 只有 misc 设备 `/dev/mali0`。

软件：Waydroid 1.6.3；Android 13 / LineageOS 20；system 镜像 `20260927 GAPPS arm64_only`；
vendor 镜像 **`20261022 MAINLINE arm64_only`**（`vendor.img` 235,610,112 B；旧版备份在
`/home/radxa/vendor-20260927.img`）。

---

## 2. 时间线（重要节点）

| 时间 | 事件 |
|---|---|
| 11-02 | Waydroid 装好，只能用 `gralloc.default` + llvmpipe 软件渲染；能 boot 到 Launcher，但没有窗口 |
| 11-03 00:2x | 构建机拉 AOSP 13（清华镜像，103 GB / 13 分钟），编 CIX gralloc 成 **HIDL 4.0** HAL |
| 11-03 00:5x | 产出 `out-waydroid-mali.tar.gz`，拷到 Orion 安装 |
| 11-03 01:0x | **GPU 跑通**：`GLES: ARM, Mali-GPU, OpenGL ES 3.2 v1.r49p0-00eac0...` |
| 11-03 01:2x | vendor 升级到 20261022 → `vendor.waydroid.display@1.0/1.1`、`window@1.0/1.1` 注册成功 |
| 11-03 01:3x | 确认 HWC 能连 Wayland、能建 `xdg_toplevel("Waydroid")`，但随后销毁，KWin 不映射 |
| 11-03 02:0x | 构建机读 HWC 源码 + 编出 **HWC 调试版**（`out-waydroid-hwc-debug.tar.gz`） |

---

## 3. 已验证事实（可以当基线，别再怀疑）

| 层 | 验证方法 | 结果 |
|---|---|---|
| 容器启动 | `sudo waydroid shell -- getprop sys.boot_completed` | `1` |
| gralloc 通道 | `getprop ro.hardware.gralloc` | `minigbm_gbm_mesa`（走 Waydroid 的 HIDL 4.0 通道） |
| EGL 驱动 | `getprop ro.hardware.egl` / `ro.hardware.vulkan` | `mali` / `mali` |
| GPU 渲染 | `dumpsys SurfaceFlinger \| head` | `GLES: ARM, Mali-GPU, OpenGL ES 3.2 v1.r49p0-00eac0.8c132d3fd50a1a12fb7d1153b74ffb32` |
| HAL 注册 | `lshal \| grep graphics` | `allocator@4.0`、`mapper@4.0` 都在，allocator 的 `-arm` 实现已加载 |
| gralloc 分配 | `logcat \| grep mali_gralloc` | 有 `Final selected format ... usage=TEXTURE + RENDER + HWC`，AFBC 已按需关闭后为 `RGBA_8888 + UNORM` |
| display/window HAL | `lshal`（vendor 20261022 之后） | `vendor.waydroid.display@1.0/1.1`、`window@1.0/1.1` 都是 `Y`，由 composer@2.1-service 注册 |
| 宿主窗口 | KWin `workspace.windowList()` | **没有 Waydroid** |

**结论：内核 → gralloc → HIDL HAL → EGL/Mali 这条链已经全部通了。** 卡点只在最后一跳。

---

## 4. 当前唯一卡点：窗口

### 4.1 现象（WAYLAND_DEBUG 抓到的）

1. HWC 连上 Wayland，创建 `wl_surface` + `xdg_toplevel`，标题/app_id = `"Waydroid"`
2. KWin 回 `xdg_toplevel.configure(1920, 1036)`，HWC `ack_configure`
3. 创建 `wp_fractional_scale`、1x1 的 shm 背景 buffer，`attach` + `commit`
4. 随后 HWC 自己 `xdg_toplevel.destroy` / `xdg_surface.destroy` / `wl_surface.destroy`
5. KWin 始终没有映射出窗口，之后也没有新的 buffer attach

### 4.2 源码级解释（这次新拿到的）

Waydroid HWC 源码：`github.com/waydroid/android_hardware_waydroid`，`hwcomposer/`。

`hwc_open()`：

```cpp
auto first_window = window::create(pdev->display, pdev->should_compose,
                                   "Waydroid", "0", {0, 0, 0, 255});
if (!property_get_bool("waydroid.background_start", true)) {
    pdev->display->windows.add("Waydroid", std::move(first_window));
    property_set("waydroid.active_apps", "Waydroid");
} else {
    first_window.reset();        // ← background_start 默认 true：这个窗口在这里被扔掉
}
```

`window::create()` 在还没拿到输出尺寸时走「校准」分支（拿 fractional_scale、挂 1x1 shm 背景、
commit）——**正好就是上面观察到的第 3 步**。所以第 4 步的销毁是**设计行为**，
那个窗口是初始化校准窗口，不是 UI 窗口。

真正的窗口只由 `select_mode()` 决定，它只看 `waydroid.active_apps`：

| `waydroid.active_apps` | 模式 | 结果 |
|---|---|---|
| `none` | `closed_mode` | 每帧 `clear_open_windows()` → **永远没有窗口** |
| `Waydroid` | full-ui 模式 | `full_ui_mode_base::get_window()` 建窗口并保留 |
| 其它（AppID） | single/multi window 模式 | 按应用窗口 |

**因此当前最可能的根因：`waydroid.active_apps` 不是 `Waydroid`，HWC 一直停在 closed 模式。**
这与「创建后销毁、之后没有新 buffer」的观察完全吻合。

### 4.3 次要嫌疑（如果 4.2 排除）

- **buffer 导入 / 宿主合成器**：Vendor 已把 `gpu.xml`/`dpu.xml` 里的 AFBC 能力删掉，强制
  linear RGBA_8888，日志也确认了；但嵌套 sway 测试显示宿主 Mesa/zink 的
  `EGL_EXT_image_dma_buf_import_modifiers` 不完整（`Failed to query number of dmabuf formats`
  → `wlr_linux_dmabuf_v1 feedback_compile` 断言失败）。如果 HWC 的 buffer 始终导不进 KWin，
  窗口就不会映射。
- **Waydroid 1.6.3 与镜像版本错配**：`20260927` 的镜像缺 display 服务，`20261022` 补上了；
  但 host 侧（Python `waydroid` 工具 + `platformService`）是否与镜像配套，尚未验证。

---

## 5. 下一步（按顺序，10 分钟能出结论）

### 步骤 A：先查属性，不装任何东西

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0

sudo waydroid shell -- getprop waydroid.active_apps      # 关键
sudo waydroid shell -- getprop waydroid.background_start

waydroid show-full-ui        # 它干的事就是 setprop waydroid.active_apps Waydroid
sleep 5
sudo waydroid shell -- getprop waydroid.active_apps      # 应该变成 Waydroid
```

- 变成 `Waydroid` 且 KWin 出现窗口 → **问题解决**，4.2 成立
- 变成 `Waydroid` 但仍无窗口 → 进步骤 C（buffer/合成器）
- **还是 `none`** → host→container 的 setprop 通道（`platformService`）没工作，
  查 `logcat | grep -i platform`

### 步骤 B（可选）：装 HWC 调试版拿证据

```bash
tar -xzf out-waydroid-hwc-debug.tar.gz && cd out-waydroid-hwc-debug
sudo ./install.sh
./diag.sh                    # 属性 → show-full-ui → 属性 → HWC 日志 → KWin 窗口
sudo ./uninstall.sh          # 看完记得回滚
```

日志判读：

| 现象 | 结论 |
|---|---|
| `active_apps=none` + 反复 `clear_open_windows` | 根因是属性，回到步骤 A |
| `active_apps=Waydroid`、有 `window::create`（`calibrating=0`）却没有 `~window`，KWin 仍无窗口 | HWC 正常 → 问题在 buffer 导入/合成器 |
| 只有一次 `calibrating=1` 的 create/destroy，之后没有 `select_mode` | HWC 没被继续调用 → 查 composer/SurfaceFlinger |

### 步骤 C：如果指向 buffer/合成器

- 确认 KWin 走的是哪条 GL 路径（`KWIN_COMPOSE=O2ES` 是原生 GLES；Debian 上很可能是
  zink/llvmpipe）。宿主 EGL 是否能 import 我们 gralloc 分配的 dmabuf，是决定性因素。
- 可试：换一个对 dmabuf 支持更完整的宿主合成器（sway 的 gles2 已证明不行，pixman 也不行），
  或者让宿主直接用 Mali EGL（Debian 侧没有 Mali 驱动，需要移植）。
- 这条线成本高，先别动，等步骤 A/B 的结论。

---

## 6. 构建机侧：源码与可复现构建

### 6.1 源码树

```
/run/media/yjsp/西数sn550/android编译/aosp13          # AOSP 13 (android-13.0.0_r83), 103 GB
├── vendor/cix/gralloc/                                # CIX 开源 gralloc（GitLab cix-android14）
│   ├── setup_android13_hidl.sh                        # 切到 HIDL 4.0 通道
│   └── patches/fix_android13.py                       # A14→A13 兼容补丁
├── hardware/waydroid/                                 # Waydroid 的 hardware 仓库（HWC + HAL 接口）
│   ├── hwcomposer/sw_sync_shim.c                      # 补 AOSP 13 缺失的 sw_sync 实现
│   └── hwcomposer/                                     # 已加 [wy-debug] 日志
└── external/wayland-protocols/                        # 已补 fractional-scale-v1
```

环境脚本：`/run/media/yjsp/西数sn550/android编译/aenv.sh`
（设 `JAVA_HOME=tools/jdk-17.0.2`、`LC_ALL=C`、source envsetup、`lunch aosp_arm64-userdebug`）

### 6.2 构建命令

```bash
source /run/media/yjsp/西数sn550/android编译/aenv.sh

# ① CIX gralloc（HIDL 4.0）
cd vendor/cix/gralloc && ./setup_android13_hidl.sh
m -j128 android.hardware.graphics.allocator@4.0-service \
        android.hardware.graphics.mapper@4.0-impl-arm

# ② Waydroid HWC（调试版）
m -j128 hwcomposer.waydroid
```

产物在 `out/target/product/generic_arm64/vendor/`。

### 6.3 为 Android 13 打的两类补丁（都在包里的 `source/`）

**gralloc（A14 源码 → A13 构建）**

| 问题 | 处理 |
|---|---|
| `android.hardware.graphics.common` 是 V3，没有 `RGBA_10101010` / `R_16_UINT` / `RG_1616_UINT` | `descriptor.h` 里的 `static_assert` 用 `#if PLATFORM_API_LEVEL >= 34` 包起来 |
| 没有 `StandardMetadataType::STRIDE` | `mapper_common.cpp` / `mapper_metadata.cpp` / `4.x/mapper/mapper.cpp` 同样条件编译 |
| `Android.bp.disabled-off` 重复定义 `arm_gralloc_mapper_version_defaults` | 删掉那段 `cc_defaults` |
| configure 在 A13 只开 AIDL 1.x，而 Waydroid 需要 HIDL 4.0 | `setup_android13_hidl.sh`：`configure HIDL_MAPPER=y`，删 AIDL blueprint，开 `src/4.x/allocator` + `service/4.x` |

**HWC（Waydroid 源码 → AOSP 13 构建）**

| 问题 | 处理 |
|---|---|
| AOSP 13 的 wayland-protocols 没有 `fractional-scale-v1` | 加 `freedesktop.org/staging/fractional-scale/fractional-scale-v1.xml` 并注册进 `Android.bp` 的 MIT filegroup |
| AOSP 13 的 libsync 只有 `sw_sync.h`、没有实现 | 新增 `hwcomposer/sw_sync_shim.c`（`/dev/sw_sync` ioctl），加入模块 srcs |
| audio/gralloc 等模块依赖 `libasound`/`libgbm_mesa` | 只保留 `hwcomposer/` + `interfaces/` |

### 6.4 时间参考（128 线程）

| 步骤 | 耗时 |
|---|---|
| `repo sync -j64`（103 GB，清华镜像） | ~13 分钟 |
| `m nothing`（soong 自举） | 3 分 29 秒 |
| gralloc HIDL 模块首次编译 | ~4 分钟 |
| `hwcomposer.waydroid` | 2 分 39 秒 |

---

## 7. 产物清单

### 7.1 `out-waydroid-mali.tar.gz`（21 MB，**已安装**）

把 CIX gralloc 编成 Android 13 的 HIDL 4.0 HAL + Radxa Android 14 的 Mali 用户态。

| 装到 Waydroid `/vendor/` | 来源 |
|---|---|
| `bin/hw/android.hardware.graphics.allocator@4.0-service.minigbm_gbm_mesa` | 我们编的（覆盖 Waydroid 的 Mesa 版） |
| `lib64/hw/android.hardware.graphics.allocator@4.0-impl-arm.so` | 我们编的 |
| `lib64/hw/android.hardware.graphics.mapper@4.0-impl.minigbm_gbm_mesa.so` | 我们编的（**故意用这个文件名**，抢占 passthrough 加载顺序） |
| `lib64/arm.graphics-V5-ndk.so` | 我们编的 |
| `lib64/egl/libGLES_mali.so`、`lib64/hw/vulkan.mali.so` | Radxa A14 `vendor_a` |
| `lib64/arm.mali.platform-V2-ndk.so`、`allocator-V2-ndk.so`、`common-V5-ndk.so` | Radxa A14 `vendor_a` |
| `etc/gralloc/{gpu,dpu,vpu}.xml` | Radxa A14 `vendor_a` |

同时改 `waydroid_base.prop`（`ro.hardware.gralloc=minigbm_gbm_mesa`、`egl/vulkan=mali` +
56 条 `ro.vendor.arm.*`）、`config_nodes` 绑 `/dev/mali0` 和 `/dev/dma_heap`、
chmod 0666 设备节点。

### 7.2 `out-waydroid-hwc-debug.tar.gz`（211 KB，**未安装**）

从源码重编的 `hwcomposer.waydroid.so`（485,888 B；vendor 原版 485,848 B），
**只加 `[wy-debug]` 日志，不改逻辑**：

```
[wy-debug] hwc_open: active_apps=... background_start=...
[wy-debug] select_mode: active_apps=... layers=...        ← 只在变化时打
[wy-debug] window::create / window::~window
[wy-debug] clear_open_windows: 正在销毁 N 个窗口
```

配套 `diag.sh` 一键抓证据，`install.sh` / `uninstall.sh` 都走 overlay，随时可回滚。

---

## 8. 设备侧当前配置（Orion 上）

```ini
# /var/lib/waydroid/waydroid_base.prop （由 out-waydroid-mali 的 install.sh 改过）
ro.adb.secure=0
ro.debuggable=0
ro.hardware.gralloc=minigbm_gbm_mesa    # ← 触发 Waydroid 的 HIDL 4.0 通道
ro.hardware.egl=mali
ro.hardware.vulkan=mali
ro.opengles.version=196610
ro.hardware.camera=v4l2
waydroid.updater.disabled=true
ro.vndk.lite=true
debug.sf.nobootanimation=1
+ 56 条 ro.vendor.arm.*（gralloc usage flags / EGL config）
```

```ini
# /var/lib/waydroid/lxc/waydroid/config_nodes
lxc.mount.entry = /dev/dri dev/dri none bind,create=dir,optional 0 0
lxc.mount.entry = /run/user/1000 run/user/1000 none bind,create=dir,optional 0 0
lxc.mount.entry = /dev/mali0 dev/mali0 none bind,create=file,optional 0 0
lxc.mount.entry = /dev/dma_heap dev/dma_heap none bind,create=dir,optional 0 0
```

overlay（`/var/lib/waydroid/overlay/`）里现在有：

- `system/bin/lmkd` + `system/etc/init/lmkd.rc`：lmkd 静态 stub（内核没 PSI）
- `vendor/...`：7.1 那套 graphics HAL + Mali 库
- `vendor/etc/init/zz-wayland-env.rc`、`vendor/etc/init/android.hardware.graphics.composer@2.1-service.rc`：
  给 composer 注入 Wayland 环境（调试时加的，保留）
- `vendor/etc/gralloc/gpu.xml`、`dpu.xml`：**AFBC 行已被手工删掉**（强制 linear）

> 注意：`out-waydroid-mali` 重新安装会**把带 AFBC 的 XML 覆盖回去**。要保留 linear，
> 装完重跑一次删 AFBC 的操作，或者从包里的 XML 改好再装。

---

## 9. 排障 playbook（分层定位，别跳步）

| 层 | 一条命令 | 期望 | 不符时看什么 |
|---|---|---|---|
| 内核/设备 | `ls -l /dev/mali0 /dev/dma_heap/` | 都有，`dma_heap` 含 `system`/`linux,cma` | `dmesg \| grep -i mali` |
| 容器 | `waydroid status` | `RUNNING` | `Container: FROZEN` → stop/restart |
| Android | `getprop sys.boot_completed` | `1` | logcat `lmkd` / `zygote` |
| gralloc | `getprop ro.hardware.gralloc` | `minigbm_gbm_mesa` | prop 没生效 → 查 `rootfs/vendor/waydroid.prop` |
| HAL | `lshal \| grep graphics` | allocator@4.0 + mapper@4.0 | vintf 片段没挂上（见 v1.5 文档 §5.1） |
| 渲染 | `dumpsys SurfaceFlinger \| head` | `GLES: ARM, Mali-GPU` | 还是 llvmpipe → 检查 EGL 路径 |
| 窗口 | KWin `windowList()` | 有 `Waydroid` | 本文第 4、5 节 |

常用抓取：

```bash
sudo waydroid shell -- logcat -d -s hwcomposer:* | grep wy-debug | tail -60
sudo waydroid shell -- logcat -d | grep -iE "mali|gralloc|EGL|dma_heap" | tail -80
ls -l /dev/mali0 /dev/dma_heap/
dmesg | grep -iE "mali|kbase|cma"
```

---

## 10. 存疑 / 未验证的结论（别当定论用）

1. **「`/dev/host_binder` 不可用导致没有窗口」** —— v1 文档这么写过，但 v2 的源码分析表明
   HWC 是直接连宿主 Wayland 的，`host_binder` 主要影响 host-AIDL（剪贴板、通知等）。
   窗口问题的第一嫌疑现在是 `waydroid.active_apps`。**这条旧结论建议作废。**
2. **「HWC 自己销毁窗口 = bug」** —— 不成立，那是初始化校准窗口。
3. **宿主 Mesa/zink 的 dmabuf 支持** —— 只有 sway 的报错作为间接证据
   （`Failed to query number of dmabuf formats`），KWin 本身没验证过。
4. **Mali 用户态（A14 二进制）在 A13 上的 ABI** —— 目前 GPU 工作正常，但视频/相机等
   深层路径没测过。

---

## 11. 备选路线（如果窗口修不动）

| 路线 | 代价 | 说明 |
|---|---|---|
| 换 Android 14 镜像（LineageOS 21 + Waydroid A14） | 构建机再拉 ~120 GB，重编 AIDL V2 版 gralloc（`./configure ANDROID_14=y`） | 与 Radxa A14 的 Mali 二进制同代，最干净；但窗口问题不一定跟着解决 |
| 原生 Android 14（U 盘里的 `Radxa-orion-android14-r3.4-*.img`） | 需要刷 Android BIOS、清空一块 ≥128 GB NVMe | 最稳，但破坏性，且没有 Waydroid |
| 退回软件渲染 + VNC/ADB 取画面 | 零成本 | 性能差，但可用；GPU 已通，其实没必要退 |

---

## 12. 风险与禁忌

- **不要 `waydroid init -f`**：会重置 `waydroid.cfg`、镜像和部分 overlay 配置。
- 安装/卸载都走 overlay，**原 vendor.img 不要手改**；改前备份
  `waydroid_base.prop`、`lxc/waydroid/config*`。
- 重启后 udev 可能把 `/dev/dma_heap/*` 权限重置回 0600，**重跑 `install.sh` 即可**（幂等）。
- `sudo` 密码在历史会话里出现过，交接时建议改。
- 设备节点、prop、vendor 镜像三者版本要对应（现在对应的是 vendor 20261022）。
- `screencap` 现在应该是秒级（GPU 已开）；如果又变几十秒，说明退回软渲染了。

---

## 13. 命令速查

```bash
# 会话
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0
waydroid session start &        # 前台；加 --background 会改 background_start
waydroid session stop
sudo systemctl restart waydroid-container

# 状态
waydroid status
sudo waydroid shell -- getprop sys.boot_completed
sudo waydroid shell -- getprop ro.hardware.gralloc
sudo waydroid shell -- lshal | grep -i graphics
sudo waydroid shell -- dumpsys SurfaceFlinger | head -20

# 窗口
waydroid show-full-ui
sudo waydroid shell -- getprop waydroid.active_apps
sudo waydroid shell -- logcat -d -s hwcomposer:* | grep wy-debug | tail -40

# 两个包
cd out-waydroid-mali && sudo ./install.sh && sudo ./uninstall.sh
cd out-waydroid-hwc-debug && sudo ./install.sh && ./diag.sh && sudo ./uninstall.sh
```

---

## 14. 文件索引

**工作区（/run/media/yjsp/西数sn550/android编译/）**

| 路径 | 说明 |
|---|---|
| `out-waydroid-mali.tar.gz` / `out-waydroid-mali/` | GPU 栈产物（已装在 Orion） |
| `out-waydroid-hwc-debug.tar.gz` / `out-waydroid-hwc-debug/` | HWC 调试版（未装） |
| `aosp13/` | AOSP 13 树（103 GB，含两条源码改动） |
| `aenv.sh` | 构建环境脚本 |
| `Waydroid-交接文档.md` | v1 历史记录（保留） |
| `Orion-O6-Mali-交接文档.md` | v1.5 安装/排障手册（保留） |
| 本文 `Waydroid-交接文档-v2.md` | 当前权威版本 |

**Orion 上**

| 路径 | 说明 |
|---|---|
| `/var/lib/waydroid/` | Waydroid 工作目录（rootfs、overlay、lxc、prop） |
| `/home/radxa/vendor-20260927.img` | 旧 vendor 镜像备份（回滚用） |
| `/home/radxa/Desktop/Waydroid-handover/` | lmkd stub 源码、`vendor_a.img`、`out-waydroid-mali.tar.gz` 等 |
| `/usr/share/waydroid-extra/images/` | system.img / vendor.img |
