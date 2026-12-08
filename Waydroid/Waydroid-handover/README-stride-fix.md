# ARM dmabuf stride 性能修复（2026-11-03）

## 现状

- `out-waydroid-hwc-arm.tar.gz` 已经让 HWC 走 CIX ARM handle 路径：
  ```
  [wy-exp] hwc_open: gtype=2 use_cix_arm=1
  [wy-arm] create_buffer: fd=26 1280x720 stride=0 req_format=0x1 offset=0 byte_stride=5120
  ```
- 但 dmabuf 仍然失败：
  ```
  wayland-hwc: [destroyed object]: error 7: importing the supplied dmabufs failed
  ```
- 根因：`h->stride` 是 0，真正的 stride 是 `plane_info[0].byte_stride = 5120`。
- 目前用 `wy_force_shm=1`（CPU 拷贝）可以出窗口：
  ```
  WAYDROID_WINDOW=Waydroid|1280x720|minimized=false
  ```

## 修法

在构建机上，对已经打过 `patches_arm.py` 的 `aosp13/hardware/waydroid/hwcomposer`：

```bash
cd /run/media/yjsp/西数sn550/android编译/aosp13/hardware/waydroid/hwcomposer
python3 /path/to/patches_arm_stride.py
m -j128 hwcomposer.waydroid
```

脚本会把两处 `h->stride` 换成 `h->plane_info[0].byte_stride`：

1. `get_buffer_metadata_arm()` 的 `buffer_metadata.stride`
2. `create_buffer_arm()` 里 `create_dmabuf_wl_buffer()` 的 stride 参数

## 在 Orion 上验证

```bash
# 1) 拷新 .so
sudo cp out/target/product/generic_arm64/vendor/lib64/hw/hwcomposer.waydroid.so \
        /var/lib/waydroid/overlay/vendor/lib64/hw/

# 2) 关掉 shm 开关（如果之前开了）
cd /home/radxa/GPT-SoVITS-v5-20261005/GPT-SoVITS-v2pro-20261006/TEMP/out-waydroid-hwc-arm
sudo ./knob.sh clear

# 3) 重启 + 起 session
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus
export WAYLAND_DISPLAY=wayland-0
sudo systemctl restart waydroid-container
waydroid session start &
waydroid show-full-ui

# 4) 看 stride 和错误
sudo waydroid shell -- logcat -d -s hwcomposer | grep wy-arm | tail
# 期望：stride=5120（不是 0）

sudo waydroid shell -- logcat -d -s wayland-hwc | tail
# 期望：没有 importing the supplied dmabufs failed

# 5) KWin
qdbus org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript /tmp/wins.js
qdbus org.kde.KWin /Scripting org.kde.kwin.Scripting.start
```

成功标准：

- HWC 日志 `stride=5120`
- `wayland-hwc` 无 `importing the supplied dmabufs failed`
- KWin 出现 `Waydroid|Waydroid|1280x720`
- 关掉 `wy_force_shm` 也有窗口（零拷贝 Mali dmabuf 路径）

## 如果还失败

- 检查 `plane_info[0].byte_stride` 是否真的 5120；如果还是 0，说明 CIX handle 的 plane_info 没填，
  需要退回 `h->stride` 或从 `width*4` 计算。
- 检查 XML 里 AFBC 是否删干净：
  ```bash
  grep -r AFBC /var/lib/waydroid/overlay/vendor/etc/gralloc/   # 应无输出
  ```
- 还不行就保留 `wy_force_shm=1`，先保证可用，再考虑给 KWin 接 `mali_buffer_sharing`。

## 当前可用状态

- `out-waydroid-hwc-arm` 已装
- `wy_force_shm=1` 已开
- 窗口正常：`Waydroid|1280x720|minimized=false`
- 性能：HWC→KWin 走 CPU 拷贝；GPU 渲染仍是 Mali
