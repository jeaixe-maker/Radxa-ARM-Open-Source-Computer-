#!/bin/bash
# 12-install-gpu-widget.sh —— 安装/检查桌面「Mali GPU 使用率」部件（2026-11-30）
#
# 装两样东西（都是用户级，不需要 sudo）：
#   1) ~/.local/bin/mali-gpu-stat
#        读 /sys/class/devfreq/CIXH5000:00/{cur_freq,trans_stat,available_frequencies}
#        和 /sys/class/misc/mali0/device/power/runtime_status，输出一行 JSON。
#        本机内核没有暴露 GPU busy 计数（debugfs 只有 root 能读），
#        所以“使用率”是按 simple_ondemand 调频做时间加权反推的估算值。
#   2) ~/.local/share/plasma/plasmoids/org.radxa.maligpu/
#        Plasma 5 桌面部件（QML），每秒跑一次 helper，显示百分比/频率/60 秒火花线。
#
# 用法：
#   ./12-install-gpu-widget.sh --install    # 复制文件；部件不存在则自动添加
#   ./12-install-gpu-widget.sh --check      # 只读自检（默认）
#   ./12-install-gpu-widget.sh --remove     # 删除部件与 helper
#
# 安装后如果桌面没出现部件：`systemctl --user restart plasma-plasmashell`
# 部件可以像其他桌面部件一样拖动/改大小；本机已放在 CPU/内存部件下面。

set -u

SRC="$(cd "$(dirname "$0")/.." && pwd)/桌面GPU部件"
PLASMOID_ID="org.radxa.maligpu"
DEST_PLASMOID="$HOME/.local/share/plasma/plasmoids/$PLASMOID_ID"
HELPER="$HOME/.local/bin/mali-gpu-stat"
CONF="$HOME/.config/plasma-org.kde.plasma.desktop-appletsrc"

die() { echo "✗ $*" >&2; exit 1; }
ok()  { echo "✓ $*"; }
warn(){ echo "! $*"; }

widget_in_config() { [ -f "$CONF" ] && grep -q "plugin=$PLASMOID_ID" "$CONF"; }

do_install() {
  [ -d "$SRC/$PLASMOID_ID" ] || die "源码目录缺失：$SRC/$PLASMOID_ID"
  [ -f "$SRC/mali-gpu-stat" ] || die "helper 缺失：$SRC/mali-gpu-stat"

  mkdir -p "$(dirname "$HELPER")" "$(dirname "$DEST_PLASMOID")"
  cp -a "$SRC/mali-gpu-stat" "$HELPER"
  chmod +x "$HELPER"
  ok "helper：$HELPER"

  rm -rf "$DEST_PLASMOID"
  cp -a "$SRC/$PLASMOID_ID" "$DEST_PLASMOID"
  ok "部件：$DEST_PLASMOID"

  if widget_in_config; then
    ok "桌面配置里已有该部件（不重复添加）"
  else
    qdbus org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell.evaluateScript \
      'var d=desktops()[0]; var ws=d.widgets(); var f=false; for(var i=0;i<ws.length;i++){ if(ws[i].type==="org.radxa.maligpu") f=true; } if(!f){ d.addWidget("org.radxa.maligpu"); print("added org.radxa.maligpu"); }' \
      >/dev/null 2>&1 || warn "addWidget 失败（plasmashell 没在跑？）"
    sleep 1
    if widget_in_config; then
      ok "已添加到桌面（默认位置，可拖动；也可参考文档里的 ItemGeometries 改坐标）"
    else
      warn "没加上；先重启 plasmashell 再执行一次：systemctl --user restart plasma-plasmashell"
    fi
  fi

  echo
  echo "验证：$0 --check"
  echo "如果部件显示空白：systemctl --user restart plasma-plasmashell 后再看 journalctl --user -n 50 | grep maligpu"
}

do_check() {
  local fail=0
  if [ -x "$HELPER" ]; then
    ok "helper 可执行：$HELPER"
    local out
    out=$("$HELPER" 2>/dev/null) || warn "helper 运行失败"
    echo "  输出：$out"
    case "$out" in
      *'"usage"'*) ;;
      *) warn "helper 输出不是预期 JSON"; fail=1 ;;
    esac
  else
    warn "helper 缺失：$HELPER"; fail=1
  fi

  if [ -f "$DEST_PLASMOID/metadata.json" ] && [ -f "$DEST_PLASMOID/contents/ui/main.qml" ]; then
    ok "部件文件齐全：$DEST_PLASMOID"
  else
    warn "部件文件不完整：$DEST_PLASMOID"; fail=1
  fi

  if widget_in_config; then
    ok "桌面配置里有 $PLASMOID_ID"
  else
    warn "桌面配置里没有 $PLASMOID_ID（跑 --install）"; fail=1
  fi

  if systemctl --user is-active plasma-plasmashell >/dev/null 2>&1; then
    ok "plasmashell 运行中"
  else
    warn "plasmashell 没在运行"
  fi

  echo
  echo "当前 GPU 状态：$(cat /sys/class/devfreq/CIXH5000:00/cur_freq 2>/dev/null | awk '{printf "%.0f MHz", $1/1000000}')"
  if [ "$fail" -eq 0 ]; then echo "结论：配置齐全 ✔"; else echo "结论：有缺项，跑 --install"; fi
  return "$fail"
}

do_remove() {
  qdbus org.kde.plasmashell /PlasmaShell org.kde.PlasmaShell.evaluateScript \
    'var d=desktops()[0]; var ws=d.widgets(); for(var i=0;i<ws.length;i++){ if(ws[i].type==="org.radxa.maligpu"){ ws[i].remove(); } }' \
    >/dev/null 2>&1 || true
  rm -rf "$DEST_PLASMOID" "$HELPER"
  ok "已删除部件与 helper（桌面配置里可能残留空条目，重启 plasmashell 即可清掉）"
}

ACTION="--check"
case "${1:-}" in
  --install) ACTION="--install" ;;
  --check|"") ACTION="--check" ;;
  --remove) ACTION="--remove" ;;
  -h|--help) sed -n '2,30p' "$0"; exit 0 ;;
  *) die "未知参数：$1（--install | --check | --remove）" ;;
esac

case "$ACTION" in
  --install) do_install ;;
  --check) do_check ;;
  --remove) do_remove ;;
esac
