#!/usr/bin/env python3
"""在已经打过 patches_arm.py 的 HWC 源码上，修正 CIX ARM dmabuf 的 stride。

背景（2026-11-03 实测）：
  [wy-arm] create_buffer: fd=26 1280x720 stride=0 req_format=0x1 offset=0 byte_stride=5120
  wayland-hwc: [destroyed object]: error 7: importing the supplied dmabufs failed

CIX 的 private_handle_t 里 h->stride 是 0，真正有效的是
h->plane_info[0].byte_stride（1280*4=5120）。
HWC 把 0 当 stride 传给 wl_dmabuf，KWin 自然 import 失败。

这个脚本把两处 h->stride 换成 plane_info[0].byte_stride：
  1. get_buffer_metadata_arm() 的 buffer_metadata.stride
  2. create_buffer_arm() 里 create_dmabuf_wl_buffer() 的 stride 参数

用法（在构建机 aosp13/hardware/waydroid/hwcomposer 目录）：
  python3 patches_arm_stride.py
  m -j128 hwcomposer.waydroid
"""
import pathlib
import sys

root = pathlib.Path(__file__).resolve().parent
path = root / "gralloc_handler.cpp"
if not path.exists():
    sys.exit(f"!! 找不到 {path}（请在 hwcomposer 源码目录运行）")

s = path.read_text()
changed = False


def replace_once(old: str, new: str, name: str):
    global s, changed
    if new in s:
        print(f"  ok  {name}")
        return
    if old not in s:
        sys.exit(f"!! 找不到片段：{name}\n   old={old!r}")
    s = s.replace(old, new, 1)
    changed = True
    print(f"  fix {name}")


# 1) metadata 里的 stride
replace_once(
    "static_cast<uint32_t>(handle->stride),",
    "static_cast<uint32_t>(handle->plane_info[0].byte_stride),",
    "get_buffer_metadata_arm: stride -> plane_info[0].byte_stride",
)

# 2) create_dmabuf_wl_buffer 的 stride 参数
replace_once(
    "h->stride, static_cast<int>(offset), 0, handle);",
    "h->plane_info[0].byte_stride, static_cast<int>(offset), 0, handle);",
    "create_buffer_arm: dmabuf stride -> plane_info[0].byte_stride",
)

# 3) 日志也改成打印真正用的 stride（可选，便于确认）
replace_once(
    'ALOGI("[wy-arm] create_buffer: fd=%d %ux%u stride=%d req_format=0x%x offset=%u byte_stride=%u",\n'
    '          h->share_fd, metadata.width, metadata.height, h->stride,\n'
    '          h->req_format, offset, h->plane_info[0].byte_stride);',
    'ALOGI("[wy-arm] create_buffer: fd=%d %ux%u stride=%u req_format=0x%x offset=%u byte_stride=%u",\n'
    '          h->share_fd, metadata.width, metadata.height, h->plane_info[0].byte_stride,\n'
    '          h->req_format, offset, h->plane_info[0].byte_stride);',
    "create_buffer_arm: log stride",
)

if changed:
    path.write_text(s)
    print(f"\n已写入 {path}")
else:
    print("\n已经是修好的状态，无需改动")

print("""
下一步：
  m -j128 hwcomposer.waydroid
  产物 out/target/product/generic_arm64/vendor/lib64/hw/hwcomposer.waydroid.so
  拷到 Orion：
    sudo cp hwcomposer.waydroid.so /var/lib/waydroid/overlay/vendor/lib64/hw/
    sudo systemctl restart waydroid-container
  关掉 shm 开关：
    sudo ./knob.sh clear        # 或 set wy_force_shm 0
  起 session + show-full-ui，确认：
    logcat -s hwcomposer | grep wy-arm   # stride=5120
    wayland-hwc 里不再有 importing the supplied dmabufs failed
""")
