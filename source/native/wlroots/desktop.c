#include "wlroots.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ext-data-control-v1.h"
#include "host.h"
#include "virtual-keyboard-unstable-v1.h"
#include "wlr-screencopy-unstable-v1.h"
#include "wlr-virtual-pointer-unstable-v1.h"

enum { MAX_OUTPUTS = 16, MAX_DISPLAYS = 10 };

struct desktop desktop;

static struct output {
    struct wl_output *proxy;
    uint32_t id;
    char *name;
} outputs[MAX_OUTPUTS];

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

static void disconnect(void) {
    if (!desktop.display) return;
    for (int i = 0; i < MAX_OUTPUTS; i++) free(outputs[i].name);
    wl_display_disconnect(desktop.display);
    memset(outputs, 0, sizeof outputs);
    memset(&desktop, 0, sizeof desktop);
}

static bool connect_to(const char *display) {
    desktop.display = wl_display_connect(display);
    if (!desktop.display) return false;
    desktop.registry = wl_display_get_registry(desktop.display);
    wl_registry_add_listener(desktop.registry, &registry_listener, NULL);
    wl_display_roundtrip(desktop.display);
    wl_display_roundtrip(desktop.display);
    if (desktop.seat && desktop.shm && desktop.pointer_manager && desktop.keyboard_manager &&
        desktop.screencopy_manager)
        return true;
    disconnect();
    return false;
}

static struct wl_output *connect_to_output(const char *name) {
    struct wl_output *output = connect_to(NULL) ? desktop_find_output(name) : NULL;
    for (int i = 0; !output && i < MAX_DISPLAYS; i++) {
        char display[16];
        snprintf(display, sizeof display, "wayland-%d", i);
        disconnect();
        if (connect_to(display)) output = desktop_find_output(name);
    }
    return output;
}

struct wl_output *desktop_find_output(const char *name) {
    for (int i = 0; i < MAX_OUTPUTS; i++)
        if (outputs[i].name && !strcmp(outputs[i].name, name)) return outputs[i].proxy;
    return NULL;
}

static bool start(int width, int height, const char *output_name) {
    struct wl_output *output = connect_to_output(output_name);
    if (!output || !input_open(output) || !capture_open(output)) return false;
    clipboard_open();
    return true;
}

static void stop(void) {
    if (!desktop.display) return;
    capture_close();
    input_close();
    clipboard_close();
    disconnect();
}

static int fd(void) {
    wl_display_dispatch_pending(desktop.display);
    wl_display_flush(desktop.display);
    return wl_display_get_fd(desktop.display);
}

static bool dispatch(void) {
    return wl_display_dispatch(desktop.display) >= 0;
}

const struct host wlroots_host = {
    .start = start,
    .stop = stop,
    .fd = fd,
    .dispatch = dispatch,
    .frame_taken = capture_request_frame,
    .move = input_move,
    .button = input_button,
    .scroll = input_scroll,
    .key = input_key,
    .read_clipboard = clipboard_read,
    .own_clipboard = clipboard_own,
};
