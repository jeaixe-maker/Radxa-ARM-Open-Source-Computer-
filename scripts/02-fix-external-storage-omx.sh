#!/usr/bin/env bash
# 修复 /storage/emulated/0 unmountable。
#
# 根因：MediaProvider 启动时调用 MediaCodecList -> IOmxStore。
# Waydroid 镜像的 VINTF manifest 声明了 android.hardware.media.omx，
# 但镜像里没有对应 OMX service；getService 会反复等待，
# MediaProvider 20 秒内完不成 ExternalStorageService startSession，
# vold 超时后把 emulated;0 标成 unmountable。
#
# 修法：在 overlay 的 vendor manifest 中移除 media.omx HAL 块，
# 让 IOmxStore getService 快速返回空，MediaProvider 可继续，
# 外置存储正常挂载；视频硬解会因此不可用（本机本来也无 OMX service）。
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
. "$HERE/00-env.sh"

[ "$(id -u)" -eq 0 ] || die "请用 root 运行：sudo $0"

SRC="$WY_ROOT/rootfs/vendor/etc/vintf/manifest.xml"
DST="$WY_OVERLAY/vendor/etc/vintf/manifest.xml"
STAMP=$(date +%Y%m%d-%H%M%S)

[ -f "$SRC" ] || die "找不到 $SRC"
mkdir -p "$(dirname "$DST")"
if [ -f "$DST" ]; then
  cp -a "$DST" "$DST.bak-$STAMP"
  say "备份旧 overlay manifest：$DST.bak-$STAMP"
fi
cp -a "$SRC" "$DST"

python3 - "$DST" <<'PY'
import re, sys
p = sys.argv[1]
s = open(p, encoding='utf-8').read()
pat = re.compile(
    r'\s*<hal format="hidl">\s*'
    r'<name>android\.hardware\.media\.omx</name>.*?</hal>',
    re.S)
s2, n = pat.subn('', s)
if n == 0:
    print("未找到 media.omx HAL 块（可能已移除）")
else:
    open(p, 'w', encoding='utf-8').write(s2)
    print(f"已移除 media.omx HAL 块：{n} 个")
PY

say "重启容器"
systemctl restart waydroid-container.service
sleep 3
say "完成。启动 session 后检查："
echo "  sudo waydroid shell -- sm list-volumes all"
echo "期望：emulated;0 mounted"
