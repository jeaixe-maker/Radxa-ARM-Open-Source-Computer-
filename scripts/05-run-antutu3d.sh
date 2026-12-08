#!/usr/bin/env bash
# 启动 AnTuTu 3D / 主程序并抓图。
#
# 用法：
#   sudo ./05-run-antutu3d.sh direct   # 直接启动 3D（需要 -noverifyobb）
#   sudo ./05-run-antutu3d.sh main     # 启动主程序，点 Test Again
#
# 已知：A13 上 3D 会黑屏，原因是 Unreal shader 需要
# VK_EXT_shader_viewport_index_layer，而 Mali 驱动没暴露。
# 本脚本只用于复现/取证。
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
. "$HERE/00-env.sh"

[ "$(id -u)" -eq 0 ] || die "请用 root 运行：sudo $0"
ensure_booted
wy_shell setprop waydroid.active_apps Waydroid >/dev/null || true

MODE="${1:-direct}"
STAMP=$(date +%Y%m%d-%H%M%S)
OUT="/home/radxa/Desktop/ARM/captures"
mkdir -p "$OUT"

shot() {
  local name="$1"
  wy_shell screencap -p "/data/local/tmp/$name.png" >/dev/null 2>&1 || true
  cp -f "$WY_DATA/local/tmp/$name.png" "$OUT/$name.png" 2>/dev/null || true
  say "截图：$OUT/$name.png"
}

case "$MODE" in
  direct)
    wy_shell am force-stop com.antutu.benchmark.full >/dev/null || true
    wy_shell am start -S -n com.antutu.benchmark.full/com.epicgames.unreal.GameActivity \
      --es commandline "-nosplash -noverifyobb" >/dev/null
    sleep 8; shot "3d-direct-$STAMP-1"
    sleep 15; shot "3d-direct-$STAMP-2"
    wy_shell cat /data/data/com.antutu.benchmark.full/files/seasons_on_fps 2>/dev/null || true
    ;;
  main)
    wy_shell am force-stop com.antutu.ABenchMark >/dev/null || true
    wy_shell am start -n com.antutu.ABenchMark/com.android.module.app.ui.start.ABenchMarkStart >/dev/null
    sleep 5
    # 主界面 Test Again 的实测 bounds 中心（1920x1036）
    wy_shell input tap 745 458 >/dev/null || true
    sleep 10; shot "antutu-main-$STAMP-1"
    sleep 15; shot "antutu-main-$STAMP-2"
    ;;
  *)
    die "用法：$0 [direct|main]"
    ;;
esac

say "抓 logcat"
wy_shell logcat -d -t 2000 2>/dev/null | grep -aiE 'ark.full|vulkan|R8|EGL|Validation' | tail -50 >"$OUT/logcat-$STAMP.txt" || true
say "完成：$OUT"
