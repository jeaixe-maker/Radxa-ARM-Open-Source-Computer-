#!/usr/bin/env bash
# 安装 AnTuTu 主程序 + 3D 插件，并把 3D OBB 解到 app files。
#
# 关键点：
# - 不要用 adb install / pm install 直接推 284MB，之前会因 lmkd 死锁卡住；
#   先确保已执行 01-fix-lmkd-drain.sh。
# - pm install 用 --skip-verification；不要用 --extract-native-libs（A13 pm 不支持）。
# - 3D APK 自带 assets/main.obb.png，Unreal 期望 pak 在 app files 下；
#   本脚本把 OBB 全量解到 UnrealGame 目录。
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
. "$HERE/00-env.sh"

[ "$(id -u)" -eq 0 ] || die "请用 root 运行：sudo $0"
[ -f "$ANTUTU_APK_MAIN" ] || die "缺少主 APK：$ANTUTU_APK_MAIN"
[ -f "$ANTUTU_APK_3D" ] || die "缺少 3D APK：$ANTUTU_APK_3D"

ensure_booted

TMP="$WY_DATA/local/tmp"
mkdir -p "$TMP"
cp -f "$ANTUTU_APK_MAIN" "$TMP/antutu.apk"
cp -f "$ANTUTU_APK_3D" "$TMP/antutu3d.apk"
chmod 0666 "$TMP/antutu.apk" "$TMP/antutu3d.apk"

say "安装 AnTuTu 主程序"
wy_shell pm install -r -g -t --skip-verification /data/local/tmp/antutu.apk

say "安装 AnTuTu 3D"
wy_shell pm install -r -g -t --skip-verification /data/local/tmp/antutu3d.apk

say "解压 3D OBB 到 app files"
APP_DATA="$WY_DATA/data/com.antutu.benchmark.full"
D="$APP_DATA/files/UnrealGame/AnTuTuBenchmark/AnTuTuBenchmark"
mkdir -p "$D"
rm -f /tmp/antutu-main.obb
unzip -p "$ANTUTU_APK_3D" assets/main.obb.png >/tmp/antutu-main.obb
unzip -o -q /tmp/antutu-main.obb -d "$D"
UID_APP=$(stat -c %u "$APP_DATA")
chown -R "$UID_APP:$UID_APP" "$APP_DATA/files/UnrealGame"

say "设置 HWC 全屏模式"
wy_shell setprop waydroid.active_apps Waydroid

say "完成"
echo "主程序包：com.antutu.ABenchMark"
echo "3D 包：com.antutu.benchmark.full"
echo "pak：$D/Content/Paks/AnTuTuBenchmark-Android_ASTC.pak"
