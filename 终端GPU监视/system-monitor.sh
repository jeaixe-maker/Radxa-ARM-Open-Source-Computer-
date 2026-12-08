#!/bin/bash
# 「系统监视器（终端）」入口：上 btop（CPU/内存/进程），下 mali-top（Mali GPU + TITAN V）
# 由 ~/.local/share/applications/btop-monitor.desktop 调用：konsole -e 本脚本
exec tmux -f "$HOME/.config/tmux/sysmon.conf" \
  new-session -s "sysmon-$$" "btop" \; \
  split-window -v -l 9 "mali-top"
