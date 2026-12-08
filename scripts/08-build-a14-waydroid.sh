#!/usr/bin/env bash
# Android 14 / LineageOS 21 arm64 Waydroid 镜像构建脚本（构建机用）。
#
# 说明：这是本次实际使用过的流程，但没有最终完成：
# - 源码同步到 ~134GB 后，构建机被关闭；
# - `repo sync --depth` 不支持（--depth 是 repo init 的参数）；
# - ghfast.top 会 TLS 失败，改用 gh-proxy.com / gh-proxy.org；
# - AOSP 走清华镜像；
# - CTS / Cuttlefish / OpenCL-CTS 用 local manifest 排除。
#
# 用法：
#   sudo apt install ...   # 见 Waydroid 文档构建依赖
#   ./08-build-a14-waydroid.sh /run/media/yjsp/西数sn550/lineage21
#
# 产物：out/target/product/waydroid_arm64*/system.img、vendor.img
set -euo pipefail

WORK="${1:-$PWD/lineage21}"
REPO_BIN="${REPO_BIN:-repo}"
JOBS="${JOBS:-128}"

mkdir -p "$WORK"
cd "$WORK"
git config --global user.name  >/dev/null 2>&1 || git config --global user.name  builder
git config --global user.email >/dev/null 2>&1 || git config --global user.email builder@localhost

# 国内加速
git config --global url."https://mirrors.tuna.tsinghua.edu.cn/git/AOSP/".insteadOf "https://android.googlesource.com/" || true
git config --global url."https://gh-proxy.com/https://github.com/".insteadOf "https://github.com/" || true

if [ ! -d .repo ]; then
  "$REPO_BIN" init -u https://github.com/LineageOS/android.git \
      -b lineage-21.0 --git-lfs --depth=1
fi

# 只同步 build/make，随后拉 Waydroid 的 lineage-21 manifest
"$REPO_BIN" sync build/make -j"$JOBS"
wget -qO- https://raw.githubusercontent.com/Waydroid-ATV/android_vendor_waydroid/lineage-21/manifest_scripts/generate-manifest.sh | bash

mkdir -p .repo/local_manifests
cat >.repo/local_manifests/99-skip.xml <<'XML'
<?xml version="1.0" encoding="UTF-8"?>
<manifest>
  <remove-project name="platform/cts" />
  <remove-project name="device/google/cuttlefish" />
  <remove-project name="device/google/cuttlefish_prebuilts" />
  <remove-project name="device/google/cuttlefish_vmm" />
  <remove-project name="platform/external/OpenCL-CTS" />
</manifest>
XML

# 注意：repo sync 没有 --depth；浅克隆由 repo init --depth=1 控制
"$REPO_BIN" sync -j"$JOBS" -c --no-tags

source build/envsetup.sh
apply-waydroid-patches

# A14 的 lunch 目标（WayDroid-ATV BUILDING.md）
if ! lunch lineage_waydroid_arm64-bp1a-userdebug 2>/dev/null; then
  if ! lunch lineage_waydroid_arm64_only-bp1a-userdebug 2>/dev/null; then
    lunch lineage_waydroid_arm64-userdebug
  fi
fi

make systemimage -j"$JOBS"
make vendorimage -j"$JOBS"

echo "完成。system.img / vendor.img 在："
find out/target/product -maxdepth 2 -name system.img -o -name vendor.img
