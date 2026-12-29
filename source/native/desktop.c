#include "desktop.h"

#include <stdlib.h>
#include <string.h>

#include "ext-data-control-v1.h"
#include "virtual-keyboard-unstable-v1.h"
#include "wlr-screencopy-unstable-v1.h"
#include "wlr-virtual-pointer-unstable-v1.h"

enum { MAX_OUTPUTS = 16, MAX_EVENTS = 64 };

struct desktop desktop;

static struct output {
    struct wl_output *proxy;
    uint32_t id;
    char *name;
} outputs[MAX_OUTPUTS];

static struct event events[MAX_EVENTS];
static int event_count;

void desktop_push_event(int32_t kind, int32_t first, int32_t second) {
    if (event_count < MAX_EVENTS) events[event_count++] = (struct event){kind, first, second};
}

static void output_geometry(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t w, int32_t h, int32_t s,
                            const char *make, const char *model, int32_t t) {}
static void output_mode(void *d, struct wl_output *o, uint32_t f, int32_t w, int32_t h, int32_t r) {}
static void output_done(void *d, struct wl_output *o) {}
static void output_scale(void *d, struct wl_output *o, int32_t scale) {}
static void output_description(void *d, struct wl_output *o, const char *text) {}
static void output_name(void *data, struct wl_output *o, const char *name) {
    struct output *output = data;
    free(output->name);
    output->name = strdup(name);
}
static const struct wl_output_listener output_listener = {
    .geometry = output_geometry,
    .mode = output_mode,
    .done = output_done,
    .scale = output_scale,
    .name = output_name,
    .description = output_description,
};

static void seat_capabilities(void *data, struct wl_seat *seat, uint32_t capabilities) {
    desktop.has_keyboard = capabilities & WL_SEAT_CAPABILITY_KEYBOARD;
}
static void seat_name(void *data, struct wl_seat *seat, const char *name) {}
static const struct wl_seat_listener seat_listener = {seat_capabilities, seat_name};

static void add_output(struct wl_registry *registry, uint32_t id) {
    for (int i = 0; i < MAX_OUTPUTS; i++) {
        if (outputs[i].proxy) continue;
        outputs[i].id = id;
        outputs[i].proxy = wl_registry_bind(registry, id, &wl_output_interface, 4);
        wl_output_add_listener(outputs[i].proxy, &output_listener, &outputs[i]);
        return;
    }
}

static void add_global(void *data, struct wl_registry *registry, uint32_t id, const char *interface,
                       uint32_t version) {
    if (!strcmp(interface, wl_seat_interface.name) && !desktop.seat) {
        desktop.seat = wl_registry_bind(registry, id, &wl_seat_interface, 1);
        wl_seat_add_listener(desktop.seat, &seat_listener, NULL);
    } else if (!strcmp(interface, wl_shm_interface.name)) {
        desktop.shm = wl_registry_bind(registry, id, &wl_shm_interface, 1);
    } else if (!strcmp(interface, zwlr_virtual_pointer_manager_v1_interface.name) && version >= 2) {
        desktop.pointer_manager = wl_registry_bind(registry, id, &zwlr_virtual_pointer_manager_v1_interface, 2);
    } else if (!strcmp(interface, zwp_virtual_keyboard_manager_v1_interface.name)) {
        desktop.keyboard_manager = wl_registry_bind(registry, id, &zwp_virtual_keyboard_manager_v1_interface, 1);
    } else if (!strcmp(interface, zwlr_screencopy_manager_v1_interface.name) && version >= 3) {
        desktop.screencopy_manager = wl_registry_bind(registry, id, &zwlr_screencopy_manager_v1_interface, 3);
    } else if (!strcmp(interface, ext_data_control_manager_v1_interface.name)) {
        desktop.clipboard_manager = wl_registry_bind(registry, id, &ext_data_control_manager_v1_interface, 1);
    } else if (!strcmp(interface, wl_output_interface.name) && version >= 4) {
        add_output(registry, id);
    }
}

static void remove_global(void *data, struct wl_registry *registry, uint32_t id) {
    for (int i = 0; i < MAX_OUTPUTS; i++) {
        if (!outputs[i].proxy || outputs[i].id != id) continue;
        wl_output_release(outputs[i].proxy);
        free(outputs[i].name);
        outputs[i] = (struct output){0};
    }
}
static const struct wl_registry_listener registry_listener = {add_global, remove_global};

void desktop_disconnect(void) {
    if (!desktop.display) return;
    clipboard_close();
    for (int i = 0; i < MAX_OUTPUTS; i++) free(outputs[i].name);
    wl_display_disconnect(desktop.display);
    memset(outputs, 0, sizeof outputs);
    memset(&desktop, 0, sizeof desktop);
    event_count = 0;
}

int32_t desktop_connect(void) {
    desktop.display = wl_display_connect(NULL);
    if (!desktop.display) return -1;
    desktop.registry = wl_display_get_registry(desktop.display);
    wl_registry_add_listener(desktop.registry, &registry_listener, NULL);
    wl_display_roundtrip(desktop.display);
    wl_display_roundtrip(desktop.display);
    if (!desktop.seat || !desktop.shm || !desktop.pointer_manager || !desktop.keyboard_manager ||
        !desktop.screencopy_manager) {
        desktop_disconnect();
        return -1;
    }
    clipboard_open();
    return 0;
}

int32_t desktop_fd(void) {
    return desktop.display ? wl_display_get_fd(desktop.display) : -1;
}

int32_t desktop_dispatch(void) {
    return desktop.display ? wl_display_dispatch(desktop.display) : -1;
}

int32_t desktop_next_event(struct event *out) {
    if (desktop.display) {
        wl_display_dispatch_pending(desktop.display);
        wl_display_flush(desktop.display);
    }
    if (event_count == 0) return 0;
    *out = events[0];
    memmove(events, events + 1, sizeof *events * (size_t)--event_count);
    return 1;
}

struct wl_output *desktop_find_output(const uint8_t *name, size_t len) {
    wl_display_roundtrip(desktop.display);
    wl_display_roundtrip(desktop.display);
    for (int i = 0; i < MAX_OUTPUTS; i++) {
        const char *candidate = outputs[i].name;
        if (candidate && strlen(candidate) == len && !memcmp(candidate, name, len)) return outputs[i].proxy;
    }
    return NULL;
}
