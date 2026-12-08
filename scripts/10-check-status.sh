#!/usr/bin/env bash
# 一键查看 Waydroid / 3D 当前状态。
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
. "$HERE/00-env.sh"

echo "== 系统 =="
printf 'boot_completed = %s\n' "$(wy_shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')"
printf 'active_apps    = %s\n' "$(wy_shell getprop waydroid.active_apps 2>/dev/null | tr -d '\r')"
printf 'ro.hardware.egl= %s\n' "$(wy_shell getprop ro.hardware.egl 2>/dev/null | tr -d '\r')"
printf 'ro.hardware.vulkan = %s\n' "$(wy_shell getprop ro.hardware.vulkan 2>/dev/null | tr -d '\r')"
printf 'wy_force_shm   = %s\n' "$(wy_shell getprop persist.waydroid.wy_force_shm 2>/dev/null | tr -d '\r')"

echo "== SurfaceFlinger =="
wy_shell dumpsys SurfaceFlinger 2>/dev/null | grep -a 'GLES:' | head -1 || true

echo "== HWC =="
sha256sum "$WY_OVERLAY/vendor/lib64/hw/hwcomposer.waydroid.so" 2>/dev/null || true

echo "== Vulkan ICD =="
cat "$WY_OVERLAY/vendor/etc/vulkan/icd.d/mali.json" 2>/dev/null || true

echo "== lmkd =="
ls -l "$WY_OVERLAY/system/bin/lmkd" 2>/dev/null || true

echo "== AnTuTu =="
wy_shell sh -c 'pm list packages | grep -i antutu' 2>/dev/null || true
wy_shell cat /data/data/com.antutu.benchmark.full/files/seasons_on_fps 2>/dev/null || true

echo "== Waydroid 窗口 =="
cat >/tmp/arm-wins.js <<'EOF'
var ws = workspace.clientList();
for (var i = 0; i < ws.length; i++) if (ws[i].resourceClass.indexOf("Waydroid") >= 0)
  print("W="+ws[i].caption+"|"+ws[i].geometry.width+"x"+ws[i].geometry.height+"|min="+ws[i].minimized);
EOF
qdbus org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript /tmp/arm-wins.js >/dev/null 2>&1 || true
qdbus org.kde.KWin /Scripting org.kde.kwin.Scripting.start >/dev/null 2>&1 || true
sleep 1
journalctl -b --since "1 min ago" --no-pager 2>/dev/null | grep -a 'W=' | tail -1 || true

echo "== 旧的 AnTuTu 截图 =="
ls -l /home/radxa/Desktop/AnTuTu-得分-1395336.png 2>/dev/null || true
