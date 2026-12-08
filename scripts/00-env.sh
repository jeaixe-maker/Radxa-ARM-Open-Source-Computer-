#!/usr/bin/env bash
# 公共环境变量和函数。用法：source 00-env.sh
set -u

export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/1000}"
export DBUS_SESSION_BUS_ADDRESS="${DBUS_SESSION_BUS_ADDRESS:-unix:path=/run/user/1000/bus}"
export WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-wayland-0}"

WY_ROOT="/var/lib/waydroid"
WY_OVERLAY="$WY_ROOT/overlay"
WY_DATA="/home/radxa/.local/share/waydroid/data"
ANTUTU_APK_MAIN="${ANTUTU_APK_MAIN:-/home/radxa/Downloads/antutu-benchmark-v12-en.apk}"
ANTUTU_APK_3D="${ANTUTU_APK_3D:-/home/radxa/Downloads/antutu_benchmark_v12_3d.apk}"

SUDO() {
  if [ "$(id -u)" -eq 0 ]; then "$@"; else sudo "$@"; fi
}

say() { printf '\033[1;32m[ARM]\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33m[WARN]\033[0m %s\n' "$*"; }
die() { printf '\033[1;31m[ERR]\033[0m %s\n' "$*" >&2; exit 1; }

wy_shell() { SUDO timeout 15 waydroid shell -- "$@"; }
booted() { [ "$(wy_shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = "1" ]; }

ensure_booted() {
  booted && return 0
  warn "Android 未启动，尝试重启 Waydroid 容器/session"
  waydroid session stop 2>/dev/null || true
  SUDO systemctl restart waydroid-container.service
  sleep 3
  nohup waydroid session start >/tmp/waydroid-session.log 2>&1 &
  for _ in $(seq 1 60); do
    sleep 2
    booted && return 0
  done
  die "Android 启动超时，见 /tmp/waydroid-session.log"
}
