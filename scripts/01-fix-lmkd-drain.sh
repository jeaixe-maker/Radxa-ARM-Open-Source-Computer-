#!/usr/bin/env bash
# 修复 lmkd stub 导致的 system_server 死锁。
# 旧 stub 只 accept 不读 socket；LmkdConnection 写满后卡在 sendmsg，
# 持有 ActivityManagerProcLock，所有 App 启动都会卡死。
# 本脚本编译“每连接 reader 线程持续排空”的 static stub 并部署。
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
. "$HERE/00-env.sh"

[ "$(id -u)" -eq 0 ] || die "请用 root 运行：sudo $0"

SRC=$(mktemp /tmp/lmkd_stub_drain.XXXX.c)
BIN=$(mktemp /tmp/lmkd_stub_drain.XXXX)
DEST="$WY_OVERLAY/system/bin/lmkd"
STAMP=$(date +%Y%m%d-%H%M%S)

cat >"$SRC" <<'C'
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>

static void *reader(void *arg)
{
    int fd = (int)(long)arg;
    char buf[8192];
    while (read(fd, buf, sizeof(buf)) > 0) { }
    close(fd);
    return NULL;
}

int main(void)
{
    const char *e = getenv("ANDROID_SOCKET_lmkd");
    if (!e) return 1;
    int lfd = atoi(e);
    if (lfd < 0) return 1;
    listen(lfd, 16);
    for (;;) {
        int c = accept(lfd, NULL, NULL);
        if (c < 0) { usleep(100000); continue; }
        pthread_t t;
        if (pthread_create(&t, NULL, reader, (void *)(long)c) == 0)
            pthread_detach(t);
        else
            close(c);
    }
}
C

command -v gcc >/dev/null || die "需要 gcc（aarch64 本机编译）"
gcc -O2 -static -pthread -s -o "$BIN" "$SRC"

mkdir -p "$(dirname "$DEST")"
if [ -f "$DEST" ]; then
  cp -a "$DEST" "$DEST.bak-$STAMP"
  say "备份旧 lmkd：$DEST.bak-$STAMP"
fi
install -m 0755 "$BIN" "$DEST"

say "已部署：$DEST"
file "$DEST"
say "重启容器使其生效"
systemctl restart waydroid-container.service
sleep 3
say "完成。之后：waydroid session start & waydroid show-full-ui"
rm -f "$SRC" "$BIN"
