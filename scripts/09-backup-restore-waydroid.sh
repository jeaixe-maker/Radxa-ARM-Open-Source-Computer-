#!/usr/bin/env bash
# 备份/恢复 Waydroid 关键 overlay 文件。
# 用法：
#   sudo ./09-backup-restore-waydroid.sh backup
#   sudo ./09-backup-restore-waydroid.sh restore [备份目录]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
. "$HERE/00-env.sh"

[ "$(id -u)" -eq 0 ] || die "请用 root 运行：sudo $0"
ACTION="${1:-backup}"
BASE="/home/radxa/Desktop/ARM/backups"
STAMP=$(date +%Y%m%d-%H%M%S)

case "$ACTION" in
  backup)
    D="$BASE/waydroid-$STAMP"
    mkdir -p "$D"
    for f in \
      "$WY_OVERLAY/vendor/lib64/hw/hwcomposer.waydroid.so" \
      "$WY_OVERLAY/vendor/etc/vulkan/icd.d/mali.json" \
      "$WY_OVERLAY/vendor/etc/vintf/manifest.xml" \
      "$WY_OVERLAY/system/bin/lmkd" \
      "$WY_ROOT/waydroid_base.prop" \
      "$WY_ROOT/lxc/waydroid/config_nodes"
    do
      [ -e "$f" ] && cp -a "$f" "$D/"
    done
    tar -czf "$D.tar.gz" -C "$BASE" "waydroid-$STAMP"
    say "备份完成：$D.tar.gz"
    ;;
  restore)
    SRC="${2:-}"
    [ -n "$SRC" ] || SRC=$(ls -dt "$BASE"/waydroid-* 2>/dev/null | head -1)
    [ -d "$SRC" ] || die "找不到备份目录：$SRC"
    cp -a "$SRC/hwcomposer.waydroid.so" "$WY_OVERLAY/vendor/lib64/hw/" 2>/dev/null || true
    cp -a "$SRC/mali.json" "$WY_OVERLAY/vendor/etc/vulkan/icd.d/" 2>/dev/null || true
    cp -a "$SRC/manifest.xml" "$WY_OVERLAY/vendor/etc/vintf/" 2>/dev/null || true
    cp -a "$SRC/lmkd" "$WY_OVERLAY/system/bin/" 2>/dev/null || true
    cp -a "$SRC/waydroid_base.prop" "$WY_ROOT/" 2>/dev/null || true
    cp -a "$SRC/config_nodes" "$WY_ROOT/lxc/waydroid/" 2>/dev/null || true
    chmod 0755 "$WY_OVERLAY/system/bin/lmkd" 2>/dev/null || true
    systemctl restart waydroid-container.service
    say "恢复完成：$SRC；请重新 waydroid session start"
    ;;
  *) die "用法：$0 [backup|restore] [备份目录]" ;;
esac
