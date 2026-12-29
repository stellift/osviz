#include <errno.h>
#include <glib-unix.h>
#include <signal.h>
#include <unistd.h>

#include "host.h"

enum { MAX_POLLED = 8 };

struct watch {
    guint source;
    uint32_t bit;
    uint32_t *ready;
};

void io_ignore_hangups(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGHUP, SIG_IGN);
}

void io_set_env(const uint8_t *name, size_t name_len, const uint8_t *value, size_t value_len) {
    char *n = g_strndup((const char *)name, name_len);
    char *v = g_strndup((const char *)value, value_len);
    g_setenv(n, v, TRUE);
    g_free(n);
    g_free(v);
}

static gboolean mark_ready(int fd, GIOCondition condition, void *data) {
    struct watch *watch = data;
    *watch->ready |= watch->bit;
    watch->source = 0;
    return G_SOURCE_REMOVE;
}

uint32_t io_wait(const int32_t *fds, size_t len) {
    struct watch watches[MAX_POLLED] = {0};
    uint32_t ready = 0;
    if (len > MAX_POLLED) len = MAX_POLLED;
    for (size_t i = 0; i < len; i++) {
        if (fds[i] < 0) continue;
        watches[i] = (struct watch){.bit = 1u << i, .ready = &ready};
        watches[i].source = g_unix_fd_add(fds[i], G_IO_IN | G_IO_HUP | G_IO_ERR, mark_ready, &watches[i]);
    }
    while (!ready && !host_has_events()) g_main_context_iteration(NULL, TRUE);
    for (size_t i = 0; i < len; i++)
        if (watches[i].source) g_source_remove(watches[i].source);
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
