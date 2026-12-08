# Waydroid on Radxa Orion O6 — 折腾记录与交接文档

- 日期：2026-11-02，2026-11-03 更新
- 机器：Radxa Orion O6（CIX P1，12 核 Cortex-A720/A520，Mali-G720，15 GB RAM，238 GB NVMe）
- 系统：Debian 12 bookworm arm64，KDE Plasma 5.27 Wayland
- 目的：在 Debian 里用 Waydroid 跑 Android，并尽量用上核显（Mali）
- 结论先说：**Waydroid 1.6.3 已装好，Android 13 能启动到 Launcher；
  2026-11-03 用 x86 构建机编译的 CIX gralloc 已把 Mali GPU 跑通
  （SurfaceFlinger GLES = ARM Mali-GPU），但宿主窗口仍未出现，目前是 headless。**

---

## 1. 这台机器的关键事实（决定了一切）

- 内核：`6.6.89-6-sky1`，CIX 板级内核
- Mali GPU：
  - 设备是 `/dev/mali0`（misc 设备，kbase 驱动）
  - **没有 DRM render node**
  - `/dev/dri/renderD128~132` 全部是 `linlondp` 显示控制器，不是 Mali
- 内核 `CONFIG_PSI_DEFAULT_DISABLED=y`，`/proc/pressure` 不存在 → Android 的 lmkd 起不来
- 显示：KDE Plasma Wayland，KWin 用 `KWIN_COMPOSE=O2ES` 走原生 GLES；Mesa zink 只在部分 Qt 程序里用
- NVIDIA TITAN V 只做计算（语音合成），**不参与显示，也没用于 Waydroid**

这些事实导致：

1. Waydroid 的 `gralloc.gbm` 无法在 linlondp 上分配 `ABGR8888`，SurfaceFlinger 直接 abort
2. 只能用 `gralloc.default`（ashmem）+ Mesa **llvmpipe 软件渲染**
3. 软件渲染能启动，但 Waydroid 的宿主窗口通道（`/dev/host_binder`、host-AIDL）不可用，
   窗口出不来；`screenrecord` 也取不到流

> **转折（2026-11-03）**：用 x86 构建机把 CIX gralloc 编成 Android 13 的 HIDL 4.0 HAL，
> 已经让 SurfaceFlinger 用上 Mali GPU；上面的“只能用 llvmpipe”已被绕过。
> 但宿主窗口仍缺 `IWaydroidDisplay` 服务，详见第 11 节。

---

## 2. 当前状态（交接时）

| 项目 | 状态 |
|---|---|
| Waydroid 主程序 | **1.6.3**（GitHub latest 1.6.3，2026-05-28；仓库最高也是 1.6.3） |
| Android 镜像 | system `20260927 GAPPS arm64_only`；vendor **`20261022 MAINLINE arm64_only`**（旧版备份 `/home/radxa/vendor-20260927.img`） |
| Android 版本 | 13 / LineageOS 20 |
| 容器/Session | 可能显示 `Container: FROZEN`（宿主挂起导致），需要重启 |
| 启动结果 | `sys.boot_completed=1`，Launcher/SystemUI 正常，IP `192.168.240.112` |
| 显示 | **没有宿主窗口**；HWC 已连上 Wayland，会创建 `xdg_toplevel("Waydroid")`，但随后销毁，KWin 不显示 |
| GPU | **Mali GPU 已启用**（SurfaceFlinger GLES = ARM Mali-GPU；CIX gralloc + Radxa Mali 用户态） |
| adb | 已装 adb 34；目前 `adb devices` 为空，先用 `sudo waydroid shell` |

### 卡住/冻结时恢复

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0

waydroid session stop
sudo systemctl restart waydroid-container
waydroid session start &

# 验证
waydroid status
sudo waydroid shell -- getprop sys.boot_completed
```

---

## 3. 已安装的软件与镜像

### 3.1 软件包

- `waydroid 1.6.3`（repo.waydro.id bookworm）
- `lxc 5.0.2`
- `python3-gbinder 1.3.1`、`libgbinder 1.1.45`、`libglibutil`
- `adb 34.0.5`（bookworm-backports）
- `android-sdk-libsparse-utils`（backports，只有 simg2img，没有 lpunpack）
- `weston`（试过嵌套合成器，后端不支持，没用上）

### 3.2 Android 镜像

来自 U 盘（未重新下载）：

```
lineage-20.0-20260927-GAPPS-waydroid_arm64_only-system.zip   SHA256 29bf7d8b...728d
lineage-20.0-20260927-MAINLINE-waydroid_arm64_only-vendor.zip SHA256 bd502c53...ef0a
```

解压到：

```
/usr/share/waydroid-extra/images/system.img   2.5G
/usr/share/waydroid-extra/images/vendor.img   225M
```

> system 是官方 OTA 最新；vendor 已有 20261022（77 MB），但 SourceForge 只有 60–100 KB/s，
> 且 `waydroid init -f` 会重置配置，所以没在线更新。

---

## 4. 为了让软件渲染能跑，改了哪些东西

### 4.1 `/var/lib/waydroid/waydroid_base.prop`

```ini
ro.adb.secure=0
ro.debuggable=0
gralloc.gbm.device=/dev/dri/renderD128
debug.stagefright.ccodec=0
ro.hardware.gralloc=default
ro.hardware.egl=mesa
ro.hardware.camera=v4l2
ro.opengles.version=196610
waydroid.updater.disabled=true
waydroid.tools_version=1.6.3
ro.vndk.lite=true
debug.sf.nobootanimation=1
```

关键：`gralloc.default` + `egl=mesa`（llvmpipe），跳过开机动画。
备份：`/var/lib/waydroid/waydroid_base.prop.bak`、`.bak2`。

### 4.2 `/var/lib/waydroid/waydroid.cfg` 的 `[properties]`

```ini
[properties]
persist.waydroid.width = 1280
persist.waydroid.height = 720
```

Android 内部还设置了 `wm size 1280x720`、`wm density 160`、`hide_error_dialogs=1`。

### 4.3 LXC 配置

`/var/lib/waydroid/lxc/waydroid/config`：

```ini
lxc.mount.auto = cgroup:mixed sys:ro proc
lxc.environment = WAYLAND_DISPLAY=/run/xdg/wayland-0
lxc.environment = XDG_RUNTIME_DIR=/run/xdg
```

`config_nodes` 增加：

```ini
lxc.mount.entry = /dev/dri dev/dri none bind,create=dir,optional 0 0
lxc.mount.entry = /run/user/1000 run/user/1000 none bind,create=dir,optional 0 0
```

> `cgroup:mixed` 是为了修 Android 13 在 cgroup v2 下 `createProcessGroup ... Read-only file system` 的问题。

### 4.4 lmkd stub（因为 PSI 被内核禁用）

真 lmkd 会因为没有 `/proc/pressure/memory` 直接退出，AMS 一直 `Failed to connect to lmkd`，
导致 boot 卡住/ANR。解决：

- `/var/lib/waydroid/overlay/system/etc/init/lmkd.rc`：去掉了 `critical`
- `/var/lib/waydroid/overlay/system/bin/lmkd`：自己编译的 **静态 stub**，
  监听 init 传进来的 socket，让 AMS 能 connect

源码在 `Desktop/Waydroid-handover/lmkd_stub.c`：

```c
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
int main(void) {
    const char *e = getenv("ANDROID_SOCKET_lmkd");
    if (!e) return 1;
    int fd = atoi(e);
    if (fd < 0) return 1;
    listen(fd, 16);
    for (;;) {
        int c = accept(fd, NULL, NULL);
        if (c >= 0) {
            static int keep[64];
            static int n = 0;
            if (n < 64) keep[n++] = c;
        } else {
            usleep(100000);
        }
    }
}
```

编译：

```bash
gcc -O2 -static -s -o lmkd_stub lmkd_stub.c
sudo cp lmkd_stub /var/lib/waydroid/overlay/system/bin/lmkd
sudo chmod 0755 /var/lib/waydroid/overlay/system/bin/lmkd
```

> 这是权宜之计：没有 low memory killer。机器 15 GB 内存，轻量使用没问题。
> 想恢复真 lmkd：内核 cmdline 加 `psi=1` 重启，然后删掉 overlay 里的 lmkd/rc。

### 4.5 其他 overlay（可能残留）

- `/var/lib/waydroid/overlay/system/etc/init/vendor.waydroid.task@1.0-service.rc`
  （给 task 服务加 WAYLAND 环境，实际未解决窗口问题，可删）

---

## 5. 尝试过的路线与结果

### A. 标准 GBM/GPU 路径（失败）

默认 `ro.hardware.gralloc=gbm`、`gralloc.gbm.device=/dev/dri/renderD128`：

```
Abort message: 'output buffer not gpu writeable'
```

原因：linlondp DRM 不支持 Waydroid 要的 ABGR8888 GBM BO。

### B. gralloc.default + llvmpipe（成功启动，但没有窗口）

- `ro.hardware.gralloc=default`、`ro.hardware.egl=mesa`
- SurfaceFlinger 不再崩，Android 启动到 Launcher
- 但 KWin 窗口列表里没有 Waydroid 窗口
- Android 日志：

```
Waydroid: host binder driver /dev/host_binder unavailable; host-AIDL passthrough disabled
```

`waydroid show-full-ui` 只设置 `waydroid.active_apps`，不自己建窗口；
`/dev/host_binder` 在这套内核/Waydroid 1.6.3 里不存在，窗口通道起不来。
`screenrecord` 也取不到画面流，`screencap` 一张要几十秒。

### C. 提取 Radxa 官方 Android 14 的 Mali 驱动塞进 Waydroid（失败，已回滚）

来源：`Radxa-orion-android14-r3.4-20251127-gpt.img` 的 `vendor_a` 分区
（自写 LP 解析器从 `super` 提取，334 MB ext4，`Desktop/Waydroid-handover/vendor_a.img`）。

移植内容：

- `libGLES_mali.so`（47 MB）+ `libEGL_mali.so` / `libGLESv2_mali.so` 软链
- `vulkan.mali.so`、`arm.mali.platform-V2-ndk.so`
- `android.hardware.graphics.allocator-V2-ndk.so`、`allocator-V2-arm.so`
- `mapper@4.0.so`、`common-V5-ndk.so`、`arm.graphics-V5-ndk.so`
- `libdmabufheap.so`、`libgralloctypes.so`
- `allocator-service` + init rc
- 设置 `ro.hardware.egl=mali`、`ro.hardware.vulkan=mali`，绑 `/dev/mali0`

结果：

1. 缺 `common-V5`、`arm.graphics-V5` → 补上后 `libGLES_mali.so` 能加载
2. 缺 mapper 服务 → 加 rc 启动 `vendor.graphics.allocator-4-0`（minigbm HIDL mapper）
3. 仍然失败：

```
mali_config_interface: Buffer handle is NULL
Abort message: 'output buffer not gpu writeable'
```

根因：SurfaceFlinger 的 buffer 来自 Waydroid 的 `gralloc.default`（ashmem），
没有 Mali 原生 handle；Mali EGL 需要 GPU 可写的 gralloc（Radxa 的 AIDL V2 allocator），
而 Android 13 的 SF 用 HIDL 4.0 allocator/mapper，两代 HAL 接不上。

已回滚：删 overlay 的 Mali 文件、恢复 `waydroid_base.prop`、去掉 `/dev/mali0` 绑定。
回滚后软件渲染仍能 `sys.boot_completed=1`。

### D. 官方 Android 14 镜像直接“用一下”（不可行）

`Radxa-orion-android14-r3.4-20251127-gpt.img`（2.69 GB）：

- GPT 分区：`dtbo`、`boot`、`init_boot`、`vendor_boot`、`super`(2.1G)、`userdata`(134G)
- `boot_a` 内核：Linux 6.1.44-cix-build+，Android 14
- **这是整机原生 Android 系统盘镜像，不是 Waydroid 镜像**
- 官方要求：先刷 **Android BIOS V1.0.0**，装到 **≥128 GB NVMe 的前面 M.2 2280 插槽**，
  安装会清空整块盘
- Waydroid 不能 import 它；它的 `super` 里也没有 Waydroid 的宿主 HAL

### E. 下载源码编译驱动（源码有，但本机编不了）

CIX 开源了 GPU 相关代码（GitLab `cix-android14`）：

- [gralloc](https://gitlab.com/cix-android14/gralloc)：ARM Mali gralloc（Apache-2.0），已 clone 到 `Desktop/Waydroid-handover/cix_gralloc`
- [gpu_kernel](https://gitlab.com/cix-android14/gpu_kernel)：Mali kbase 内核驱动
- [cix_proprietary](https://gitlab.com/cix-android14/cix_proprietary)：Mali 用户态**二进制**（libGLES_mali 等）

`./configure` 可运行，默认 `Gralloc 4.x + AIDL 1.x`；支持 `ANDROID_13=y` 配置。
但构建需要：

- 完整 **AOSP 源码树**（官方建议 ≥400 GB 磁盘、≥32 GB RAM）
- **x86_64 主机**（AOSP 预编译工具是 x86_64；ARM64 主机不支持）
- 这台 Orion O6 只有 155 GB 空闲、15 GB RAM、ARM64，**编不了**

即使编出来，CIX 源码是 Android 14/AIDL V2 路线，Waydroid 是 Android 13/HIDL 4.0，
还需要移植；Mali EGL 用户态闭源，只有二进制。

---

## 6. 交接：换一台机器后可以怎么做

### 方案 1：保留软件渲染 Waydroid（最快）

把镜像和配置搬过去：

```text
/usr/share/waydroid-extra/images/system.img
/usr/share/waydroid-extra/images/vendor.img
/var/lib/waydroid/waydroid_base.prop
/var/lib/waydroid/waydroid.cfg
/var/lib/waydroid/lxc/waydroid/config
/var/lib/waydroid/lxc/waydroid/config_nodes
/var/lib/waydroid/overlay/  (lmkd stub + lmkd.rc)
```

步骤：

1. 装 `waydroid`（repo.waydro.id）、`lxc`、`python3-gbinder`
2. 复制 `system.img`/`vendor.img` 到 `/usr/share/waydroid-extra/images/`
3. 复制上述配置（注意路径、canonical 主机名、用户 uid=1000；`/run/user/1000` 绑定要对应）
4. 重新编译 lmkd stub（`Desktop/Waydroid-handover/lmkd_stub.c`），放到 overlay
5. `sudo systemctl restart waydroid-container && waydroid session start &`
6. `sudo waydroid shell -- getprop sys.boot_completed` 应为 1
7. `adb connect 192.168.240.112:5555`

> 注意：`waydroid init -f` 会重置 `waydroid.cfg` 和部分配置；换机后不要随便 init。

### 方案 2：在 x86_64 构建机上编 CIX gralloc（有机会，不保证）

硬件：x86_64 Linux（Ubuntu 22.04），**500 GB SSD**，**32 GB RAM**（16 GB + swap 勉强）。

1. 拉 AOSP 13：`android-13.0.0_rXX`
2. 把 `cix_gralloc` 放到 `vendor/arm/gralloc`（或 `vendor/cix/gralloc`）
3. 在 AOSP 环境里：
   ```bash
   source build/envsetup.sh
   lunch <target>
   cd vendor/arm/gralloc
   ANDROID_13=y ./configure
   ```
4. 在 device.mk 加 `PRODUCT_PACKAGES += gralloc.default`（或对应 Android 13 target）
5. `m gralloc.default` / `m android.hardware.graphics.allocator@4.0-service`
6. 把产物 `gralloc.*.so`、allocator/mapper 服务复制到 Waydroid vendor overlay
7. 配 `ro.hardware.gralloc=<name>`、`ro.hardware.egl=mali`，绑 `/dev/mali0`
8. 启动验证；失败就看 `logcat` 的 `Gralloc4`、`mali_config_interface`、`IMapper`

风险：Android 13/14 HAL 代际、Mali EGL 二进制兼容、Waydroid HWC buffer 共享，
都可能让最后一步失败；这是研究性尝试，不是成熟方案。

### 方案 3：原生 Android（最稳，但破坏性）

- 官方 Android 14 镜像：`Radxa-orion-android14-r3.4-20251127-gpt.img`（U 盘里）
- 先刷 **Android BIOS V1.0.0**（`O6-BIOS-V1.0.0.zip`）
- 装到 **独立 ≥128 GB NVMe**（前面 M.2 2280 插槽），保留 Debian 盘
- 通过 BIOS 启动项切换
- 这样 Mali GPU/显示/视频都是原生驱动，性能正常

参考：[Radxa 下载页](https://docs.radxa.com/en/orion/download)、
[Android Quick Start](https://docs.radxa.com/en/orion/o6n/android/quickly-start)

---

## 7. 需要带走的文件清单

在本机：

```text
/home/radxa/Waydroid-安装说明.md                  # 详细安装/配置记录
/home/radxa/Desktop/Waydroid-交接文档.md            # 本文
/home/radxa/Waydroid-桌面截图.png                   # Android Launcher 截图（800x600）
/home/radxa/Desktop/Waydroid-handover/
    lmkd_stub.c
    lmkd_stub
    lp_extract.py
    vendor_a.img            # 334 MB，Radxa vendor 分区（已提取）
    cix_gralloc/            # CIX gralloc 源码（1.7 MB）
    install_waydroid.sh
    android_launcher.png    # Android 桌面截图
    configs/                # waydroid_base.prop / waydroid.cfg / lxc config / lmkd stub
```

U 盘（Ventoy）：

```text
Radxa-orion-android14-r3.4-20251127-gpt.img        # 官方 Android 14 原生镜像
lineage-20.0-20260927-GAPPS-waydroid_arm64_only-system.zip
lineage-20.0-20260927-MAINLINE-waydroid_arm64_only-vendor.zip
waydroid-arm64only-links.txt
```

如果只搬 Waydroid，最少带：两个 Android 镜像 + `waydroid_base.prop` + `waydroid.cfg` +
`lxc/config*` + overlay 的 lmkd 文件。

---

## 8. 常用命令速查

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0

waydroid --version
waydroid status
waydroid session start &
waydroid session stop

sudo systemctl restart waydroid-container
sudo waydroid shell -- getprop sys.boot_completed
sudo waydroid shell -- wm size 1280x720
sudo waydroid shell -- wm density 160

adb connect 192.168.240.112:5555
adb devices
adb install xxx.apk
adb exec-out screencap -p > /tmp/shot.png

# KWin 窗口列表（确认有没有 Waydroid 窗口）
cat > /tmp/wins.js <<'EOF'
var ws = workspace.windowList();
print("WINDOWCOUNT=" + ws.length);
for (var i=0;i<ws.length;i++) print("WINDOW=" + ws[i].caption);
EOF
qdbus org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript /tmp/wins.js
qdbus org.kde.KWin /Scripting org.kde.kwin.Scripting.start
```

---

## 9. 风险与注意事项

- **sudo 密码在会话里出现过，换机前务必改密码。**
- 桌面 `plasmashell` 崩溃是另一个问题（缺 `qml-module-org-kde-pipewire` + zink/EGL），
  跟 Waydroid 无关，别混在一起排查。
- 不要对当前机器执行官方 Android 镜像的刷写：会清空 NVMe 和 Debian。
- 刷 Android BIOS 有变砖风险，按 Radxa 文档操作。
- `waydroid init -f`、`waydroid upgrade` 会重置现有配置；改过的文件先备份。
- 软件渲染下 Android 很慢，只适合轻量应用；`screencap` 都可能几十秒。

---

## 10. 参考

- Radxa Orion 下载：[https://docs.radxa.com/en/orion/download](https://docs.radxa.com/en/orion/download)
- Radxa Android Quick Start：[https://docs.radxa.com/en/orion/o6n/android/quickly-start](https://docs.radxa.com/en/orion/o6n/android/quickly-start)
- Waydroid 官网：[https://waydroid.org](https://waydroid.org)
- Waydroid GitHub：[https://github.com/waydroid/waydroid](https://github.com/waydroid/waydroid)
- CIX 开源 gralloc：[https://gitlab.com/cix-android14/gralloc](https://gitlab.com/cix-android14/gralloc)
- CIX gpu_kernel：[https://gitlab.com/cix-android14/gpu_kernel](https://gitlab.com/cix-android14/gpu_kernel)
- CIX proprietary：[https://gitlab.com/cix-android14/cix_proprietary](https://gitlab.com/cix-android14/cix_proprietary)

---

## 11. 2026-11-03 更新：x86 构建机产物已装，Mali GPU 跑通

U 盘上的 `out-waydroid-mali.tar.gz`（21 MB）已复制到
`Desktop/Waydroid-handover/out-waydroid-mali.tar.gz`，`sha256sum -c MANIFEST.sha256`
全部通过，已用 `install.sh` 安装。

### 11.1 结果：GPU 成功

- `sys.boot_completed=1`
- `ro.hardware.gralloc=minigbm_gbm_mesa`
- `ro.hardware.egl=mali`
- `dumpsys SurfaceFlinger`：

```
GLES: ARM, Mali-GPU, OpenGL ES 3.2 v1.r49p0-00eac0.8c132d3fd50a1a12fb7d1153b74ffb32
```

- `logcat` 里 `mali_gralloc` 正在分配 AFBC/TILED buffer：

```
I mali_gralloc: Final selected format ... usage=TEXTURE + RENDER + HWC ...
```

- `lshal`：`android.hardware.graphics.allocator@4.0`、`mapper@4.0` 都在，
  allocator 的 `-arm` 实现已加载。

**结论：CIX gralloc + Radxa Mali 用户态在 Android 13 上跑通了，SurfaceFlinger 已用 Mali 渲染。**

### 11.2 仍未解决：宿主窗口

KWin 的 `clientList` 仍然只有 4 个窗口（Plasma/Desktop/Konsole/Firefox），
没有 Waydroid。Android 侧日志：

```
vendor.waydroid.display@1.0::IWaydroidDisplay/default is not registered
hwservicemanager: Tried to start ... as a lazy service, but was unable to
```

`system_server` 每秒重试，说明 **display HAL 服务缺失**。
镜像里只有 `vendor.waydroid.display@1.x.so`（接口）和实现 `hwcomposer.waydroid.so`，
没有 `vendor.waydroid.display@1.x-service` 可执行文件；`/dev/host_binder` 也不存在。

这是**窗口/宿主通道**的问题，和 GPU 无关；很可能这个 20260927 镜像期望更新的
host Waydroid（host-AIDL/display）或更新的 vendor 镜像。

### 11.3 现在怎么用

- GPU 已经可用：`screencap`、3D/视频渲染会走 Mali；
- 但还没有窗口，仍然只能 `sudo waydroid shell`；adb 目前 `adb devices` 为空，
  可先 `waydroid shell` 操作；
- 下一步可以试：把 vendor 升到 **20261022**（77 MB，可能带 display 服务），
  或用 VNC/ADB 做画面；
- 安装/回滚：

```bash
cd Desktop/Waydroid-handover/out-waydroid-mali
sudo ./install.sh
sudo ./uninstall.sh
```

> 注意：`install.sh` 会改 `waydroid_base.prop`、`config_nodes`，并 chmod `/dev/mali0`
> 和 `/dev/dma_heap/*`；`uninstall.sh` 可还原。GPU 已确认工作，不建议随意卸载。

### 11.4 vendor 20261022 升级结果（2026-11-03）

- 下载：`aria2c -x16` 走 SourceForge 直连，**26 MiB/s**，77,356,908 B；
  zip 内 `vendor.img` 235,610,112 B。
- 已替换 `/usr/share/waydroid-extra/images/vendor.img`，
  `vendor_datetime=1792665099`；旧版备份在 `/home/radxa/vendor-20260927.img`。
- 启动 `sys.boot_completed=1`，GPU 仍是 Mali：
  `GLES: ARM, Mali-GPU, OpenGL ES 3.2 ...`。
- **display/window HAL 现在注册了**：
  - `vendor.waydroid.display@1.0/1.1`、`window@1.0/1.1` 在 `lshal` 里都是 `Y`
  - 由 `android.hardware.graphics.composer@2.1-service` 进程注册
  - 不再报 `IWaydroidDisplay is not registered`
- 但 KWin 仍然没有 Waydroid 窗口；composer 进程只有 2 个 binder socket，
  **没有 Wayland socket**，说明 HWC 没连上 Wayland 合成器。
- 为 composer 加了全局 `export`（`zz-wayland-env.rc`），env 已生效，
  但 HWC 仍未建立 Wayland 连接。
- 结论：vendor 20261022 解决了 display HAL 注册，**没有解决窗口**；
  还差 host 侧 window/display 服务，或 HWC 的 Wayland surface 创建。

新增的实验文件（可删）：

```
/var/lib/waydroid/overlay/vendor/etc/init/zz-wayland-env.rc
/var/lib/waydroid/overlay/vendor/etc/init/android.hardware.graphics.composer@2.1-service.rc
```

回滚 vendor：

```bash
waydroid session stop
sudo systemctl stop waydroid-container
sudo cp /home/radxa/vendor-20260927.img /usr/share/waydroid-extra/images/vendor.img
sudo sed -i 's/^vendor_datetime = .*/vendor_datetime = 0/' /var/lib/waydroid/waydroid.cfg
sudo systemctl start waydroid-container
```

### 11.5 继续修：HWC 已连上 Wayland，窗口创建后又被销毁

在 composer 上加 wrapper 把 `WAYLAND_DEBUG=1` 输出到 `/data/hwc-wayland.log` 后，
确认 HWC **确实连上了 Wayland**，并且：

1. 创建 `wl_surface` + `xdg_toplevel`，标题/app_id = `"Waydroid"`
2. KWin 回 `xdg_toplevel.configure(1920, 1036)`，HWC `ack_configure`
3. 创建 `wp_fractional_scale`、1x1 shm 背景 buffer，`attach` + `commit`
4. 随后 HWC 自己 `xdg_toplevel.destroy` / `xdg_surface.destroy` / `wl_surface.destroy`
5. KWin 里始终没有映射出窗口，HWC 侧也没有新 buffer attach

同时做了：

- 删掉 `gpu.xml`/`dpu.xml` 里的所有 `AFBC_` 能力，强制 **linear RGBA_8888**
  （日志已确认 `alloc_format=RGBA_8888 + Datatype: UNORM`，不再是 AFBC）
- 试过 `persist.waydroid.use_subsurface=false`、`no_background_subsurface=true`、
  `multi_windows=true/false`，都没有让窗口留下
- 试过嵌套 **sway**：
  - pixman 渲染器不能 import dmabuf
  - gles2 渲染器直接崩：`Failed to query number of dmabuf formats`，
    随后 `wlr_linux_dmabuf_v1 feedback_compile` 断言失败
  - 说明宿主的 Mesa/zink EGL 对 Mali dmabuf 支持不完整

**当前结论**：GPU 已通，display/window HAL 已注册，HWC 也能建 Waydroid 顶层窗口；
但窗口在 attach 后立刻被 HWC 销毁，KWin 不映射。剩下的是 **HWC 窗口生命周期**
或 **宿主 EGL/dmabuf 兼容性**，不是 Waydroid 安装问题。

调试 wrapper 已删除，`/vendor/etc/init/zz-wayland-env.rc` 和
`android.hardware.graphics.composer@2.1-service.rc` 保留（只做 Wayland env export）。
`gpu.xml`/`dpu.xml` 里已去掉 AFBC 行；要恢复 AFBC 可从
`out-waydroid-mali.tar.gz` 的 `files/vendor/etc/gralloc/` 重新解出。

当前稳定状态：`sys.boot_completed=1`，`GLES: ARM, Mali-GPU, OpenGL ES 3.2`，无窗口。

### 11.6 HWC 调试版结论（2026-11-03 02:1x）

构建机编了 `out-waydroid-hwc-debug.tar.gz`（211 KB，`hwcomposer.waydroid.so` 485,888 B，
只加 `[wy-debug]` 日志，逻辑不变），已在 Orion 上验证 MANIFEST 并安装到 overlay。
原版备份：`/var/lib/waydroid/backup-hwc-20261103-021315/`。

安装后 `waydroid show-full-ui` 能正常把 `waydroid.active_apps` 设成 `Waydroid`，
HWC 日志明确显示：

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

KWin 侧同步记录：

```
kwin_wayland_wrapper: error in client communication (pid ...)
```

**结论（更新）**：

- 不是 `active_apps` 属性问题：它已经是 `Waydroid`，HWC 也进了 full-ui 模式
- 不是初始化校准窗口：`calibrating=0`，是真正的 UI 窗口
- 真正的问题是 **HWC 建出 `xdg_toplevel("Waydroid")` 后，KWin 以 Wayland
  protocol error（object 0, code 7）断开连接**，窗口来不及映射
- 头号嫌疑：`wp_fractional_scale_v1` / `wp_viewporter` / dmabuf buffer 导入
  （之前嵌套 sway 的 `Failed to query number of dmabuf formats` 也指向宿主 EGL 的 dmabuf 支持）

调试用的 composer wrapper（`WAYLAND_DEBUG`）已删除；调试版 HWC 仍留在 overlay 里，
可以继续抓日志。回滚：

```bash
cd Desktop/Waydroid-handover/out-waydroid-hwc-debug   # 或包解压目录
sudo ./uninstall.sh
```

当前状态：`boot=1`，`GLES: ARM, Mali-GPU`，`active_apps=Waydroid`，窗口仍未映射。
