#!/usr/bin/env python3
"""给 CIX/ARM gralloc 的 HIDL 4.0 路径补 R8 支持（构建机上用）。

背景：
  Unreal 启动就申请 R8 纹理；HIDL 4.0 allocator 默认拒绝：
  "Requested R8 format is not supported with this allocator"
  AIDL allocator 才带 SUPPORTS_R8。这里把 HIDL 路径也打开。

用法：
  python3 07-gralloc-r8-patch.py \
      --src /run/media/yjsp/西数sn550/android编译/aosp13/vendor/cix/gralloc

之后：
  cd <gralloc>
  ./setup_android13_hidl.sh
  source ~/aenv.sh
  m -j128 android.hardware.graphics.allocator@4.0-service \
          android.hardware.graphics.mapper@4.0-impl-arm
"""
import argparse
import pathlib
import re

p = argparse.ArgumentParser()
p.add_argument("--src", required=True)
a = p.parse_args()
root = pathlib.Path(a.src)

# 1) R8 permitted usage
f1 = root / "android/src/core/format_info.cpp"
s = f1.read_text()
old = "GRALLOC_USAGE_HW_TEXTURE | GRALLOC_USAGE_HW_RENDER | GRALLOC_USAGE_HW_CAMERA_WRITE"
new = ("GRALLOC_USAGE_HW_TEXTURE | GRALLOC_USAGE_HW_RENDER | "
       "GRALLOC_USAGE_HW_COMPOSER | STANDARD_DISPLAY_USAGE | "
       "GRALLOC_USAGE_HW_CAMERA_WRITE")
if new not in s:
    if old not in s:
        raise SystemExit("format_info.cpp: 未找到 R8 permitted_usage 行")
    s = s.replace(old, new, 1)
    f1.write_text(s)
    print("patched", f1)

# 2) HIDL allocator flags
f2 = root / "android/src/4.x/allocator/allocator.cpp"
s = f2.read_text()
old = "buffer_descriptor.flags |= SUPPORTS_R16_RG16;"
new = "buffer_descriptor.flags |= SUPPORTS_R8 | SUPPORTS_R16_RG16;"
if new not in s:
    if old not in s:
        raise SystemExit("allocator.cpp: 未找到 flags 行")
    s = s.replace(old, new, 1)
    f2.write_text(s)
    print("patched", f2)

# 3) DESCRIPTOR_ALLOCATOR_FLAGS 的 HIDL 分支也允许 R8
f3 = root / "android/src/idl_common/gralloc_shared/include/idl_common/descriptor.h"
s = f3.read_text()
old = "USE_AIDL_FRONTBUFFER_USAGE | SUPPORTS_R8 :\n                                            0)"
new = "USE_AIDL_FRONTBUFFER_USAGE | SUPPORTS_R8 :\n                                            SUPPORTS_R8)"
if new not in s:
    if old not in s:
        raise SystemExit("descriptor.h: 未找到 DESCRIPTOR_ALLOCATOR_FLAGS 行")
    s = s.replace(old, new, 1)
    f3.write_text(s)
    print("patched", f3)

print("done. 记得重编并替换 overlay 里的 allocator/mapper。")
