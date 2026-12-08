#!/bin/bash
# Waydroid 安装脚本（Radxa Orion O6 / arm64_only 镜像）
set -Eeuo pipefail

ROOT_DIR=/home/radxa/GPT-SoVITS-v5-20261005/GPT-SoVITS-v2pro-20261006
LOG="$ROOT_DIR/TEMP/waydroid-install.log"
mkdir -p "$ROOT_DIR/TEMP"
exec >>"$LOG" 2>&1
chmod 0644 "$LOG" 2>/dev/null || true

echo "=================================================="
echo "[$(date '+%F %T')] Waydroid install start"
trap 'echo "[$(date +%T)] [FAIL] line $LINENO, exit $?"' ERR

USB=/media/radxa/Ventoy
SYS_ZIP="$USB/lineage-20.0-20260927-GAPPS-waydroid_arm64_only-system.zip"
VEN_ZIP="$USB/lineage-20.0-20260927-MAINLINE-waydroid_arm64_only-vendor.zip"
SYS_SHA=29bf7d8b0a795f2b6972acc6bebb3607afc357b8d91a5e95310335bda87a728d
VEN_SHA=bd502c53ada5019e0fad3beb6feb248ce45c9ea500870f4725e0d12624baef0a
IMG=/usr/share/waydroid-extra/images

echo "[1/5] 校验镜像文件 ..."
[ -f "$SYS_ZIP" ] || { echo "缺少 $SYS_ZIP"; exit 1; }
[ -f "$VEN_ZIP" ] || { echo "缺少 $VEN_ZIP"; exit 1; }
echo "$SYS_SHA  $SYS_ZIP" | sha256sum -c -
echo "$VEN_SHA  $VEN_ZIP" | sha256sum -c -

echo "[2/5] 添加 Waydroid 源并安装软件包 ..."
install -d -m 0755 /usr/share/keyrings
curl -fsSL https://repo.waydro.id/waydroid.gpg -o /usr/share/keyrings/waydroid.gpg
echo 'deb [signed-by=/usr/share/keyrings/waydroid.gpg] https://repo.waydro.id/ bookworm main' \
    > /etc/apt/sources.list.d/waydroid.list
apt-get update -o Acquire::Retries=3 || echo "[warn] apt update 有仓库失败，继续尝试安装"
DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends waydroid
waydroid --version

echo "[3/5] 解压 system.img / vendor.img 到 $IMG ..."
systemctl stop waydroid-container.service 2>/dev/null || true
rm -rf "$IMG"
install -d -m 0755 "$IMG"
python3 -m zipfile -e "$SYS_ZIP" "$IMG"
python3 -m zipfile -e "$VEN_ZIP" "$IMG"
chmod 0644 "$IMG"/*.img
ls -lh "$IMG"

echo "[4/5] 初始化 Waydroid（GAPPS，使用本地镜像）..."
mkdir -p /dev/binderfs
mountpoint -q /dev/binderfs || mount -t binder binder /dev/binderfs || true
waydroid init -s GAPPS -f

echo "[5/5] 启动容器 ..."
systemctl enable --now waydroid-container.service
sleep 5
systemctl --no-pager --full status waydroid-container.service | head -25 || true
waydroid status || true

echo "[$(date '+%F %T')] WAYDROID_INSTALL_DONE"
