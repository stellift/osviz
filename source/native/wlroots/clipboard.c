#define _GNU_SOURCE
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ext-data-control-v1.h"
#include "host.h"
#include "wlroots.h"

static const char OWN_MARKER[] = "application/x-osviz";

struct offer {
    struct ext_data_control_offer_v1 *proxy;
    char *types;
    size_t len;
    bool is_own;
};

static struct {
    struct ext_data_control_device_v1 *device;
    struct offer *offer;
    bool is_opening;
} clipboard;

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
    char *grown = realloc(offer->types, offer->len + len + 2);
    if (!grown) return;
    memcpy(grown + offer->len, type, len);
    memcpy(grown + offer->len + len, "\n", 2);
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
    if (clipboard.offer && clipboard.offer->types && !clipboard.offer->is_own)
        host_publish_clipboard(clipboard.offer->types, clipboard.is_opening);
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

static void on_send(void *data, struct ext_data_control_source_v1 *source, const char *type, int32_t fd) {
    host_deliver_clipboard(fd, NULL, NULL);
}

static void on_cancelled(void *data, struct ext_data_control_source_v1 *source) {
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

int clipboard_read(const char *type) {
    int ends[2];
    if (!clipboard.offer || pipe2(ends, O_CLOEXEC) != 0) return -1;
    ext_data_control_offer_v1_receive(clipboard.offer->proxy, type, ends[1]);
    wl_display_flush(desktop.display);
    close(ends[1]);
    return ends[0];
}

void clipboard_own(const char *const *types) {
    if (!clipboard.device) return;
    struct ext_data_control_source_v1 *source =
        ext_data_control_manager_v1_create_data_source(desktop.clipboard_manager);
    ext_data_control_source_v1_add_listener(source, &source_listener, NULL);
    ext_data_control_source_v1_offer(source, OWN_MARKER);
    for (; *types; types++) ext_data_control_source_v1_offer(source, *types);
    ext_data_control_device_v1_set_selection(clipboard.device, source);
    wl_display_flush(desktop.display);
}
