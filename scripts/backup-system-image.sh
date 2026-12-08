#!/bin/bash
# Orion O6 整盘镜像备份 —— 【备选方案】
#
# 本机的标准备份流程是：关机 → 拆下 NVMe → 接到另一台机器做二进制镜像
# （见 `系统镜像备份-说明.md`）。本脚本用于"不方便拆盘"时的在线镜像，
# 镜像的是运行中的系统，文件系统一致性不如离线镜像，正式备份优先拆盘。
#
# 用法：
#   scripts/backup-system-image.sh --check                     只检查环境（推荐先跑）
#   scripts/backup-system-image.sh /mnt/backup                 整盘镜像 → 目标目录
#   scripts/backup-system-image.sh /mnt/backup --rootfs        只备份根分区（更小，不含引导分区）
#
# 目标目录必须是外接盘/网络盘：本机根分区空间不够放自己的镜像。
set -euo pipefail

DISK=${DISK:-/dev/nvme0n1}          # 整盘设备；可用 DISK=... 覆盖
STAMP=$(date +%Y%m%d-%H%M)
MIN_FREE_GB=${MIN_FREE_GB:-160}     # 整盘镜像压缩后按 150 GB 估；--rootfs 时按 60 GB

say()  { printf '%s\n' "$*"; }
die()  { printf '✗ %s\n' "$*" >&2; exit 1; }

need() { command -v "$1" >/dev/null 2>&1 || die "缺工具：$1（sudo apt install $2）"; }

check_env() {
  say "== 环境检查 =="
  for t in dd zstd sha256sum lsblk; do
    if command -v "$t" >/dev/null 2>&1; then say "  ✓ $t"; else say "  ✗ 缺 $t"; fi
  done
  [ -e "$DISK" ] && say "  ✓ 磁盘 $DISK（$(lsblk -dno SIZE "$DISK")）" || say "  ✗ 找不到 $DISK"
  say "  ── 分区 ──"
  lsblk -o NAME,SIZE,FSTYPE,MOUNTPOINT,LABEL "$DISK" | sed 's/^/    /'
  say "  ── 内存中的待写数据 ──"
  say "    建议先 sync，并关掉 刻鱼鱼（合成/识别正在写盘时不要镜像）"
}

if [ "${1:-}" = "--check" ] || [ $# -eq 0 ]; then
  check_env
  say ""
  say "整盘镜像预计：压缩后约 30~45 GB（按 82 GB 已用、zstd -3 估）"
  say "根分区镜像预计：压缩后约 28~40 GB"
  say "接上外接盘后：sudo mkdir -p /mnt/backup && sudo mount /dev/sdX1 /mnt/backup"
  say "然后：scripts/backup-system-image.sh /mnt/backup"
  exit 0
fi

TARGET=$1; shift || true
MODE=full
[ "${1:-}" = "--rootfs" ] && MODE=rootfs
case "$MODE" in
  full)   NEED_GB=$MIN_FREE_GB ;;
  rootfs) NEED_GB=$(( MIN_FREE_GB / 2 )) ;;
esac

[ -d "$TARGET" ] || die "目标目录不存在：$TARGET"
FREE_GB=$(df -BG --output=avail "$TARGET" | tail -1 | tr -dc '0-9')
[ "${FREE_GB:-0}" -ge "$NEED_GB" ] || die "目标空间不足：可用 ${FREE_GB} GB，需要约 ${NEED_GB} GB"

OUT="$TARGET/orion-o6-$STAMP"
mkdir -p "$OUT"
say "== 开始备份 $MODE → $OUT =="
sync

if [ "$MODE" = full ]; then
  SRC="$DISK"; SIZE=$(blockdev --getsize64 "$SRC")
  say "  整盘 $SRC（$((SIZE/1024/1024/1024)) GB），压缩中（可中断，重跑会重新开始）…"
  dd if="$SRC" bs=16M status=progress conv=sparse 2>"$OUT/dd.log" | zstd -T0 -3 -q -o "$OUT/system.img.zst"
  KIND=full
else
  SRC=$(findmnt -n -o SOURCE /)
  say "  根分区 $SRC，压缩中…"
  dd if="$SRC" bs=16M status=progress conv=sparse 2>"$OUT/dd.log" | zstd -T0 -3 -q -o "$OUT/rootfs.img.zst"
  KIND=rootfs
fi

say "  计算校验和…"
( cd "$OUT" && sha256sum ./*.img.zst > SHA256SUMS )

# 元数据：没有它，镜像没法可靠恢复
{
  echo "# 备份元数据 $STAMP"
  echo "kind=$KIND"
  echo "disk=$DISK"
  echo "disksize=$(blockdev --getsize64 "$DISK")"
  echo "--- lsblk ---"; lsblk -o NAME,SIZE,FSTYPE,LABEL,UUID,MOUNTPOINT "$DISK"
  echo "--- /proc/partitions ---"; cat /proc/partitions
  echo "--- 引导 ---"; ls -la /boot /boot/efi /config 2>/dev/null
  echo "--- 内核 ---"; uname -a; cat /etc/kernel/cmdline 2>/dev/null
  echo "--- 已装内核包 ---"; dpkg -l | grep -E "linux-image|linux-headers" || true
} > "$OUT/meta.txt" 2>&1

say ""
say "✓ 完成：$OUT"
ls -lh "$OUT" | sed 's/^/  /'
say ""
say "恢复方法（在救援 U 盘里，确认目标盘空盘后）："
say "  zstd -dc system.img.zst | sudo dd of=/dev/nvme0n1 bs=16M status=progress"
say "  # 或只恢复根分区：zstd -dc rootfs.img.zst | sudo dd of=/dev/nvme0n1p3 bs=16M status=progress"
say "  # 恢复后先 e2fsck /dev/nvme0n1p3 检查文件系统"
