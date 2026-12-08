#!/bin/bash
# 13-install-terminal-monitor.sh —— 把「系统监视器（终端）」升级成 btop + GPU 分屏（2026-11-30）
#
# 做四件事（全部用户级，不需要 sudo）：
#   1) ~/.local/bin/mali-top            下方面板（Mali 估算 + TITAN V nvidia-smi）
#   2) ~/.local/bin/system-monitor.sh   tmux 分屏入口（上 btop、下 mali-top）
#   3) ~/.config/tmux/sysmon.conf       tmux 专用配置（关状态栏/鼠标/边框/标题）
#   4) ~/.local/share/applications/btop-monitor.desktop
#       把「系统监视器（终端）」的 Exec 改成 konsole -e system-monitor.sh
#
# 用法：
#   ./13-install-terminal-monitor.sh --install   # 安装/修复
#   ./13-install-terminal-monitor.sh --check     # 只读自检（默认）
#   ./13-install-terminal-monitor.sh --remove    # 桌面条目退回 `konsole -e btop`，删新增文件
#
# 装完点桌面「系统监视器（终端）」图标；窗口里 q 退出 GPU 面板。

set -u

SRC="$(cd "$(dirname "$0")/.." && pwd)/终端GPU监视"
BIN="$HOME/.local/bin"
TMUX_CONF="$HOME/.config/tmux/sysmon.conf"
DESKTOP="$HOME/.local/share/applications/btop-monitor.desktop"

die() { echo "✗ $*" >&2; exit 1; }
ok()  { echo "✓ $*"; }
warn(){ echo "! $*"; }

desktop_has_monitor() { [ -f "$DESKTOP" ] && grep -q 'system-monitor.sh' "$DESKTOP"; }

do_install() {
  [ -d "$SRC" ] || die "源码目录缺失：$SRC"
  for f in mali-top system-monitor.sh sysmon.conf btop-monitor.desktop; do
    [ -f "$SRC/$f" ] || die "缺少 $SRC/$f"
  done
  command -v tmux >/dev/null 2>&1 || die "没有 tmux（apt install tmux）"

  mkdir -p "$BIN" "$(dirname "$TMUX_CONF")" "$(dirname "$DESKTOP")"
  install -m 755 "$SRC/mali-top" "$BIN/mali-top"
  install -m 755 "$SRC/system-monitor.sh" "$BIN/system-monitor.sh"
  install -m 644 "$SRC/sysmon.conf" "$TMUX_CONF"
  ok "已写：$BIN/mali-top"
  ok "已写：$BIN/system-monitor.sh"
  ok "已写：$TMUX_CONF"

  sed "s|/home/radxa/.local/bin/system-monitor.sh|$BIN/system-monitor.sh|" \
      "$SRC/btop-monitor.desktop" > "$DESKTOP"
  chmod 755 "$DESKTOP"
  ok "已写：$DESKTOP（Exec=konsole -e $BIN/system-monitor.sh）"

  command -v kbuildsycoca5 >/dev/null 2>&1 && kbuildsycoca5 --noincremental >/dev/null 2>&1 || true
  echo
  echo "完成。点桌面「系统监视器（终端）」图标即可（若菜单还是旧的，注销重登或再跑一次 kbuildsycoca5）。"
  echo "GPU 面板：q 或 Ctrl-C 退出；退出后重新点图标恢复分屏。"
}

do_check() {
  local fail=0
  for f in "$BIN/mali-top" "$BIN/system-monitor.sh" "$TMUX_CONF" "$DESKTOP"; do
    if [ -f "$f" ]; then ok "存在：$f"; else warn "缺失：$f"; fail=1; fi
  done
  [ -x "$BIN/mali-top" ] || { warn "mali-top 不可执行"; fail=1; }
  [ -x "$BIN/system-monitor.sh" ] || { warn "system-monitor.sh 不可执行"; fail=1; }
  command -v tmux >/dev/null 2>&1 && ok "tmux：$(command -v tmux)" || { warn "tmux 未安装"; fail=1; }
  if desktop_has_monitor; then
    ok "桌面条目已指向 system-monitor.sh"
  else
    warn "桌面条目没指向 system-monitor.sh（跑 --install）"; fail=1
  fi
  if "$BIN/mali-top" --once >/dev/null 2>&1; then ok "mali-top --once 正常"; else warn "mali-top 运行失败"; fail=1; fi
  echo
  if [ "$fail" -eq 0 ]; then echo "结论：配置齐全 ✔"; else echo "结论：有缺项，跑 --install"; fi
  return "$fail"
}

do_remove() {
  install -m 755 /dev/stdin "$DESKTOP" <<'EOF'
[Desktop Entry]
Type=Application
Name=系统监视器（终端）
Name[zh_CN]=系统监视器（终端）
Comment=btop —— 终端里的实时 CPU/内存/进程监视
Exec=konsole -e btop
Icon=utilities-system-monitor
Terminal=false
Categories=System;Monitor;
EOF
  rm -f "$BIN/mali-top" "$BIN/system-monitor.sh" "$TMUX_CONF"
  command -v kbuildsycoca5 >/dev/null 2>&1 && kbuildsycoca5 --noincremental >/dev/null 2>&1 || true
  ok "已回退：桌面条目改回 konsole -e btop，删除 mali-top / system-monitor.sh / sysmon.conf"
}

ACTION="--check"
case "${1:-}" in
  --install) ACTION="--install" ;;
  --check|"") ACTION="--check" ;;
  --remove) ACTION="--remove" ;;
  -h|--help) sed -n '2,22p' "$0"; exit 0 ;;
  *) die "未知参数：$1（--install | --check | --remove）" ;;
esac

case "$ACTION" in
  --install) do_install ;;
  --check) do_check ;;
  --remove) do_remove ;;
esac
