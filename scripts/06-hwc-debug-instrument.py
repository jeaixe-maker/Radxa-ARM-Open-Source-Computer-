#!/usr/bin/env python3
"""给 Waydroid HWC 源码加 [r7] 调试日志（构建机上用）。

用法：
  python3 06-hwc-debug-instrument.py \
      --src /run/media/yjsp/西数sn550/android编译/aosp13/hardware/waydroid/hwcomposer/hwcomposer.cpp

然后：
  source ~/aenv.sh   # 或 aosp13 的 envsetup
  m -j128 hwcomposer.waydroid

日志重点：
  [r7] SET layers=N / Lx comp=...      HWC set 收到的层
  [r7] call/ret handle x               handle_layer 是否被调用
  [r7] get_wl_buffer pos=... fmt/尺寸  HWC 是否真的创建 Wayland buffer
"""
import argparse
import pathlib

p = argparse.ArgumentParser()
p.add_argument("--src", required=True)
p.add_argument("--revert", action="store_true", help="把 .r7bak 恢复回去")
a = p.parse_args()
f = pathlib.Path(a.src)

if a.revert:
    bak = f.with_suffix(f.suffix + ".r7bak")
    if not bak.exists():
        raise SystemExit(f"没有备份：{bak}")
    f.write_text(bak.read_text())
    print("已恢复", f)
    raise SystemExit(0)

s = f.read_text()
if "[r7]" in s:
    print("已含 [r7] 日志，跳过")
    raise SystemExit(0)
bak = f.with_suffix(f.suffix + ".r7bak")
if not bak.exists():
    bak.write_text(s)

# 1) hwc_prepare 入口
s = s.replace(
    "    assert(contents);\n",
    "    assert(contents);\n"
    "    ALOGE(\"[r7] prepare layers=%zu flags=%u\", contents->numHwLayers, contents->flags);\n",
    1,
)

# 2) get_wl_buffer
s = s.replace(
    "        auto metadata = gralloc_handler.get_buffer_metadata(pdev->display, layer, pos);\n",
    "        auto metadata = gralloc_handler.get_buffer_metadata(pdev->display, layer, pos);\n"
    "        ALOGE(\"[r7] get_wl_buffer pos=%zu handle=%p fmt=%u %ux%u\", pos, layer->handle, metadata.format, metadata.width, metadata.height);\n",
    1,
)

# 3) hwc_set 入口和 handle_layer
s = s.replace(
    "    auto& mode = pdev->selected_mode;\n    mode->setup_set(pdev, contents);\n",
    "    ALOGE(\"[r7] SET layers=%zu flags=%u\", contents->numHwLayers, contents->flags);\n"
    "    for (size_t li = 0; li < contents->numHwLayers; li++) { auto *L = &contents->hwLayers[li]; "
    "ALOGE(\"[r7] SET L%zu handle=%p comp=%d hints=%u flags=%u\", li, L->handle, L->compositionType, L->hints, L->flags); }\n"
    "    auto& mode = pdev->selected_mode;\n    mode->setup_set(pdev, contents);\n",
    1,
)
s = s.replace(
    "            mode->handle_layer(pdev, layer, l);\n",
    "            ALOGE(\"[r7] call handle %zu\", l);\n"
    "            mode->handle_layer(pdev, layer, l);\n"
    "            ALOGE(\"[r7] ret handle %zu\", l);\n",
    1,
)

# 4) commit
s = s.replace(
    "    wl_surface_commit(surface_context.surface);\n",
    "    wl_surface_commit(surface_context.surface);\n"
    "    ALOGE(\"[r7] commit layer=%zu fence=%d\", hwc_layer_index, hwc_layer->acquireFenceFd);\n",
    1,
)

f.write_text(s)
print("已写入 [r7] 日志；备份：", bak)
