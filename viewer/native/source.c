#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <glib-unix.h>
#include <signal.h>
#include <spawn.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "events.h"

enum { MAX_ARGS = 64 };

extern char **environ;
static pid_t source_pid = -1;
static int from_source = -1;
static int to_source = -1;
static GByteArray *outgoing;
static guint flush_watch;

static gboolean announce_data(int fd, GIOCondition condition, void *data) {
    events_push(EVENT_SOURCE_READY, 0, 0);
    return G_SOURCE_REMOVE;
}

static void watch_source(void) {
    g_unix_fd_add(from_source, G_IO_IN | G_IO_HUP | G_IO_ERR, announce_data, NULL);
}

int32_t source_start(const uint8_t *nul_separated, size_t len) {
    char *args = g_malloc0(len + 1);
    char *argv[MAX_ARGS + 1];
    int argc = 0, input[2], output[2];
    memcpy(args, nul_separated, len);
    for (size_t i = 0; i < len && argc < MAX_ARGS; i += strlen(args + i) + 1) argv[argc++] = args + i;
    argv[argc] = NULL;
    signal(SIGPIPE, SIG_IGN);
    if (argc == 0 || pipe2(input, O_CLOEXEC) != 0 || pipe2(output, O_CLOEXEC) != 0) {
        g_free(args);
        return -1;
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, input[0], 0);
    posix_spawn_file_actions_adddup2(&actions, output[1], 1);
    int failed = posix_spawnp(&source_pid, argv[0], &actions, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    g_free(args);
    close(input[0]);
    close(output[1]);
    if (failed) return -1;
    to_source = input[1];
    from_source = output[0];
    outgoing = g_byte_array_new();
    g_unix_set_fd_nonblocking(to_source, TRUE, NULL);
    watch_source();
    return 0;
}

int64_t source_read(uint8_t *buffer, size_t len) {
    ssize_t n;
    do n = read(from_source, buffer, len);
    while (n < 0 && errno == EINTR);
    if (n > 0) watch_source();
    return n;
}

static gboolean flush_outgoing(int fd, GIOCondition condition, void *data) {
    ssize_t n = write(to_source, outgoing->data, outgoing->len);
    if (n < 0 && (errno == EINTR || errno == EAGAIN)) return G_SOURCE_CONTINUE;
    if (n > 0) g_byte_array_remove_range(outgoing, 0, (guint)n);
    if (n > 0 && outgoing->len > 0) return G_SOURCE_CONTINUE;
    g_byte_array_set_size(outgoing, 0);
    flush_watch = 0;
    return G_SOURCE_REMOVE;
}

void source_write(const uint8_t *bytes, size_t len) {
    g_byte_array_append(outgoing, bytes, (guint)len);
    if (!flush_watch) flush_watch = g_unix_fd_add(to_source, G_IO_OUT | G_IO_ERR, flush_outgoing, NULL);
}

void source_stop(void) {
    if (source_pid <= 0) return;
    if (flush_watch) g_source_remove(flush_watch);
    close(to_source);
    close(from_source);
    waitpid(source_pid, NULL, 0);
    source_pid = -1;
}
