#!/usr/bin/env bash
# 补 Mali Vulkan ICD。
#
# 症状：Unreal / 3D 应用只加载 /system/lib64/libvulkan.so loader，
# 不加载 /vendor/lib64/hw/vulkan.mali.so；RHI/Vulkan 初始化失败。
# 镜像缺少 /vendor/etc/vulkan/icd.d/。
#
# 修法：在 overlay 写 mali.json，指向 Mali Vulkan ICD。
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
. "$HERE/00-env.sh"

[ "$(id -u)" -eq 0 ] || die "请用 root 运行：sudo $0"

DIR="$WY_OVERLAY/vendor/etc/vulkan/icd.d"
DST="$DIR/mali.json"
mkdir -p "$DIR"
if [ -f "$DST" ]; then
  cp -a "$DST" "$DST.bak-$(date +%Y%m%d-%H%M%S)"
fi
cat >"$DST" <<'JSON'
{
  "file_format_version": "1.0.0",
  "ICD": {
    "library_path": "/vendor/lib64/hw/vulkan.mali.so",
    "api_version": "1.3.0"
  }
}
JSON
chmod 0644 "$DST"

say "已写入：$DST"
say "重启容器"
systemctl restart waydroid-container.service
sleep 3
say "验证（启动 3D 后）："
echo "  sudo waydroid shell -- sh -c 'P=\$(pidof com.antutu.benchmark.full:unreal); grep vulkan.mali /proc/\$P/maps'"
