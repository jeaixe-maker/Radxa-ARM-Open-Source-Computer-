#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
int main(void) {
    const char *e = getenv("ANDROID_SOCKET_lmkd");
    if (!e) return 1;
    int fd = atoi(e);
    if (fd < 0) return 1;
    listen(fd, 16);
    for (;;) {
        int c = accept(fd, NULL, NULL);
        if (c >= 0) {
            /* keep the connection open; AMS only needs a successful connect */
            static int keep[64];
            static int n = 0;
            if (n < 64) keep[n++] = c;
        } else {
            usleep(100000);
        }
    }
}
