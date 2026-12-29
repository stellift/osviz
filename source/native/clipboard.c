#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "desktop.h"
#include "ext-data-control-v1.h"

enum { FORMAT_PNG = 1 };

static const char OWN_MARKER[] = "application/x-osviz";
static const char *const TEXT_TYPES[] = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING", "STRING", "TEXT"};
static const char PNG_TYPE[] = "image/png";

struct offer {
    struct ext_data_control_offer_v1 *proxy;
    char *types;
    size_t len;
    bool is_own;
};

struct content {
    size_t len;
    uint8_t bytes[];
};

struct delivery {
    int fd;
    struct content *content;
};

static struct {
    struct ext_data_control_device_v1 *device;
    struct offer *offer;
    bool is_opening;
} clipboard;

static struct content *copy_content(const uint8_t *bytes, size_t len) {
    struct content *content = malloc(sizeof *content + len);
    if (!content) return NULL;
    content->len = len;
    memcpy(content->bytes, bytes, len);
    return content;
}

static void free_offer(struct offer *offer) {
    if (!offer) return;
    ext_data_control_offer_v1_destroy(offer->proxy);
    free(offer->types);
    free(offer);
}

static void on_offered_type(void *data, struct ext_data_control_offer_v1 *proxy, const char *type) {
    struct offer *offer = data;
    size_t len = strlen(type);
    if (!strcmp(type, OWN_MARKER)) offer->is_own = true;
    char *grown = realloc(offer->types, offer->len + len + 1);
    if (!grown) return;
    memcpy(grown + offer->len, type, len);
    grown[offer->len + len] = '\n';
    offer->types = grown;
    offer->len += len + 1;
}
static const struct ext_data_control_offer_v1_listener offer_listener = {on_offered_type};

static void on_data_offer(void *data, struct ext_data_control_device_v1 *device,
                          struct ext_data_control_offer_v1 *proxy) {
    struct offer *offer = calloc(1, sizeof *offer);
    offer->proxy = proxy;
    ext_data_control_offer_v1_add_listener(proxy, &offer_listener, offer);
}

static void on_selection(void *data, struct ext_data_control_device_v1 *device,
                         struct ext_data_control_offer_v1 *proxy) {
    free_offer(clipboard.offer);
    clipboard.offer = proxy ? ext_data_control_offer_v1_get_user_data(proxy) : NULL;
    if (clipboard.offer && !clipboard.offer->is_own)
        desktop_push_event(EVENT_CLIPBOARD_OFFER, clipboard.is_opening, (int32_t)clipboard.offer->len);
}

static void on_primary_selection(void *data, struct ext_data_control_device_v1 *device,
                                 struct ext_data_control_offer_v1 *proxy) {
    if (proxy) free_offer(ext_data_control_offer_v1_get_user_data(proxy));
}

static void on_finished(void *data, struct ext_data_control_device_v1 *device) {
    clipboard_close();
}
static const struct ext_data_control_device_v1_listener device_listener = {
    .data_offer = on_data_offer,
    .selection = on_selection,
    .finished = on_finished,
    .primary_selection = on_primary_selection,
};

static void *deliver(void *data) {
    struct delivery *delivery = data;
    const uint8_t *next = delivery->content->bytes;
    size_t left = delivery->content->len;
    while (left > 0) {
        ssize_t n = write(delivery->fd, next, left);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        next += n;
        left -= (size_t)n;
    }
    close(delivery->fd);
    free(delivery->content);
    free(delivery);
    return NULL;
}

static void on_send(void *data, struct ext_data_control_source_v1 *source, const char *type, int32_t fd) {
    const struct content *content = data;
    struct delivery *delivery = malloc(sizeof *delivery);
    *delivery = (struct delivery){fd, copy_content(content->bytes, content->len)};
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
    pthread_t thread;
    if (delivery->content && pthread_create(&thread, NULL, deliver, delivery) == 0) {
        pthread_detach(thread);
        return;
    }
    close(fd);
    free(delivery->content);
    free(delivery);
}

static void on_cancelled(void *data, struct ext_data_control_source_v1 *source) {
    free(data);
    ext_data_control_source_v1_destroy(source);
}
static const struct ext_data_control_source_v1_listener source_listener = {on_send, on_cancelled};

void clipboard_open(void) {
    if (!desktop.clipboard_manager) return;
    clipboard.is_opening = true;
    clipboard.device = ext_data_control_manager_v1_get_data_device(desktop.clipboard_manager, desktop.seat);
    ext_data_control_device_v1_add_listener(clipboard.device, &device_listener, NULL);
    wl_display_roundtrip(desktop.display);
    clipboard.is_opening = false;
}

void clipboard_close(void) {
    free_offer(clipboard.offer);
    if (clipboard.device) ext_data_control_device_v1_destroy(clipboard.device);
    memset(&clipboard, 0, sizeof clipboard);
}

int32_t clipboard_take_types(uint8_t *buffer, size_t len) {
    if (!clipboard.offer || clipboard.offer->len != len) return -1;
    memcpy(buffer, clipboard.offer->types, len);
    return 0;
}

int32_t clipboard_read(const uint8_t *type, size_t len) {
    int ends[2];
    if (!clipboard.offer || pipe2(ends, O_CLOEXEC) != 0) return -1;
    char *name = strndup((const char *)type, len);
    ext_data_control_offer_v1_receive(clipboard.offer->proxy, name, ends[1]);
    wl_display_flush(desktop.display);
    free(name);
    close(ends[1]);
    return ends[0];
}

void clipboard_store(int32_t format, const uint8_t *bytes, size_t len) {
    if (!clipboard.device) return;
    struct content *content = copy_content(bytes, len);
    if (!content) return;
    struct ext_data_control_source_v1 *source =
        ext_data_control_manager_v1_create_data_source(desktop.clipboard_manager);
    ext_data_control_source_v1_add_listener(source, &source_listener, content);
    ext_data_control_source_v1_offer(source, OWN_MARKER);
    if (format == FORMAT_PNG) {
        ext_data_control_source_v1_offer(source, PNG_TYPE);
    } else {
        for (size_t i = 0; i < sizeof TEXT_TYPES / sizeof *TEXT_TYPES; i++)
            ext_data_control_source_v1_offer(source, TEXT_TYPES[i]);
    }
    ext_data_control_device_v1_set_selection(clipboard.device, source);
    wl_display_flush(desktop.display);
}
