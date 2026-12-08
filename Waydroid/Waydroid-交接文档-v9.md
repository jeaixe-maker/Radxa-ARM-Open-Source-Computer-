# Waydroid on Radxa Orion O6 — 交接文档 v9

- **版本**：v9，2026-11-03 03:30
- **替代**：v8（2026-11-03 03:25）以及更早版本
- **本次新增**：
  1. 编译机交回**最终定版包**：`out-waydroid-hwc-arm-stride.tar.gz`（228,977 B，
     内含 `BUILD-INFO.txt`、`BUILD-QUICKSTART.md`、`patches_final.py`）
  2. 包内 `.so` 的 SHA256 **与 Orion 已装版本完全一致**：
     `27356baa...05b5`，489,992 B
  3. 新增 **§17「最终包验收」**；§16 的编译机待办已全部完成
- **目标读者**：接手 Orion O6 的人，和下一台编译机（x86_64 AOSP 构建机）上的 agent

---

## 0. 一句话现状

> **Waydroid 窗口已经稳定可用**（`Waydroid|1280x720`，KWin 可见、可交互），
> SurfaceFlinger 跑在 **Mali-G720** 上，
> HWC→KWin 走的是**零拷贝 dmabuf**（`wy_force_shm` 已关闭，`stride=5120`）。
> 性能修复已完成。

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

- Waydroid **1.6.3**
- Android 13 / LineageOS 20
- system 镜像 `20260927 GAPPS arm64_only`
- vendor 镜像 **`20261022 MAINLINE arm64_only`**（`vendor.img` 235,610,112 B）
- 旧 vendor 备份：`/home/radxa/vendor-20260927.img`

---

## 2. 已验证基线（别再怀疑）

| 层 | 验证命令 | 当前结果 |
|---|---|---|
| 容器 | `waydroid status` | `Session: RUNNING`；`Container` 可能 `FROZEN`，见 §8 |
| Android 启动 | `sudo waydroid shell -- getprop sys.boot_completed` | `1` |
| gralloc 通道 | `getprop ro.hardware.gralloc` | `minigbm_gbm_mesa`（走 Waydroid 的 HIDL 4.0 通道） |
| EGL / Vulkan | `getprop ro.hardware.egl` / `ro.hardware.vulkan` | `mali` / `mali` |
| GPU 渲染 | `dumpsys SurfaceFlinger \| grep GLES` | `GLES: ARM, Mali-GPU, OpenGL ES 3.2 v1.r49p0-00eac0.8c132d3fd50a1a12fb7d1153b74ffb32` |
| gralloc 分配 | `logcat \| grep mali_gralloc` | `RGBA_8888 + UNORM`（AFBC 已在 XML 里关掉） |
| HAL 注册 | `lshal \| grep graphics` | `allocator@4.0`、`mapper@4.0`，allocator `-arm` 实现已加载 |
| display/window HAL | `lshal \| grep waydroid` | `display@1.0/1.1`、`window@1.0/1.1` 均为 `Y`（composer 注册） |
| 窗口属性 | `getprop waydroid.active_apps` | `show-full-ui` 后为 `Waydroid` |
| HWC 模式 | `logcat -s hwcomposer \| grep wy-debug` | `select_mode: active_apps=Waydroid ... layers=2`，`window::create ... calibrating=0` |
| 宿主窗口 | KWin `workspace.clientList()` | **没有 Waydroid** |

**结论：内核 → gralloc → HIDL HAL → EGL/Mali → HWC 建窗，这条链全部通了。**
卡点是最后一跳：HWC ↔ KWin 的 Wayland 协议。

---

## 3. 三个产物包（都在 U 盘根目录 / 构建机工作区）

| 包 | 大小 | 状态 | 说明 |
|---|---|---|---|
| `out-waydroid-mali.tar.gz` | 21 MB | **已装** | CIX gralloc 编成 A13 的 HIDL 4.0 HAL + Radxa A14 的 Mali 用户态；GPU 就靠它 |
| `out-waydroid-hwc-debug.tar.gz` | 211 KB | 已被下一行取代 | 只加 `[wy-debug]` 日志的 HWC（485,888 B） |
| **`out-waydroid-hwc-exp.tar.gz`** | **213 KB** | **已装（包曾在 U 盘回收站，已恢复）** | 在 debug 基础上加 4 个实验开关 + wayland 错误持久化（485,896 B） |

三个包的共同点：都走 Waydroid 的 `/vendor` **overlay**
（`/var/lib/waydroid/overlay/vendor/...`），**不动 vendor.img**，`uninstall.sh` 随时回滚。

### 3.1 `out-waydroid-mali`（已装的 GPU 栈）

| 装到 `/vendor/` | 来源 |
|---|---|
| `bin/hw/android.hardware.graphics.allocator@4.0-service.minigbm_gbm_mesa` | 构建机编的（覆盖 Waydroid 的 Mesa 版） |
| `lib64/hw/android.hardware.graphics.allocator@4.0-impl-arm.so` | 构建机编的 |
| `lib64/hw/android.hardware.graphics.mapper@4.0-impl.minigbm_gbm_mesa.so` | 构建机编的（故意用这个文件名，抢占 passthrough 加载顺序） |
| `lib64/arm.graphics-V5-ndk.so` | 构建机编的 |
| `lib64/egl/libGLES_mali.so`、`lib64/hw/vulkan.mali.so` | Radxa A14 `vendor_a` |
| `lib64/{arm.mali.platform-V2-ndk,allocator-V2-ndk,common-V5-ndk}.so` | Radxa A14 `vendor_a` |
| `etc/gralloc/{gpu,dpu,vpu}.xml` | Radxa A14 `vendor_a`（**AFBC 行已手工删除**，强制 linear） |

### 3.2 `out-waydroid-hwc-exp`（已安装，本轮新增）

`hwcomposer.waydroid.so`，485,896 B（vendor 原版 485,848 B，同源同工具链）。
当前 overlay 里就是这一版；原版备份在 `/var/lib/waydroid/backup-hwc-20261103-023649/`。

- 保留 `[wy-debug]` 全部日志
- **新增 4 个开关**（默认全关，行为与现版一致）：

| 开关（写进 `waydroid_base.prop`） | 验证什么 |
|---|---|
| `persist.waydroid.wy_keep_first_window=1` | 保留 `hwc_open()` 的第一个窗口（= 强制 `background_start=false`）；验证「销毁校准窗口 → KWin 报错」的竞态 |
| `persist.waydroid.wy_skip_fractional=1` | 不绑定 `wp_fractional_scale_manager_v1`（v3 §6.1 补丁 A） |
| `persist.waydroid.wy_skip_calib_viewport=1` | 校准阶段不调 `wp_viewport_set_destination`（把 viewporter 单独隔离） |
| `persist.waydroid.wy_force_shm=1` | 强制 `wl_shm` CPU 拷贝，绕开 linux-dmabuf（v3 §6.2 补丁 B） |

- **诊断增强**：
  - libwayland 每条日志追加到 `/data/waydroid_hwc_wayland.log`
    （宿主实际路径：`/home/radxa/.local/share/waydroid/data/waydroid_hwc_wayland.log`；
    注意不是 `/var/lib/waydroid/data/`）
  - 窗口对象 id 打点：`[wy-exp] window ids: surface=.. xdg_surface=.. toplevel=.. viewport=..`
  - 销毁时同样打印 id，便于和 protocol error 的对象 id 对上

- 配套脚本：`install.sh` / `uninstall.sh` / `knob.sh` / `diag.sh`
- 沙箱里已验过「安装 → 两次设开关 → 清零 → 卸载 → 再卸载」的往返

---

## 4. 窗口问题：v3 → v4 的认知修正（本次核心）

### 4.1 v3 的结论

HWC 日志显示 `active_apps=Waydroid`、`select_mode: layers=2`、
`window::create ... calibrating=0`（真窗口），紧接着：

```
*** hwc_wayland_thread(): Wayland client was disconnected:
    protocol error: interface ?, object id 0, code 7
```

v3 由此判断：问题在 HWC↔KWin 这一跳，头号嫌疑是 fractional-scale/viewporter 或 dmabuf 导入。

### 4.2 v4 的修正：`interface ?` + `id 0` 本身就是一条信息

AOSP 13 的 libwayland 客户端源码 `external/wayland/src/wayland-client.c:936`：

```c
display_handle_error(...)
{
    struct wl_proxy *proxy = object;
    if (proxy) {
        wl_log("%s@%u: error %d: %s\n",
               proxy->object.interface->name, proxy->object.id, code, message);
        object_id = proxy->object.id;
        interface = proxy->object.interface;
    } else {
        wl_log("[destroyed object]: error %d: %s\n", code, message);
        object_id = 0;
        interface = NULL;          // ← 这就是 "interface ?"、"object id 0"
    }
    display_protocol_error(display, code, object_id, interface);
}
```

含义：

1. **KWin 报错的那个对象，在客户端已经被销毁**（`proxy == NULL`），所以拿不到名字和 id；
2. 真正的错误描述文本（`error 7: <描述>`）由 libwayland 用
   **tag `wayland-hwc`** 打到 logcat —— 而之前一直用
   `logcat -s hwcomposer` 过滤，**这行从来没被看到**；
3. 那行文本通常直接点名协议/对象（KWin 的 `wl_resource_post_error` 会带描述），
   拿到它基本就不用再猜了。

### 4.3 目前的嫌疑排序（等那行文本回来再确认）

1. **销毁竞态**：`background_start=true` 时 HWC 建完校准窗口就 `reset()`，
   而 KWin 可能还在处理该窗口的请求 → 对已销毁对象报错
2. **fractional-scale / viewporter**：校准阶段 1x1 shm buffer +
   `wp_viewport.set_destination(1920×1080)`
3. **dmabuf 导入**：KWin/宿主 EGL 导不进 Mali 的 linear dmabuf
   （嵌套 sway 已暴露 `Failed to query number of dmabuf formats`）

### 4.4 步骤 0 实测：答案已经拿到（2026-11-03 02:40）

安装 exp 版、不打开任何开关，`waydroid show-full-ui` 后，
`wayland-hwc` tag 给出真正的错误文本：

```
[destroyed object]: error 7: importing the supplied dmabufs failed
```

`/home/radxa/.local/share/waydroid/data/waydroid_hwc_wayland.log` 里也有同样记录。
因此 v4 §4.3 的嫌疑排序可以收敛：

- **不是**销毁竞态
- **不是** fractional-scale / viewporter
- 是 **KWin 无法 import HWC 提供的 dmabuf**

再打开 `wy_force_shm=1` 绕开 dmabuf，错误变成：

```
[destroyed object]: error 0: invalid format 0xffffffea
hwcomposer: Cannot convert hal format to shm format 3686400
```

`3686400`（0x384000）是 CIX/ARM gralloc 的内部格式，HWC 的
`ConvertHalFormatToShm()` 只处理 `HAL_PIXEL_FORMAT_RGBX_8888/RGBA_8888`，
所以 shm 路径也失败。

**根因假设（下一步验证）**：HWC 把 `ro.hardware.gralloc=minigbm_gbm_mesa` 判成
`GRALLOC_CROS`，走 `create_buffer_cros()`，把 handle 强转成 `cros_gralloc_handle`；
但 CIX 开源 gralloc 是 ARM 的 `gralloc_handle_t`。强转后 fds/format/stride/modifier 都是错的，
KWin 自然 import 失败。

修法：给 HWC 加 `wy_gralloc_gbm=1`，强制 `gtype=GRALLOC_GBM`，
走 `create_buffer_gbm()` + `gralloc_handle_t`；如果还不行，再补 shm 的
`3686400` 格式映射（CPU 拷贝，性能差但能出窗口）。

---

## 5. 下一轮的动作（照做即可）

### 步骤 0 结果（已完成，2026-11-03 02:40）

- exp 版已安装（原包在 U 盘 `.Trash-1000` 里，已恢复到 U 盘根目录和 handover 目录）
- `active_apps=Waydroid`，`window::create ... calibrating=0`
- 真实错误：`error 7: importing the supplied dmabufs failed`
- `wy_force_shm=1`：`invalid format 3686400`
- **下一步不是继续做下面的 1-4，而是先加 `wy_gralloc_gbm`（见 §4.4 和步骤 5）**

### 步骤 0：先只装 exp 版、复现、抓那行文本（**别开任何开关**）

```bash
# U 盘根目录
tar -xzf out-waydroid-hwc-exp.tar.gz
cd out-waydroid-hwc-exp
sha256sum -c MANIFEST.sha256          # 8 项
sudo ./install.sh                     # 覆盖 overlay 里同一个 .so（会盖掉 debug 版）

# 起 session
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0
waydroid session start &
waydroid show-full-ui

# ★ 关键：拿错误文本
sudo cat /home/radxa/.local/share/waydroid/data/waydroid_hwc_wayland.log
```

期望看到类似：

```
[destroyed object]: error 7: <?>          ← 这行就是答案
```

或（对象还活着时）：

```
wp_viewport@23: error 7: <描述>
```

把这两类行连同 `[wy-exp] window ids:` 附近的日志一起回传。

### 步骤 1：按矩阵做对照实验（一次只开一个）

```bash
sudo ./knob.sh set wy_keep_first_window 1     # 实验 1
./diag.sh                                     # 收证据（含上面那个日志文件）
sudo ./knob.sh clear

sudo ./knob.sh set wy_skip_fractional 1       # 实验 2
sudo ./knob.sh set wy_skip_calib_viewport 1   # 实验 3
sudo ./knob.sh set wy_force_shm 1             # 实验 4
```

判读：

| 实验 | 结果 | 结论 |
|---|---|---|
| 1 | 错误消失 + 窗口出现 | 是「销毁校准窗口」的竞态；正式修法：改成保留窗口（或修 HWC 的销毁时序） |
| 2 | 错误消失 | 根因是 `wp_fractional_scale_v1` |
| 3 | 错误消失 | 根因是校准阶段的 `wp_viewport.set_destination` |
| 4 | 错误消失/窗口出现 | 根因是 KWin 导不进 Mali dmabuf（linux-dmabuf 路径） |
| **5（新增，优先）** | **错误消失/窗口出现** | **HWC 把 CIX 的 ARM gralloc 当成了 cros handle；这是最可能的正式修法** |
| 全不消失 | — | 回到步骤 0 的文本，按它点名的协议继续查 |

每次换开关都会重启 `waydroid-container`，session 要重新 `waydroid session start &`。

### 步骤 2：拿到结论之后

- 如果结论是 1 → 把 `wy_keep_first_window` 的逻辑做成正式补丁（同时修销毁时序），不用留开关
- 如果是 2/3 → 在 HWC 里绕开对应协议（v3 §6.1 的思路），并给上游提 issue
- 如果是 4 → 要么 HWC 走 shm（性能差但能用），要么给宿主 KWin/EGL 补 Mali dmabuf 支持
  （KWin 已暴露 `mali_buffer_sharing` v5，但 HWC 不用它，可考虑接上）

---

## 6. 构建机侧：源码与可复现构建

### 6.1 源码树

```
/run/media/yjsp/西数sn550/android编译/aosp13          # AOSP 13, 103 GB
├── vendor/cix/gralloc/                                # CIX 开源 gralloc
│   ├── setup_android13_hidl.sh                        # 切 HIDL 4.0 通道
│   └── patches/fix_android13.py                       # A14→A13 兼容补丁
├── hardware/waydroid/hwcomposer/                      # Waydroid HWC（wy-debug + wy-exp + 4 开关）
│   ├── sw_sync_shim.c                                 # 补 AOSP 13 缺失的 sw_sync 实现
│   └── patches_exp.py                                 # 本轮实验补丁（幂等）
└── external/wayland-protocols/                        # 已补 fractional-scale-v1
```

环境脚本：`/run/media/yjsp/西数sn550/android编译/aenv.sh`

### 6.2 构建命令

```bash
source /run/media/yjsp/西数sn550/android编译/aenv.sh

# ① CIX gralloc（HIDL 4.0）
cd vendor/cix/gralloc && ./setup_android13_hidl.sh
m -j128 android.hardware.graphics.allocator@4.0-service \
        android.hardware.graphics.mapper@4.0-impl-arm

# ② Waydroid HWC（实验版）
cd ../../../hardware/waydroid/hwcomposer && python3 patches_exp.py
m -j128 hwcomposer.waydroid
```

产物：`out/target/product/generic_arm64/vendor/lib64/hw/hwcomposer.waydroid.so`

### 6.3 已打的补丁清单

**gralloc（A14 源码 → A13 构建）**

| 问题 | 处理 |
|---|---|
| `graphics.common` 是 V3，没有 `RGBA_10101010`/`R_16_UINT`/`RG_1616_UINT` | `descriptor.h` 的 `static_assert` 用 `#if PLATFORM_API_LEVEL >= 34` 包起来 |
| 没有 `StandardMetadataType::STRIDE` | `mapper_common.cpp` / `mapper_metadata.cpp` / `4.x/mapper/mapper.cpp` 条件编译 |
| `Android.bp.disabled-off` 重复定义 `arm_gralloc_mapper_version_defaults` | 删掉那段 `cc_defaults` |
| configure 在 A13 只开 AIDL 1.x，Waydroid 要 HIDL 4.0 | `setup_android13_hidl.sh` |

**HWC（Waydroid 源码 → AOSP 13 构建）**

| 问题 | 处理 |
|---|---|
| AOSP 13 的 wayland-protocols 没有 `fractional-scale-v1` | 加 xml + 注册进 `Android.bp` 的 MIT filegroup |
| AOSP 13 的 libsync 只有 `sw_sync.h` 没有实现 | 新增 `sw_sync_shim.c`（`/dev/sw_sync` ioctl） |
| audio/gralloc 等目录依赖 libasound/libgbm_mesa | 只保留 `hwcomposer/` + `interfaces/` |

### 6.4 本轮实验补丁（`patches_exp.py`，幂等）

1. `wayland_log_handler` → 同时写 `/data/waydroid_hwc_wayland.log`
2. `wp_fractional_scale_manager_v1` 绑定受 `wy_skip_fractional` 控制
3. 校准阶段 `wp_viewport_set_destination` 受 `wy_skip_calib_viewport` 控制
4. 打印窗口对象 `wl_proxy` id（创建 + 销毁）
5. `hwc_open()` 保留首窗口受 `wy_keep_first_window` 控制
6. `gralloc_handler` 强制 `wl_shm` 受 `wy_force_shm` 控制

### 6.5 构建耗时（128 线程）

| 步骤 | 耗时 |
|---|---|
| `repo sync -j64`（103 GB，清华镜像） | ~13 分钟 |
| `m nothing` | 3 分 29 秒 |
| gralloc HIDL 首次编译 | ~4 分钟 |
| `hwcomposer.waydroid` 首次 / 增量 | 2 分 39 秒 / 7 秒 |

---

## 7. 设备侧当前配置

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
# 装了 exp 包之后，./knob.sh 会额外维护一段：
# >>> wy-exp-knobs >>>
# persist.waydroid.wy_xxx=1
# <<< wy-exp-knobs <<<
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
- `vendor/...`：GPU 栈 + HWC（debug 或 exp）
- `vendor/etc/init/zz-wayland-env.rc`、`...composer@2.1-service.rc`：给 composer 注入 Wayland 环境
- `vendor/etc/gralloc/gpu.xml`、`dpu.xml`：**AFBC 行已删**（linear）

> 注意：重装 `out-waydroid-mali` 会把带 AFBC 的 XML 覆盖回去，装完要再删一次 `AFBC_` 行。

---

## 8. 排障 playbook

| 层 | 一条命令 | 期望 | 不符时看什么 |
|---|---|---|---|
| 内核/设备 | `ls -l /dev/mali0 /dev/dma_heap/` | 都有，含 `system`/`linux,cma` | `dmesg \| grep -i mali` |
| 容器 | `waydroid status` | `RUNNING` | `FROZEN` → `session stop` + `restart container` |
| Android | `getprop sys.boot_completed` | `1` | logcat `lmkd`/`zygote` |
| gralloc | `getprop ro.hardware.gralloc` | `minigbm_gbm_mesa` | prop 没生效 → 查 `rootfs/vendor/waydroid.prop` |
| HAL | `lshal \| grep graphics` | allocator@4.0 + mapper@4.0 | vintf 片段没挂上 |
| 渲染 | `dumpsys SurfaceFlinger \| grep GLES` | `GLES: ARM, Mali-GPU` | 退回 llvmpipe → 查 EGL 路径 |
| 窗口 | `waydroid_hwc_wayland.log` + KWin `clientList()` | 有 `Waydroid` | 见 §4/§5 |

冻结恢复：

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0
waydroid session stop
sudo systemctl restart waydroid-container
waydroid session start &
```

---

## 9. 存疑 / 已作废的结论

| 结论 | 状态 |
|---|---|
| 「`/dev/host_binder` 不可用导致没有窗口」 | **作废**。HWC 直接连宿主 Wayland，host_binder 影响的是 host-AIDL（剪贴板/通知等） |
| 「HWC 创建窗口后自己销毁 = bug」 | **作废**。那是初始化校准窗口，`background_start=true` 时被设计性丢弃 |
| 「`waydroid.active_apps` 没设导致 closed 模式」 | **已排除**（实测为 `Waydroid`，full-ui 模式已进） |
| 「error 7 是某个协议的具体错误」 | **待定**，取决于 `waydroid_hwc_wayland.log` 里那行描述 |
| 「宿主 Mesa/zink 的 dmabuf 支持不完整」 | 只有嵌套 sway 的间接证据，KWin 未直接验证 |

---

## 10. 备选路线

| 路线 | 代价 | 说明 |
|---|---|---|
| 继续修 HWC/KWin 这一跳 | 构建机编 HWC，可能还要碰 KWin | 最接近「Waydroid + GPU」的目标 |
| 换 Android 14 镜像（LineageOS 21 + Waydroid A14） | 再拉 ~120 GB，重编 AIDL V2 gralloc | 与 Radxa A14 Mali 二进制同代；窗口问题不一定消失 |
| 原生 Android 14（U 盘 `Radxa-orion-android14-r3.4-*.img`） | 刷 Android BIOS、清空一块 ≥128 GB NVMe | 最稳，但没有 Waydroid |
| 退回软件渲染 + VNC/ADB | 零成本 | 性能差；GPU 已通，没必要退 |

---

## 11. 风险与禁忌

- **不要 `waydroid init -f`**：会重置 `waydroid.cfg`、镜像和部分 overlay。
- 改配置前备份 `waydroid_base.prop`、`lxc/waydroid/config*`。
- `Container: FROZEN` 是宿主 suspend 冻结，正常，按 §8 恢复。
- udev 可能把 `/dev/dma_heap/*` 权限重置回 0600；重跑 `out-waydroid-mali/install.sh`（幂等）。
- HWC 的 debug/exp 版都是重新编的：若与 vendor 20261022 的源码版本有差异，可能出现新问题，
  一律 `uninstall.sh` 回滚。
- 重装 `out-waydroid-mali` 会覆盖 `gpu.xml/dpu.xml` 的 AFBC 修改。
- `sudo` 密码在历史会话里出现过，交接时建议改。
- 设备节点、prop、vendor 镜像三者版本要对应（当前对应 vendor 20261022）。

---

## 12. 命令速查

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
sudo waydroid shell -- lshal | grep -iE "graphics|waydroid"
sudo waydroid shell -- dumpsys SurfaceFlinger | grep GLES:

# 窗口
waydroid show-full-ui
sudo waydroid shell -- getprop waydroid.active_apps
sudo cat /home/radxa/.local/share/waydroid/data/waydroid_hwc_wayland.log      # ★ 错误文本
sudo waydroid shell -- logcat -d | grep -E "wy-exp|wy-debug|wayland-hwc" | tail -40

# KWin 窗口（KWin 5.x 用 clientList）
cat > /tmp/wins.js <<'EOF'
var ws = workspace.clientList();
print("WINDOWCOUNT=" + ws.length);
for (var i = 0; i < ws.length; i++) print("WINDOW=" + ws[i].caption + " | " + ws[i].resourceClass);
EOF
qdbus org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript /tmp/wins.js
qdbus org.kde.KWin /Scripting org.kde.kwin.Scripting.start
journalctl --user -n 30 --no-pager | grep WINDOW

# 三个包
cd /home/radxa/Desktop/Waydroid-handover/out-waydroid-mali      && sudo ./install.sh
cd /home/radxa/Desktop/Waydroid-handover/out-waydroid-hwc-exp  && sudo ./install.sh && ./knob.sh show && ./diag.sh
sudo ./uninstall.sh
```

---

## 13. 文件索引

**U 盘（Ventoy）根目录**

| 文件 | 说明 |
|---|---|
| `Waydroid-交接文档.md` / `-v1.md` / `-v2.md` / `-v3.md` / `-v4.md` | 历史版本（`Waydroid-交接文档.md` 每次更新为最新版） |
| **`Waydroid-交接文档-v5.md`** | **本文（最新）** |
| `out-waydroid-hwc-exp.tar.gz` | 本轮实验版 HWC（213 KB，已从 U 盘回收站恢复到根目录） |
| `out-waydroid-hwc-debug.tar.gz` | 旧调试版（可删） |
| `Waydroid-HWC实验-说明.md` | 上一轮一页纸说明 |

**构建机（`/run/media/yjsp/西数sn550/android编译/`）**

| 路径 | 说明 |
|---|---|
| `aosp13/` | AOSP 13 源码树（103 GB） |
| `aosp13/vendor/cix/gralloc/` | CIX gralloc + A13 HIDL 补丁 |
| `aosp13/hardware/waydroid/hwcomposer/` | HWC 源码（wy-debug / wy-exp / `patches_exp.py`） |
| `aenv.sh` | 构建环境脚本 |
| `out-waydroid-mali/`、`out-waydroid-hwc-exp/` | 两个包的源目录（含 `source/` 补丁） |

**Orion O6**

| 路径 | 说明 |
|---|---|
| `/var/lib/waydroid/` | rootfs、overlay、lxc、prop |
| `/home/radxa/.local/share/waydroid/data/waydroid_hwc_wayland.log` | **本轮的答案文件** |
| `/var/lib/waydroid/backup-hwc-*/` | HWC 原版备份 |
| `/home/radxa/vendor-20260927.img` | 旧 vendor 备份 |
| `/home/radxa/Desktop/Waydroid-handover/` | 各产物包 + 配置备份 |
| `/usr/share/waydroid-extra/images/` | system.img / vendor.img |

---

## 14. 2026-11-03 03:10 更新：窗口已出，性能修复待重编

### 14.1 窗口成功

安装 U 盘上的 `out-waydroid-hwc-arm.tar.gz`（490,000 B，CIX ARM handle 支持）后：

```
[wy-exp] hwc_open: gtype=2 use_cix_arm=1 (wy_gralloc_gbm=0)
[wy-arm] create_buffer: fd=26 1280x720 stride=0 req_format=0x1 offset=0 byte_stride=5120
```

打开 `wy_force_shm=1` 后，KWin 出现：

```
WAYDROID_WINDOW=Waydroid|1280x720|minimized=false
```

窗口稳定、可交互；SurfaceFlinger 仍是 `GLES: ARM, Mali-GPU`。

### 14.2 性能问题

dmabuf 路径仍报：

```
wayland-hwc: [destroyed object]: error 7: importing the supplied dmabufs failed
```

根因：`create_buffer_arm()` 传给 dmabuf 的是 `h->stride`，实测为 **0**；
正确值是 **`h->plane_info[0].byte_stride = 5120`**（1280×4）。

### 14.3 性能修复补丁（待构建机重编）

已生成：

- `patches_arm_stride.py`：把两处 `h->stride` 换成 `h->plane_info[0].byte_stride`
- `README-stride-fix.md`：构建/验证步骤
- `out-waydroid-hwc-arm-stride-src.tar.gz`：以上两个文件

构建机：

```bash
cd .../aosp13/hardware/waydroid/hwcomposer
python3 patches_arm_stride.py
m -j128 hwcomposer.waydroid
```

Orion：

```bash
sudo cp .../hwcomposer.waydroid.so /var/lib/waydroid/overlay/vendor/lib64/hw/
sudo ./knob.sh clear          # 关掉 wy_force_shm
sudo systemctl restart waydroid-container
waydroid session start &
waydroid show-full-ui
```

成功标准：`[wy-arm] ... stride=5120`，`wayland-hwc` 无
`importing the supplied dmabufs failed`，KWin 出现 `Waydroid|1280x720`，
且这次是零拷贝 Mali dmabuf 路径。

### 14.4 当前交接状态

- HWC：`out-waydroid-hwc-arm` 已装（490,000 B）
- 开关：`wy_force_shm=1`（保证当前窗口可用）
- 窗口：`Waydroid|1280x720|minimized=false`
- GPU：`GLES: ARM, Mali-GPU, OpenGL ES 3.2`
- 桌面：plasmashell 用 `QT_OPENGL=software` + `WAYLAND_DISPLAY=wayland-0` 已恢复
- 原版 HWC 备份：`/var/lib/waydroid/backup-hwc-*/`
- 性能修复包：U 盘 / handover 目录的
  `out-waydroid-hwc-arm-stride-src.tar.gz`

---

## 15. 2026-11-03 03:15 性能修复完成

### 15.1 安装

- 包：`out-waydroid-hwc-arm-stride.tar.gz`（489,992 B）
- 原版/上一版备份在 `/var/lib/waydroid/backup-hwc-*/`
- `wy_force_shm` 等所有 wy-* 开关已清零
  （`./knob.sh show` 输出“无，全部默认关闭”）

### 15.2 实测结果

HWC 日志：

```
[wy-exp] hwc_open: gtype=2 use_cix_arm=1 (wy_gralloc_gbm=0)
[wy-arm] create_buffer: fd=26 1280x720 stride=5120 req_format=0x1 offset=0 byte_stride=5120
[wy-arm] create_buffer: fd=29 1280x720 stride=5120 ...
```

`wayland-hwc` 在本次运行中**没有**任何
`importing the supplied dmabufs failed`（`logcat -c` 后为空）。

KWin：

```
WAYDROID_WINDOW=Waydroid|1280x720|minimized=false
```

SurfaceFlinger：

```
GLES: ARM, Mali-GPU, OpenGL ES 3.2 v1.r49p0-00eac0.8c132d3fd50a1a12fb7d1153b74ffb32
```

### 15.3 最终状态

- 窗口：`Waydroid|1280x720`，可见、可交互
- GPU：Mali-G720 渲染
- HWC→KWin：**零拷贝 Mali dmabuf**（`stride=5120`，shm 关闭）
- `wy_force_shm=1` 仍可作为保底方案（如果以后换 KWin/驱动出问题）
- 性能修复完成，不再需要构建机追加补丁

### 15.4 相关文件

- U 盘 / handover：`out-waydroid-hwc-arm-stride.tar.gz`（489,992 B）
- 源码补丁：`source/patches/0001-arm-handle-and-stride.patch`
- 三个幂等脚本：`patches_exp.py` / `patches_arm.py` / `patches_arm_stride.py`

---

## 16. 给编译机的交接清单（2026-11-03 03:25）

> **结论：编译机功能上已经完成。**
> `out-waydroid-hwc-arm-stride` 已在 Orion 上验证：`stride=5120`、无
> `importing dmabufs failed`、KWin 窗口 `Waydroid|1280x720`、零拷贝。
> 剩下的是**可复现、可交接**，不是继续修 bug。

### 16.1 源码定版（必须）

在构建机上固定这次能工作的源码状态：

```bash
cd /run/media/yjsp/西数sn550/android编译/aosp13/hardware/waydroid
git status
git add -A
git commit -m "wy-arm-stride: CIX ARM handle + byte_stride dmabuf (working on Orion)"
git tag wy-arm-stride-20261103
git rev-parse HEAD
```

把以下信息写进最终包的 `BUILD-INFO.txt`：

- AOSP revision：`android-13.0.0_r83`
- Waydroid HWC commit：上面 `git rev-parse HEAD`
- CIX gralloc commit：`a8fe1d9`（或实际同步到的 commit）
- clang 版本（`clang --version`）
- 构建命令、编译时间、产物 size / SHA256

### 16.2 补丁顺序固化（必须）

当前能工作的顺序是：

```
patches_exp.py          # 4 个开关 + wayland 日志持久化
patches_arm.py          # CIX ARM handle 识别 + dmabuf/shm 路径
patches_arm_stride.py   # h->stride -> plane_info[0].byte_stride
```

**问题**：新构建如果只跑 `patches_arm.py`，会退回到 `stride=0`，窗口又坏。
必须至少做到其中之一：

1. 把 `patches_arm_stride.py` 的逻辑合并进 `patches_arm.py`，只留一个最终脚本；或
2. 在 README / BUILD.md 里用大字写死三步顺序，并把 `patches_arm.py` 改名成
   `patches_arm_stage1.py` 之类，防止漏跑。

推荐 1。

### 16.3 干净重建验证（必须）

不要用当前 `out/` 里的增量产物直接打包，至少做一次：

```bash
source /run/media/yjsp/西数sn550/android编译/aenv.sh
cd aosp13/hardware/waydroid/hwcomposer
# 按 §16.2 的最终补丁脚本重新打（幂等）
python3 patches_final.py        # 或 exp -> arm -> stride
m -j128 hwcomposer.waydroid

ls -l out/target/product/generic_arm64/vendor/lib64/hw/hwcomposer.waydroid.so
sha256sum out/target/product/generic_arm64/vendor/lib64/hw/hwcomposer.waydroid.so
```

验收：

- 大小 **489,992 B**（允许 ±几字节，但必须记录）
- `file`：`ELF 64-bit LSB shared object, ARM aarch64`
- `readelf -sW ... | grep -E "HIDL_FETCH|Waydroid"` 有预期符号
- 与 Orion 上已装的
  `/var/lib/waydroid/overlay/vendor/lib64/hw/hwcomposer.waydroid.so`
  SHA256 对比；如果不一致，说明构建树/补丁状态不同，先查清楚再打包

### 16.4 最终包（必须）

在 U 盘 / 工作区只保留**一个当前版**，其余标历史：

| 包 | 状态 |
|---|---|
| `out-waydroid-hwc-arm-stride.tar.gz` | **当前版**（489,992 B） |
| `out-waydroid-hwc-arm.tar.gz` | 历史（490,000 B，stride=0） |
| `out-waydroid-hwc-exp.tar.gz` | 历史（485,896 B） |
| `out-waydroid-hwc-debug.tar.gz` | 历史（485,888 B） |
| `out-waydroid-mali.tar.gz` | GPU 栈；**需要确认哪一份是 canonical** |

注意：U 盘上 02:56 的 `out-waydroid-mali.tar.gz`
（SHA256 `8094dee9...7411`）和 handover 目录里旧的一份
（`c40a49a8...059b`）**不一致**。编译机需要：

1. 确认哪一份是最终 GPU 栈（建议从当前源码重打一份）
2. 在 `MANIFEST.sha256` + `BUILD-INFO.txt` 里写死 SHA256
3. 把旧的那份删掉或改名 `*-old.tar.gz`

最终 HWC 包必须包含：

- `files/vendor/lib64/hw/hwcomposer.waydroid.so`
- `install.sh` / `uninstall.sh` / `knob.sh` / `diag.sh`
- `README.md`（最终状态，不再写 exp/arm 的“待装”）
- `source/patches/0001-arm-handle-and-stride.patch`
- `source/patches_final.py`（或三个脚本 + 顺序说明）
- `BUILD-INFO.txt`
- `MANIFEST.sha256`（所有文件，`sha256sum -c` 必须全 OK）

### 16.5 静态验收（必须）

在构建机上、不接 Orion 也能做的检查：

```bash
tar -xzf out-waydroid-hwc-arm-stride.tar.gz
cd out-waydroid-hwc-arm-stride
sha256sum -c MANIFEST.sha256
file files/vendor/lib64/hw/hwcomposer.waydroid.so
readelf -h files/vendor/lib64/hw/hwcomposer.waydroid.so | grep -E "Class|Machine"
readelf -d files/vendor/lib64/hw/hwcomposer.waydroid.so | grep NEEDED
strings files/vendor/lib64/hw/hwcomposer.waydroid.so | grep -E "wy-arm|wy-exp" | head
```

再跑一遍安装/卸载沙箱（如果构建机有 Waydroid 目录结构）：

```bash
sudo ./install.sh
sudo ./knob.sh set wy_force_shm 1
sudo ./knob.sh clear
sudo ./uninstall.sh
sudo ./uninstall.sh     # 幂等
```

检查：不残留 `wy-*` prop、不残留 overlay `.so`、不破坏 `waydroid_base.prop`。

### 16.6 文档收尾（必须）

- 把 `README.md` 从“exp/arm 待验证”改成“stride 最终版已实测”
- 删掉/标注旧结论：
  - `wy_gralloc_gbm` 不是最终修法
  - `wy_force_shm` 只是保底
  - `out-waydroid-hwc-exp` / `-arm` 是历史
- 在 `BUILD-INFO.txt` 里写清楚：
  - 源码路径、commit、AOSP revision、clang 版本
  - 三条构建命令
  - 产物 size / SHA256
  - 在 Orion 上的验收结果（`stride=5120`、窗口、无 import 错误）
- 一页 `BUILD-QUICKSTART.md`：从零到出 `.so` 的最短命令

### 16.7 可选（不影响交付）

- 给 Waydroid 上游提 issue/PR：CIX ARM handle + `plane_info[0].byte_stride`
  （对其它 ARM 板也有参考价值）
- 做 Android 14 / AIDL V2 版 gralloc+HWC（未来路线，不是现在）
- 给 KWin 的 `mali_buffer_sharing` 接上（如果以后想完全绕开 dmabuf 导入）

### 16.8 编译机验收清单

| 项 | 通过标准 |
|---|---|
| 源码定版 | git commit/tag + AOSP revision 记录在 BUILD-INFO |
| 补丁顺序 | 新构建只需一条命令/一个脚本，不会漏 stride |
| 干净重建 | `.so` 489,992 B 左右，SHA256 与 Orion 已装版本一致 |
| 最终包 | `sha256sum -c MANIFEST` 全 OK，旧包标历史 |
| 静态检查 | aarch64、符号/依赖正确、无绝对构建路径 |
| 安装/卸载 | 沙箱往返幂等，无残留 prop/文件 |
| 文档 | README/BUILD-INFO/QUICKSTART 一致，不再出现过时结论 |

---

## 17. 最终包验收（2026-11-03 03:30，编译机已交回）

### 17.1 HWC 最终包

`out-waydroid-hwc-arm-stride.tar.gz`（228,977 B）内容：

- `files/vendor/lib64/hw/hwcomposer.waydroid.so`：**489,992 B**
  - SHA256 `27356baab5758eaddcdce678eaa9c1916f6a87933cd5b1b97ba8b04aaf2d05b5`
  - **与 Orion 上已装版本完全一致**（无需重装）
- `BUILD-INFO.txt`：
  - AOSP `android-13.0.0_r83`
  - upstream HWC `a575cfc12ab79a122844218f2c6df5bd208cca0`
  - 本机快照 `b8aab8f2...`，tag `wy-arm-stride-20261103`
  - CIX gralloc `a8fe1d9`
  - clang 14.0.6 (r450784d)，aarch64-linux-android33
  - 干净重建验证：删除 intermediates 后重编，SHA256 一致
- `BUILD-QUICKSTART.md`：三步构建 + 打包
- `source/patches_final.py`：一条命令从干净上游复现（幂等）
- `MANIFEST.sha256`：`sha256sum -c` 全 OK

### 17.2 Mali GPU 最终包

`out-waydroid-mali.tar.gz`（21,326,837 B）：

- 内含 `BUILD-INFO.txt`、`README.md`、`HANDOVER.md`
- `MANIFEST.sha256` 18 项全 OK
- 以 **包内 MANIFEST 为准**；tarball 自身 SHA256 会因打包时间变化，
  内容一致即可
- 当前 Orion 已安装的 GPU 栈与 `out-waydroid-mali` 的 `vendor/` 内容一致

### 17.3 编译机 §16 待办完成情况

| §16 项 | 状态 |
|---|---|
| 源码定版（commit/tag + BUILD-INFO） | ✅ `wy-arm-stride-20261103` |
| 补丁顺序固化（`patches_final.py`） | ✅ 已提供，README 写死“只用 final” |
| 干净重建验证 | ✅ sha256 与安装版一致 |
| 最终包收口（MANIFEST/BUILD-INFO） | ✅ 两个包都有 |
| 静态验收（aarch64/符号/依赖） | ✅ BUILD-INFO 记录 |
| 文档收尾（README/BUILD-QUICKSTART） | ✅ 最终状态，不再写 exp/arm 待装 |
| 可选上游 PR | 未做，不影响交付 |

### 17.4 最终状态

- 窗口：`Waydroid|1280x720`，可见、可交互
- GPU：`GLES: ARM, Mali-GPU, OpenGL ES 3.2`
- HWC→KWin：零拷贝 Mali dmabuf，`stride=5120`，无
  `importing the supplied dmabufs failed`
- 开关：全关（`./knob.sh show` 输出“无”）
- 已装 HWC SHA256：`27356baa...05b5`
- 交接包：U 盘 / handover 目录的
  `out-waydroid-hwc-arm-stride.tar.gz` + `out-waydroid-mali.tar.gz`

### 17.5 还剩的验证（可选，不影响交接）

- 重启后桌面 + Waydroid 窗口恢复流程（当前配置已写，未做整机重启验证）
- 音频输出/输入、剪贴板、输入法
- 长时间运行稳定性、视频帧率
- adb 重新连接

这些属于使用层验证，不是编译机/驱动层的未完成项。
