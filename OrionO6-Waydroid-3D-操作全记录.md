# Radxa Orion O6 / Waydroid 3D 全操作记录

- **生成时间**：2026-11-05 23:0x（Asia/Shanghai）
- **机器**：Radxa Orion O6，CIX P1，Mali-G720，Debian 12 arm64，KDE Plasma 5.27 Wayland
- **目标**：让 Waydroid（Android 13）里的 3D / AnTuTu 3D 正常显示并出分
- **当前结论**：窗口、Mali 2D、零拷贝 HWC 正常；AnTuTu 拿到了 **1,395,336（GPU 0）**；**AnTuTu 3D 仍黑屏**，根因是 Unreal shader 需要 Mali 驱动未暴露的 `VK_EXT_shader_viewport_index_layer`。
- **脚本目录**：`/home/radxa/Desktop/ARM/scripts/`

> 这不是一份“已成功”的 3D 结案文档，而是一份可复现的操作记录：哪些修好了、哪些没修好、证据是什么、下一步怎么做。

---

## 0. 一句话结果

| 项目 | 状态 |
|---|---|
| Waydroid 启动 / KWin 窗口 | 可用（检查时容器可能 STOPPED，启动见 §6） |
| SurfaceFlinger GLES | `ARM, Mali-GPU, OpenGL ES 3.2` |
| HWC 零拷贝 dmabuf | 正常（最终 HWC SHA256 `27356baa…05b5`） |
| 外置存储 `/storage/emulated/0` | 已修复挂载 |
| AnTuTu 主程序 | 已安装 |
| AnTuTu CPU/MEM/UX | **1,395,336** |
| AnTuTu GPU | **0**（3D 未出帧） |
| AnTuTu 3D | 加载画面后黑屏，`seasons_on_fps=0.0` |
| Android 14 Waydroid 镜像 | 未完成，构建机被关闭 |

---

## 1. 环境

| 项 | 值 |
|---|---|
| 设备 | Radxa Orion O6，CIX P1，12 核，Mali-G720，15 GB |
| 系统 | Debian 12 bookworm arm64，内核 `6.6.89-6-sky1` |
| 桌面 | KDE Plasma 5.27 Wayland / KWin |
| GPU | `/dev/mali0`；无 DRM render node；`/dev/dri/renderD128..` 是 linlondp |
| Waydroid | 1.6.3，Android 13 / LineageOS 20 |
| system | `20260927 GAPPS arm64_only` |
| vendor | `20261022 MAINLINE arm64_only` |
| 关键限制 | 内核无 `/dev/sw_sync`；`CONFIG_PSI_DEFAULT_DISABLED=y` |

环境变量：

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0
```

---

## 2. 问题演进

最初只是 AnTuTu 安装失败，后来逐步发现：

1. 安装 284MB APK 会卡死/重启 `system_server`；
2. 外置存储 `emulated;0` 是 `unmountable`；
3. 3D 插件黑屏，GPU 分 0；
4. 修了 Vulkan ICD、R8、HWC、OBB 后，HWC 确实收到 3D layer 并 commit，但 Unreal 仍输出黑帧；
5. 用 Khronos validation layer 抓到 shader 错误；
6. 尝试伪造扩展、lavapipe、A14 源码构建，均未最终成功。

---

## 3. 操作时间线

### 3.1 AnTuTu 安装与 lmkd 死锁

**现象**

- `adb install` / `pm install` 284MB APK 长时间无输出；
- `system_server` 出现 `DeadSystemException` / `DEAD_OBJECT`；
- `dumpsys window` 里 Activity 永远 `mCurrentFocus=null`。

**根因（用 `kill -3 system_server` 抓 Java 栈）**

`system_server` 的 `jobscheduler.bg` 线程卡在：

```
LmkdConnection.write
  -> LocalSocketImpl.writeba_native
    -> sendmsg
```

持有 `ActivityManagerProcLock`，主线程被阻塞，所有新 App 启动卡死。

**修法**

旧 lmkd stub 只 `accept()` 不读 socket，缓冲区满后 `sendmsg` 永久阻塞。  
改成每个连接起 reader 线程持续 `read()` 排空：

```c
static void *reader(void *arg) {
    int fd = (int)(long)arg;
    char buf[8192];
    while (read(fd, buf, sizeof(buf)) > 0) { }
    close(fd);
    return NULL;
}
```

脚本：`scripts/01-fix-lmkd-drain.sh`。  
部署位置：`/var/lib/waydroid/overlay/system/bin/lmkd`。

---

### 3.2 外置存储 `emulated;0 unmountable`

**现象**

```
sm list-volumes all
emulated;0 unmountable null
```

`/storage/emulated/0` 不存在，AnTuTu/Unreal 的 `getExternalFilesDir()` 返回 null，3D 直接 NPE。

**根因**

MediaProvider 启动时走：

```
MediaProvider.onCreate
 -> TranscodeHelperImpl.hasHDRPlugin
   -> MediaCodecList
     -> MediaPlayerService.getCodecList
       -> IOmxStore.getService
```

镜像 VINTF manifest 声明了 `android.hardware.media.omx`，但镜像没有 OMX service，`getService` 反复等待；MediaProvider 20 秒内完不成 `ExternalStorageService.startSession`，vold 把 `emulated;0` 标成 unmountable。

**修法**

在 overlay 的 `vendor/etc/vintf/manifest.xml` 中移除 `android.hardware.media.omx` HAL 块：

```bash
sudo ./scripts/02-fix-external-storage-omx.sh
```

验证：

```bash
sudo waydroid shell -- sm list-volumes all
# 期望 emulated;0 mounted
```

代价：视频硬解不可用（本机本来也没有 OMX service）。

---

### 3.3 Vulkan ICD 缺失

**现象**

Unreal 进程只 map 了 `/system/lib64/libvulkan.so`，没有 `/vendor/lib64/hw/vulkan.mali.so`；RHI 初始化失败，3D 黑屏。

**根因**

Waydroid vendor 里没有 `/vendor/etc/vulkan/icd.d/`。

**修法**

写 `mali.json`：

```json
{
  "file_format_version": "1.0.0",
  "ICD": {
    "library_path": "/vendor/lib64/hw/vulkan.mali.so",
    "api_version": "1.3.0"
  }
}
```

脚本：`scripts/03-install-vulkan-icd.sh`。  
修复后 Unreal 出现 `RHIThread` / `RenderThread 0`。

---

### 3.4 OBB / pak / `-noverifyobb`

**现象**

Unreal 能显示加载画面，但加载完黑屏。

**排查**

`strace` Unreal 启动，发现它查找：

```
/data/user/0/com.antutu.benchmark.full/files/UnrealGame/
  AnTuTuBenchmark/AnTuTuBenchmark/Content/Paks/
    AnTuTuBenchmark-Android_ASTC.pak
```

之前该路径没有 pak。把 APK 自带的 `assets/main.obb.png`（实际是 zip/OBB）全量解到该目录后，HWC 能看到 3D layer `1920x968` 并 commit。

**重要**

- 直连启动 3D 要 `-noverifyobb`；
- 主程序启动的 3D 仍会走 OBB 校验，默认可能黑屏；
- 完整 OBB 解包脚本：`scripts/04-install-antutu.sh`。

---

### 3.5 R8 gralloc

**现象**

```
mali_gralloc: Requested R8 format is not supported with this allocator.
mali_gralloc: ERROR: Unrecognized and/or unsupported format R8
```

Unreal 启动就申请 R8 阴影/RT。

**过程**

1. 先对 `allocator@4.0-impl-arm.so` / mapper 做二进制 bypass，R8 报错降为 0；
2. 后在构建机上做正式源码补丁：
   - `format_info.cpp`：R8 permitted usage 加 `GRALLOC_USAGE_HW_COMPOSER` / `STANDARD_DISPLAY_USAGE`；
   - `4.x/allocator/allocator.cpp`：flags 加 `SUPPORTS_R8`；
   - `descriptor.h`：HIDL 分支 `DESCRIPTOR_ALLOCATOR_FLAGS` 允许 `SUPPORTS_R8`；
3. 重编 allocator/mapper 并替换 overlay。

脚本：`scripts/07-gralloc-r8-patch.py`（源码补丁）。  
二进制临时补丁已被正式 R8 构建替换。

---

### 3.6 HWC 插桩与 `active_apps`

在构建机上给 `hwcomposer.cpp` 加 `[r7]` 日志：

- `hwc_prepare` 层数；
- `hwc_set` 每层 `handle/comp/hints/flags`；
- `handle_layer` 调用/返回；
- `get_wl_buffer` 的 format/尺寸；
- `commit` 的 acquire fence。

发现：

1. 当 `waydroid.active_apps` 被设成 3D Activity 名时，HWC 进入空模式，`handle_layer` 全是空实现；
2. 改回：

```bash
sudo waydroid shell -- setprop waydroid.active_apps Waydroid
```

后，HWC 开始真正 `get_wl_buffer` / `commit`，并能拿到 3D 层 `1920x968`。

脚本：`scripts/06-hwc-debug-instrument.py`。

---

### 3.7 `sw_sync` 缺失

```bash
ls /dev/sw_sync
# No such file or directory
```

HWC 的 `retireFenceFd` 依赖 `sw_sync`。在构建机上试过强制：

```c
contents->retireFenceFd = -1;
```

重编后 3D 仍黑，未解决，但确认内核没有 `/dev/sw_sync` 是一个真实缺陷。

---

### 3.8 Validation layer 抓到最终根因

下载 Khronos 官方 Android 预编译 validation layer，放进 app native lib dir，开启：

```bash
setprop debug.vulkan.layers VK_LAYER_KHRONOS_validation
```

抓到：

```
VUID-VkShaderModuleCreateInfo-pCode-08740
SPIR-V Capability ShaderViewportIndexLayerEXT was declared,
but VK_EXT_shader_viewport_index_layer is required.
```

检查 AnTuTu 3D 的 `libUnreal.so`：

```
VP_UE_Vulkan_ES3_1_Android
```

没有 GLES shader 平台，无法切 GLES。  
Mali 驱动的 `vkjson` 没有该扩展。

尝试过：

- 直接改 `libGLES_mali.so` 的扩展字符串，`vkjson` 已能列出 `VK_EXT_shader_viewport_index_layer`，但 3D 仍黑；
- lavapipe 软件 Vulkan：`ro.hardware.vulkan=lvp`，Unreal 在 GameThread 崩：
  ```
  JNI DETECTED ERROR IN APPLICATION: java_class == null
  ```
- `wy_force_shm=1`、关闭 HWC、multi_windows、use_subsurface、`-opengl`、关闭阴影/HDR/RayTracing：均无效。

---

### 3.9 AnTuTu 分数（GPU 0）

主程序曾在临时禁用 3D 插件的情况下跑完 CPU/MEM/UX：

```
总分 1,395,336
CPU    587,781
MEM    593,845
UX     213,710
GPU          0
```

截图：`/home/radxa/Desktop/AnTuTu-得分-1395336.png`

注意：这是**不完整成绩**，GPU 分 0，不代表 Mali-G720 的真实 3D 性能。

---

### 3.10 Android 14 构建尝试（未完成）

目标：LineageOS 21（A14）arm64 Waydroid 镜像。

构建机：

```
yjsp@192.168.51.143
/run/media/yjsp/西数sn550/lineage21
```

流程：

```bash
repo init -u https://github.com/LineageOS/android.git -b lineage-21.0 --git-lfs --depth=1
repo sync build/make -j128
wget -O - https://raw.githubusercontent.com/Waydroid-ATV/android_vendor_waydroid/lineage-21/manifest_scripts/generate-manifest.sh | bash
repo sync -j128 -c --no-tags
source build/envsetup.sh
apply-waydroid-patches
lunch lineage_waydroid_arm64-bp1a-userdebug
make systemimage
make vendorimage
```

实际遇到的问题：

- `repo sync --depth` 不存在（`--depth` 是 `repo init` 参数）；
- `ghfast.top` TLS 失败，改用 `gh-proxy.com` / `gh-proxy.org`；
- AOSP 走清华镜像；
- 排除 CTS/Cuttlefish/OpenCL-CTS；
- 源码同步到 **约 134 GB** 后，构建机被关闭；
- 没有产出 `system.img` / `vendor.img`。

脚本：`scripts/08-build-a14-waydroid.sh`（记录流程，未完成）。

---

## 4. 当前系统上保留的修改

| 文件/属性 | 作用 | 状态 |
|---|---|---|
| `/var/lib/waydroid/overlay/system/bin/lmkd` | 排空 socket，避免 system_server 死锁 | 已安装 |
| `/var/lib/waydroid/overlay/vendor/etc/vintf/manifest.xml` | 移除 media.omx，修复外置存储 | 已安装 |
| `/var/lib/waydroid/overlay/vendor/etc/vulkan/icd.d/mali.json` | Mali Vulkan ICD | 已安装 |
| `/var/lib/waydroid/overlay/vendor/lib64/hw/hwcomposer.waydroid.so` | 最终 HWC，489,992 B，SHA256 `27356baa…05b5` | 已安装 |
| `waydroid.active_apps=Waydroid` | HWC 正常全屏模式 | 已设置 |
| R8 gralloc（allocator/mapper） | 正式 R8 支持 | 已安装 |
| AnTuTu 主程序 / 3D 插件 | 测试用 | 已安装 |
| OBB/pak | 解到 app files | 已解 |

> 检查时 Waydroid 容器/会话可能是 STOPPED；启动见 §6。

---

## 5. 脚本清单（`scripts/`）

| 脚本 | 用途 |
|---|---|
| `00-env.sh` | 公共环境变量、`wy_shell`、`ensure_booted` |
| `01-fix-lmkd-drain.sh` | 编译并部署排空版 lmkd stub |
| `02-fix-external-storage-omx.sh` | 移除 media.omx，修复 `/storage/emulated/0` |
| `03-install-vulkan-icd.sh` | 写 Mali Vulkan ICD JSON |
| `04-install-antutu.sh` | 安装 AnTuTu 主程序/3D，解 OBB |
| `05-run-antutu3d.sh` | 启动主程序/3D 并抓图、logcat |
| `06-hwc-debug-instrument.py` | 给 HWC 源码加 `[r7]` 日志（构建机） |
| `07-gralloc-r8-patch.py` | 给 CIX gralloc 源码补 R8（构建机） |
| `08-build-a14-waydroid.sh` | A14 LineageOS 21 构建流程（未完成） |
| `09-backup-restore-waydroid.sh` | 备份/恢复 HWC、ICD、lmkd、prop |
| `10-check-status.sh` | 一键检查 boot/GLES/HWC/AnTuTu/窗口 |

运行前：

```bash
chmod +x /home/radxa/Desktop/ARM/scripts/*.sh
```

---

## 6. 启动 / 复现

### 6.1 启动 Waydroid

```bash
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0

sudo systemctl start waydroid-container
waydroid session start &
waydroid show-full-ui
```

或：

```bash
source /home/radxa/Desktop/ARM/scripts/00-env.sh
ensure_booted
```

### 6.2 检查状态

```bash
sudo /home/radxa/Desktop/ARM/scripts/10-check-status.sh
```

### 6.3 复现 3D 黑屏

```bash
sudo /home/radxa/Desktop/ARM/scripts/05-run-antutu3d.sh direct
# 或主程序：
sudo /home/radxa/Desktop/ARM/scripts/05-run-antutu3d.sh main
```

主程序 `Test Again` 的实测 bounds：

```
[701,446][790,471] 中心约 (745,458)
```

### 6.4 启动失败时

```bash
waydroid session stop
sudo systemctl restart waydroid-container
waydroid session start &
waydroid show-full-ui
```

---

## 7. 已知限制 / 不要做的事

- **不要** `waydroid init -f`：会重置配置/镜像/overlay。
- **不要**重装 `out-waydroid-mali` 后不检查 `gpu.xml/dpu.xml`：会覆盖掉 AFBC 删除。
- 内核没有 `/dev/sw_sync`，HWC 的 retire fence 不完整。
- 音视频硬解在移除 media.omx 后不可用。
- AnTuTu 3D 黑屏不是 HWC 没拿到 buffer；HWC 已拿到并 commit，黑帧来自 Unreal shader/驱动能力。
- 旧成绩 1,395,336 的 GPU 是 0，不是 Mali 的真实 3D 成绩。
- 构建机上的 A14 源码只同步到约 134GB，未完成，构建机已关闭。

---

## 8. 下一步（不需要编译机）

### 8.1 官方 Android 14 镜像直接启动

本机有：

```
/media/radxa/Ventoy/Radxa-orion-android14-r3.4-20251127-gpt.img
```

这是官方完整 BSP，HWC 直接 DRM/KMS，graphics 栈同源。  
可以直接启动它来验证 AnTuTu 3D，但：

- 不是 Waydroid；
- 会中断当前 Debian；
- 需要 U 盘/启动项/物理恢复条件。

### 8.2 换一个 3D 应用

A13 Waydroid 的 AnTuTu 3D 卡在 Unreal 的 `ShaderViewportIndexLayerEXT`。  
可以安装不依赖该扩展的 3D 游戏/测试 APK，验证 Waydroid 的 3D 路径；但需要可用的 APK 来源。

### 8.3 需要编译机的方案

- 正式做 Vulkan layer / 驱动扩展；
- 或完成 LineageOS 21 arm64 镜像。

---

## 8.4 本会话其它相关操作（非 3D）

- **GPT-SoVITS 默认推理音色**改成最新的 Keqing；桌面上保留了试听文件：
  - `/home/radxa/Desktop/语音合成_CPU对照.wav`
  - `/home/radxa/Desktop/语音合成_显卡.wav`
  - `/home/radxa/Desktop/语音合成_长段落.wav`
- **KDE plasmashell 崩溃恢复**：user systemd drop-in
  `~/.config/systemd/user/plasma-plasmashell.service.d/override.conf`

  ```ini
  [Service]
  Environment=QT_OPENGL=software
  Environment=QT_QUICK_BACKEND=software
  Environment=WAYLAND_DISPLAY=wayland-0
  ```

  并设置 user manager 的 `WAYLAND_DISPLAY=wayland-0`，执行
  `systemctl --user reset-failed plasma-plasmashell.service` 后启动。
- 这些不属于 3D 修复，但和本机桌面/Waydroid 使用环境相关，记录在此避免遗漏。

---

## 9. 关键证据

### 9.1 HWC 最终包

```
/var/lib/waydroid/overlay/vendor/lib64/hw/hwcomposer.waydroid.so
489,992 B
SHA256 27356baab5758eaddcdce678eaa9c1916f6a87933cd5b1b97ba8b04aaf2d05b5
```

### 9.2 AnTuTu

```
/home/radxa/Desktop/AnTuTu-得分-1395336.png
1,395,336 / CPU 587,781 / MEM 593,845 / UX 213,710 / GPU 0
```

### 9.3 Validation 错误

```
VUID-VkShaderModuleCreateInfo-pCode-08740
SPIR-V Capability ShaderViewportIndexLayerEXT was declared,
but VK_EXT_shader_viewport_index_layer is required.
```

### 9.4 HWC 3D layer

```
[r7] get_wl_buffer pos=0 handle=... fmt=1 1920x968
[r7] commit layer=0 fence=...
```

---

## 10. 文件位置

| 路径 | 说明 |
|---|---|
| `/home/radxa/Desktop/ARM/` | 本文 + scripts + captures + backups |
| `/home/radxa/Desktop/Waydroid-handover/` | 之前的 HWC/Mali 产物包、v1–v10 文档 |
| `/var/lib/waydroid/overlay/` | 当前生效的 overlay 修改 |
| `/var/lib/waydroid/backup-hwc-*/` | HWC 历史备份 |
| `/home/radxa/.local/share/waydroid/data/` | Android data / OBB / pak |
| `/home/radxa/Downloads/antutu-benchmark-v12-en.apk` | AnTuTu 主程序 |
| `/home/radxa/Downloads/antutu_benchmark_v12_3d.apk` | AnTuTu 3D 插件 |
| `/media/radxa/Ventoy/Radxa-orion-android14-r3.4-20251127-gpt.img` | 官方 Android 14 整机镜像 |

---

## 11. 还原

```bash
sudo /home/radxa/Desktop/ARM/scripts/09-backup-restore-waydroid.sh backup
# 出问题：
sudo /home/radxa/Desktop/ARM/scripts/09-backup-restore-waydroid.sh restore /home/radxa/Desktop/ARM/backups/waydroid-YYYY...
```

HWC 也可以从 `/var/lib/waydroid/backup-hwc-*/` 恢复。

---

## 12. 附：操作中使用的常用命令

```bash
# 状态
sudo waydroid shell -- getprop sys.boot_completed
sudo waydroid shell -- dumpsys SurfaceFlinger | grep GLES
sha256sum /var/lib/waydroid/overlay/vendor/lib64/hw/hwcomposer.waydroid.so

# 外置存储
sudo waydroid shell -- sm list-volumes all
sudo waydroid shell -- ls -l /storage/emulated/0

# AnTuTu
sudo waydroid shell -- pm list packages | grep -i antutu
sudo waydroid shell -- cat /data/data/com.antutu.benchmark.full/files/seasons_on_fps

# 3D 直接启动
sudo waydroid shell -- am start -S \
  -n com.antutu.benchmark.full/com.epicgames.unreal.GameActivity \
  --es commandline "-nosplash -noverifyobb"

# 主程序 Test Again
sudo waydroid shell -- input tap 745 458

# HWC 日志
sudo waydroid shell -- logcat -d | grep -a '\[r7\]'

# Vulkan 验证
sudo waydroid shell -- setprop debug.vulkan.layers VK_LAYER_KHRONOS_validation
```
