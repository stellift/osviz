#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { MAX_POLLED = 8 };

void io_ignore_hangups(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGHUP, SIG_IGN);
}

void io_set_env(const uint8_t *name, size_t name_len, const uint8_t *value, size_t value_len) {
    char *n = strndup((const char *)name, name_len);
    char *v = strndup((const char *)value, value_len);
    setenv(n, v, 1);
    free(n);
    free(v);
}

int32_t io_open_fifo(const uint8_t *path, size_t len) {
    char *p = strndup((const char *)path, len);
    int fd = -1;
    struct stat info;
    if ((mkfifo(p, 0600) == 0 || errno == EEXIST) && lstat(p, &info) == 0 && S_ISFIFO(info.st_mode) &&
        info.st_uid == getuid())
        fd = open(p, O_RDWR | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW);
    free(p);
    return fd;
}

uint32_t io_wait(const int32_t *fds, size_t len) {
    struct pollfd polled[MAX_POLLED];
    uint32_t ready = 0;
    if (len > MAX_POLLED) len = MAX_POLLED;
    for (size_t i = 0; i < len; i++) polled[i] = (struct pollfd){.fd = fds[i], .events = POLLIN};
    if (poll(polled, len, -1) < 0) return 0;
    for (size_t i = 0; i < len; i++)
        if (polled[i].revents) ready |= 1u << i;
    return ready;
}

int64_t io_read(int32_t fd, uint8_t *buffer, size_t len) {
    ssize_t n;
    do n = read(fd, buffer, len);
    while (n < 0 && errno == EINTR);
    return n;
}

int32_t io_write(int32_t fd, const uint8_t *bytes, size_t len) {
    while (len > 0) {
        ssize_t n = write(fd, bytes, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        bytes += n;
        len -= (size_t)n;
    }
    return 0;
}

void io_close(int32_t fd) {
    if (fd >= 0) close(fd);
}
