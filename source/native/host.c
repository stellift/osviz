#define _GNU_SOURCE
#include "host.h"

#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>

enum { MAX_CODE = 768, FORMAT_PNG = 1 };
enum event_kind { EVENT_FRAME = 1, EVENT_LOST = 2, EVENT_CLIPBOARD = 3 };

struct event {
    int32_t kind;
    int32_t first;
    int32_t second;
};

struct delivery {
    int fd;
    GBytes *content;
    void (*finished)(void *data);
    void *data;
};

static const char *const TEXT_TYPES[] = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING", NULL};
static const char *const PNG_TYPES[] = {"image/png", NULL};
static const struct host *const HOSTS[] = {&portal_host, &wlroots_host, &demo_host};

static const struct host *host;
static GQueue events = G_QUEUE_INIT;
static const uint8_t *frame;
static int frame_size;
static char *clipboard_types;
static GBytes *clipboard_content;
static bool pressed_keys[MAX_CODE];
static bool pressed_buttons[MAX_CODE];

static void push_event(int32_t kind, int32_t first, int32_t second) {
    struct event *event = g_new(struct event, 1);
    *event = (struct event){kind, first, second};
    g_queue_push_tail(&events, event);
}

void host_report_lost(void) {
    push_event(EVENT_LOST, 0, 0);
}

void host_publish_image(const struct image *image) {
    if (encoder_encode(image, &frame, &frame_size))
        push_event(EVENT_FRAME, 0, frame_size);
    else
        host_report_lost();
}

void host_publish_clipboard(const char *types, bool is_initial) {
    g_free(clipboard_types);
    clipboard_types = g_strdup(types);
    push_event(EVENT_CLIPBOARD, is_initial, (int32_t)strlen(types));
}

bool host_has_events(void) {
    return !g_queue_is_empty(&events);
}

static void *deliver(void *argument) {
    struct delivery *delivery = argument;
    size_t left;
    const uint8_t *next = g_bytes_get_data(delivery->content, &left);
    while (left > 0) {
        ssize_t n = write(delivery->fd, next, left);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        next += n;
        left -= (size_t)n;
    }
    close(delivery->fd);
    if (delivery->finished) delivery->finished(delivery->data);
    g_bytes_unref(delivery->content);
    g_free(delivery);
    return NULL;
}

void host_deliver_clipboard(int fd, void (*finished)(void *data), void *data) {
    struct delivery *delivery = g_new(struct delivery, 1);
    GBytes *content = clipboard_content ? g_bytes_ref(clipboard_content) : g_bytes_new(NULL, 0);
    *delivery = (struct delivery){fd, content, finished, data};
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
    pthread_t thread;
    if (pthread_create(&thread, NULL, deliver, delivery) == 0)
        pthread_detach(thread);
    else
        deliver(delivery);
}

int32_t host_start(int32_t kind, int32_t width, int32_t height, const uint8_t *output, size_t len) {
    char *name = g_strndup((const char *)output, len);
    host = HOSTS[kind];
    bool started = host->start(width, height, name);
    g_free(name);
    if (started) return 0;
    host->stop();
    host = NULL;
    return -1;
}

int32_t host_next_event(struct event *out) {
    struct event *event = g_queue_pop_head(&events);
    if (!event) return 0;
    *out = *event;
    g_free(event);
    return 1;
}

int32_t host_fd(void) {
    return host ? host->fd() : -1;
}

int32_t host_dispatch(void) {
    return host && host->dispatch() ? 0 : -1;
}

int32_t host_take_frame(uint8_t *buffer, size_t len) {
    if (!frame || (size_t)frame_size != len) return -1;
    memcpy(buffer, frame, len);
    frame = NULL;
    if (host->frame_taken) host->frame_taken();
    return 0;
}

int32_t host_take_clipboard_types(uint8_t *buffer, size_t len) {
    if (!clipboard_types || strlen(clipboard_types) != len) return -1;
    memcpy(buffer, clipboard_types, len);
    return 0;
}

int32_t host_read_clipboard(const uint8_t *type, size_t len) {
    char *name = g_strndup((const char *)type, len);
    int fd = host && host->read_clipboard ? host->read_clipboard(name) : -1;
    g_free(name);
    return fd;
}

void host_store_clipboard(int32_t format, const uint8_t *bytes, size_t len) {
    if (!host || !host->own_clipboard) return;
    g_clear_pointer(&clipboard_content, g_bytes_unref);
    clipboard_content = g_bytes_new(bytes, len);
    host->own_clipboard(format == FORMAT_PNG ? PNG_TYPES : TEXT_TYPES);
}

void host_move(int32_t x, int32_t y) {
    if (host && x >= 0 && y >= 0 && x <= POINTER_EXTENT && y <= POINTER_EXTENT) host->move(x, y);
}

void host_button(int32_t code, int32_t pressed) {
    if (!host || code < 0 || code >= MAX_CODE) return;
    pressed_buttons[code] = pressed;
    host->button(code, pressed);
}

void host_scroll(int32_t dx, int32_t dy) {
    if (host) host->scroll(dx, dy);
}

void host_key(int32_t code, int32_t pressed) {
    if (!host || code < 0 || code >= MAX_CODE) return;
    pressed_keys[code] = pressed;
    host->key(code, pressed);
}

void host_release_inputs(void) {
    for (int code = 0; code < MAX_CODE; code++) {
        if (pressed_keys[code]) host_key(code, 0);
        if (pressed_buttons[code]) host_button(code, 0);
    }
}

void host_stop(void) {
    if (!host) return;
    host_release_inputs();
    host->stop();
    host = NULL;
    frame = NULL;
    encoder_reset();
    g_queue_clear_full(&events, g_free);
    g_clear_pointer(&clipboard_types, g_free);
}
