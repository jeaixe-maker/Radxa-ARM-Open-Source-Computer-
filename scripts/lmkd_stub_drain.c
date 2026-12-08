#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <pthread.h>
#include <sys/socket.h>

static void *reader(void *arg) {
    int fd = (int)(long)arg;
    char buf[8192];
    while (read(fd, buf, sizeof(buf)) > 0) { }
    close(fd);
    return NULL;
}

int main(void) {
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
