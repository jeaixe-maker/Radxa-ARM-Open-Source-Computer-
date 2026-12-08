#!/bin/bash
# 11-fix-firefox-gpu.sh —— 给本机 Firefox 打开 GPU 硬件加速（2026-11-30）
#
# 背景：这台 Orion O6 的“显卡”有两块——
#   * NVIDIA TITAN V（PCI c1:00.0，只做 CUDA，不接显示器）
#   * Mali-G720-Immortalis（显示核显；桌面 GL 走 Mesa zink → Mali Vulkan）
# Firefox 的 gfxInfo 会按 PCI 把 TITAN V 当系统显卡，命中 OLD_NVIDIA 黑名单，
# 把 WebRender / WebGL / WebGPU / DMABUF 全 blocklist → 软件渲染（CPU 100%+）。
# 另外 CIX 的 EGL 分发在 Wayland 平台默认选 ARM 专有 EGL（只有 GLES），
# Firefox 合成器创建 EGLConfig 失败，同样回退软件渲染。
#
# 本脚本只写用户级文件（不 sudo、不改系统、不改驱动）：
#   1) <profile>/user.js                      —— 4 条强制 pref
#   2) ~/.local/share/applications/firefox-esr.desktop
#                                             —— Exec 里带 __EGL_VENDOR_LIBRARY_FILENAMES
#   3) ~/.local/bin/firefox-esr               —— 终端启动也带同样环境
#
# 用法：
#   ./11-fix-firefox-gpu.sh --check            # 只读自检（默认）
#   ./11-fix-firefox-gpu.sh --apply            # 写入/修复（带 .bak-时间戳 备份）
#   ./11-fix-firefox-gpu.sh --apply --profile ~/.mozilla/firefox/xxx.default-esr
#   ./11-fix-firefox-gpu.sh --rollback         # 删除本脚本写的 3 处配置
#
# 改完必须重启 Firefox 才生效。

set -u

MARK_BEGIN="// >>> dsh-firefox-gpu >>>"
MARK_END="// <<< dsh-firefox-gpu <<<"
EGL_JSON="/usr/share/glvnd/egl_vendor.d/50_mesa.json"
SYS_DESKTOP="/usr/share/applications/firefox-esr.desktop"
USER_DESKTOP="$HOME/.local/share/applications/firefox-esr.desktop"
WRAPPER="$HOME/.local/bin/firefox-esr"
FF_BIN="/usr/lib/firefox-esr/firefox-esr"
PROFILE=""

die() { echo "✗ $*" >&2; exit 1; }
ok()  { echo "✓ $*"; }
warn(){ echo "! $*"; }

pick_profile() {
  # 1) 显式指定
  if [ -n "${PROFILE}" ]; then
    [ -d "${PROFILE}" ] || die "profile 不存在：${PROFILE}"
    return
  fi
  # 2) profiles.ini 里 Install*Default / Profile0 的 Path
  local ini="$HOME/.mozilla/firefox/profiles.ini" def="" p=""
  if [ -f "${ini}" ]; then
    def=$(awk '
      /^\[Install/ { ininst=1; next }
      /^\[/       { ininst=0 }
      ininst && /^Default=/ { sub(/^Default=/, ""); print; exit }
    ' "${ini}")
    if [ -n "${def}" ]; then
      p=$(python3 - "${ini}" "${def}" <<'PY'
import sys
try:
    import configparser
except ImportError:
    sys.exit(0)
ini, want = sys.argv[1], sys.argv[2]
cp = configparser.ConfigParser()
cp.read(ini, encoding="utf-8")
for sec in cp.sections():
    if sec.lower().startswith("profile") and cp[sec].get("Path", "").strip() == want:
        print(cp[sec]["Path"].strip())
        break
PY
)
    fi
    # 3) 兜底：第一个 *.default-esr
    [ -z "${p}" ] && p=$(awk -F= '/^Path=/{print $2}' "${ini}" | head -1)
  fi
  [ -z "${p}" ] && p=$(ls -d "$HOME/.mozilla/firefox/"*.default-esr 2>/dev/null | head -1)
  [ -n "${p}" ] || die "找不到 Firefox profile（可用 --profile 指定）"
  case "${p}" in /*) PROFILE="${p}" ;; *) PROFILE="$HOME/.mozilla/firefox/${p}" ;; esac
  [ -d "${PROFILE}" ] || die "profile 目录不存在：${PROFILE}"
}

write_userjs() {
  local f="$PROFILE/user.js"
  [ -f "${f}" ] && cp -a "${f}" "${f}.bak-$(date +%Y%m%d-%H%M%S)"
  python3 - "$f" "${MARK_BEGIN}" "${MARK_END}" <<'PY'
import sys
path, begin, end = sys.argv[1], sys.argv[2], sys.argv[3]
block = f"""{begin}
// 2026-11-30 浏览器 GPU 硬件加速（由 ~/Desktop/ARM/scripts/11-fix-firefox-gpu.sh 写入）
// 原因：本机 NVIDIA TITAN V 只做计算，但 Firefox gfxInfo 把它当系统显卡并命中
// OLD_NVIDIA 黑名单，WebRender/WebGL/WebGPU 全部落到 CPU 软件渲染。
// 配合启动环境 __EGL_VENDOR_LIBRARY_FILENAMES=.../50_mesa.json（见 desktop 文件），
// 让 Wayland 下的 Firefox 用 Mesa EGL(zink→Mali) 而不是 ARM 专有 EGL。
// 回滚：删掉本块或整个文件，然后重启 Firefox。
user_pref("gfx.webrender.all", true);
user_pref("gfx.webrender.software", false);
user_pref("layers.acceleration.force-enabled", true);
user_pref("webgl.force-enabled", true);
{end}
"""
try:
    old = open(path, encoding="utf-8").read()
except FileNotFoundError:
    old = ""
if begin in old and end in old:
    head, rest = old.split(begin, 1)
    _, tail = rest.split(end, 1)
    new = head.rstrip("\n") + ("\n" if head.strip() else "") + block + tail.lstrip("\n")
else:
    new = (old.rstrip("\n") + "\n\n" if old.strip() else "") + block
open(path, "w", encoding="utf-8").write(new)
PY
  ok "user.js 已写入：$f"
}

write_desktop() {
  [ -f "${SYS_DESKTOP}" ] || die "系统 desktop 文件不存在：${SYS_DESKTOP}"
  mkdir -p "$(dirname "${USER_DESKTOP}")"
  [ -f "${USER_DESKTOP}" ] && cp -a "${USER_DESKTOP}" "${USER_DESKTOP}.bak-$(date +%Y%m%d-%H%M%S)"
  python3 - "${SYS_DESKTOP}" "${USER_DESKTOP}" "${EGL_JSON}" "${FF_BIN}" <<'PY'
import sys
src, dst, egl, bin_ = sys.argv[1:5]
s = open(src, encoding="utf-8").read()
old = f"Exec={bin_} %u"
new = f"Exec=env __EGL_VENDOR_LIBRARY_FILENAMES={egl} {bin_} %u"
if old not in s:
    # 兼容 Exec 行不同的发行版：替换第一条以 Exec= 开头的行
    lines = s.splitlines()
    for i, ln in enumerate(lines):
        if ln.startswith("Exec=") and 'firefox' in ln:
            lines[i] = new
            break
    s = "\n".join(lines) + "\n"
else:
    s = s.replace(old, new)
open(dst, "w", encoding="utf-8").write(s)
PY
  ok "桌面条目已写入：${USER_DESKTOP}"
}

write_wrapper() {
  mkdir -p "$(dirname "${WRAPPER}")"
  [ -f "${WRAPPER}" ] && cp -a "${WRAPPER}" "${WRAPPER}.bak-$(date +%Y%m%d-%H%M%S)"
  cat > "${WRAPPER}" <<EOF
#!/bin/sh
# 2026-11-30：Firefox 需要 Mesa EGL（zink → Mali-G720）才能硬件合成。
# 详见 ~/Desktop/ARM/浏览器GPU加速-修复记录-20261130.md
export __EGL_VENDOR_LIBRARY_FILENAMES=${EGL_JSON}
exec ${FF_BIN} "\$@"
EOF
  chmod +x "${WRAPPER}"
  ok "终端 wrapper 已写入：${WRAPPER}"
}

check() {
  local fail=0
  pick_profile
  echo "== profile: ${PROFILE}"
  if [ -f "${PROFILE}/user.js" ] && grep -q 'gfx.webrender.all' "${PROFILE}/user.js" \
     && grep -q 'webgl.force-enabled' "${PROFILE}/user.js"; then
    ok "user.js 含强制 pref"
  else
    warn "user.js 缺失/不完整"; fail=1
  fi

  if [ -f "${USER_DESKTOP}" ] && grep -q '__EGL_VENDOR_LIBRARY_FILENAMES=' "${USER_DESKTOP}"; then
    ok "用户级 desktop 条目带 __EGL_VENDOR_LIBRARY_FILENAMES"
  else
    warn "desktop 条目缺失或不带 EGL 环境"; fail=1
  fi

  if [ -x "${WRAPPER}" ]; then ok "wrapper 可执行：${WRAPPER}"; else warn "wrapper 缺失"; fail=1; fi

  echo ""
  echo "== 当前运行的 Firefox"
  local pids; pids=$(pgrep -f '^/usr/lib/firefox-esr/firefox-esr$' || true)
  if [ -z "${pids}" ]; then
    warn "没有运行中的 Firefox（配置将在下次启动生效）"
  else
    local p; p=$(echo "${pids}" | head -1)
    if tr '\0' '\n' < "/proc/${p}/environ" 2>/dev/null | grep -q '__EGL_VENDOR_LIBRARY_FILENAMES='; then
      ok "进程 ${p} 已带 EGL 环境"
    else
      warn "进程 ${p} 没有 EGL 环境（需要重启 Firefox）"; fail=1
    fi
    if grep -qE 'libgallium|libEGL_mesa' "/proc/${p}/maps" 2>/dev/null; then
      ok "进程 ${p} 已加载 Mesa EGL / gallium（硬件合成路径）"
    else
      warn "进程 ${p} 未加载 Mesa EGL（仍是软件渲染或不支持）"; fail=1
    fi
    if ls -l "/proc/${p}/fd" 2>/dev/null | grep -q 'mali0'; then
      ok "进程 ${p} 持有 /dev/mali0（GPU 真在用）"
    else
      warn "进程 ${p} 未持有 /dev/mali0"
    fi
  fi

  echo ""
  echo "== Mali 频率（空闲 72 MHz；干活 216~1000 MHz）"
  cat /sys/class/misc/mali0/device/devfreq/*/cur_freq 2>/dev/null || warn "读不到 mali devfreq"

  echo ""
  if [ "${fail}" -eq 0 ]; then
    echo "结论：配置齐全 ✔ （about:support → Graphics 应为 Compositing: WebRender）"
  else
    echo "结论：有缺项，跑 --apply 修复后重启 Firefox"
  fi
  return "${fail}"
}

apply_all() {
  pick_profile
  echo "== profile: ${PROFILE}"
  write_userjs
  write_desktop
  write_wrapper
  echo ""
  echo "完成。请完全退出并重开 Firefox（或注销重登）。"
  echo "验证：地址栏 about:support → Graphics："
  echo "  Compositing            = WebRender"
  echo "  WebGL 1 Driver Renderer = Mesa -- zink Vulkan ... Mali-G720-Immortalis"
  echo "自检：$0 --check"
}

rollback() {
  pick_profile
  rm -f "${PROFILE}/user.js" "${USER_DESKTOP}" "${WRAPPER}"
  echo "已删除 3 处配置（备份文件 .bak-* 保留）。重启 Firefox 生效。"
}

ACTION="--check"
while [ $# -gt 0 ]; do
  case "$1" in
    --check) ACTION="--check" ;;
    --apply) ACTION="--apply" ;;
    --rollback) ACTION="--rollback" ;;
    --profile) shift; PROFILE="${1:-}" ;;
    -h|--help) sed -n '2,30p' "$0"; exit 0 ;;
    *) die "未知参数：$1（--check | --apply | --rollback | --profile DIR）" ;;
  esac
  shift
done

case "${ACTION}" in
  --check) check ;;
  --apply) apply_all ;;
  --rollback) rollback ;;
esac
