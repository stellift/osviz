#define _GNU_SOURCE
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include "desktop.h"
#include "virtual-keyboard-unstable-v1.h"
#include "wlr-virtual-pointer-unstable-v1.h"

struct xkb_context;
struct xkb_keymap;
struct xkb_state;
struct xkb_context *xkb_context_new(int flags);
void xkb_context_unref(struct xkb_context *);
struct xkb_keymap *xkb_keymap_new_from_string(struct xkb_context *, const char *, int format, int flags);
struct xkb_keymap *xkb_keymap_new_from_names(struct xkb_context *, const void *names, int flags);
char *xkb_keymap_get_as_string(struct xkb_keymap *, int format);
void xkb_keymap_unref(struct xkb_keymap *);
struct xkb_state *xkb_state_new(struct xkb_keymap *);
void xkb_state_unref(struct xkb_state *);
int xkb_state_update_key(struct xkb_state *, uint32_t key, int direction);
uint32_t xkb_state_serialize_mods(struct xkb_state *, int components);
uint32_t xkb_state_serialize_layout(struct xkb_state *, int components);

enum {
    XKB_FORMAT_TEXT_V1 = 1,
    XKB_MODS_DEPRESSED = 1,
    XKB_MODS_LATCHED = 2,
    XKB_MODS_LOCKED = 4,
    XKB_LAYOUT_EFFECTIVE = 128,
    EVDEV_TO_XKB_OFFSET = 8,
    MAX_CODE = 768,
    POINTER_EXTENT = 65535,
};

static struct {
    struct wl_keyboard *physical_keyboard;
    struct zwlr_virtual_pointer_v1 *pointer;
    struct zwp_virtual_keyboard_v1 *keyboard;
    struct xkb_context *xkb_context;
    struct xkb_keymap *xkb_keymap;
    struct xkb_state *xkb_state;
    bool pressed_keys[MAX_CODE];
    bool pressed_buttons[MAX_CODE];
} input;

static uint32_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static void use_keymap(struct xkb_keymap *keymap) {
    if (!keymap) return;
    char *text = xkb_keymap_get_as_string(keymap, XKB_FORMAT_TEXT_V1);
    size_t size = strlen(text) + 1;
    int fd = memfd_create("osviz-keymap", MFD_CLOEXEC);
    if (fd >= 0 && write(fd, text, size) == (ssize_t)size) {
        input.xkb_keymap = keymap;
        input.xkb_state = xkb_state_new(keymap);
        zwp_virtual_keyboard_v1_keymap(input.keyboard, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, (uint32_t)size);
    } else {
        xkb_keymap_unref(keymap);
    }
    if (fd >= 0) close(fd);
    free(text);
}

static void on_physical_keymap(void *data, struct wl_keyboard *k, uint32_t format, int32_t fd, uint32_t size) {
    char *text = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (text != MAP_FAILED) {
        if (!input.xkb_state)
            use_keymap(xkb_keymap_new_from_string(input.xkb_context, text, XKB_FORMAT_TEXT_V1, 0));
        munmap(text, size);
    }
    close(fd);
}
static void keyboard_enter(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *f, struct wl_array *a) {}
static void keyboard_leave(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *f) {}
static void keyboard_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t, uint32_t c, uint32_t p) {}
static void keyboard_modifiers(void *d, struct wl_keyboard *k, uint32_t s, uint32_t a, uint32_t b, uint32_t c,
                               uint32_t g) {}
static void keyboard_repeat(void *d, struct wl_keyboard *k, int32_t rate, int32_t delay) {}
static const struct wl_keyboard_listener keyboard_listener = {
    .keymap = on_physical_keymap,
    .enter = keyboard_enter,
    .leave = keyboard_leave,
    .key = keyboard_key,
    .modifiers = keyboard_modifiers,
    .repeat_info = keyboard_repeat,
};

void input_close(void);

static void load_keymap(void) {
    input.xkb_context = xkb_context_new(0);
    if (desktop.has_keyboard) {
        input.physical_keyboard = wl_seat_get_keyboard(desktop.seat);
        wl_keyboard_add_listener(input.physical_keyboard, &keyboard_listener, NULL);
        wl_display_roundtrip(desktop.display);
    }
    if (!input.xkb_state) use_keymap(xkb_keymap_new_from_names(input.xkb_context, NULL, 0));
}

int32_t input_open(const uint8_t *output_name, size_t len) {
    struct wl_output *output = desktop_find_output(output_name, len);
    if (!output) return -1;
    input.pointer = zwlr_virtual_pointer_manager_v1_create_virtual_pointer_with_output(desktop.pointer_manager,
                                                                                    desktop.seat, output);
    input.keyboard = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(desktop.keyboard_manager, desktop.seat);
    load_keymap();
    wl_display_roundtrip(desktop.display);
    if (wl_display_get_error(desktop.display) || !input.xkb_state) {
        input_close();
        return -1;
    }
    return 0;
}

static void finish_pointer_frame(void) {
    zwlr_virtual_pointer_v1_frame(input.pointer);
    wl_display_flush(desktop.display);
}

void input_move(int32_t x, int32_t y) {
    if (!input.pointer || x < 0 || y < 0 || x > POINTER_EXTENT || y > POINTER_EXTENT) return;
    zwlr_virtual_pointer_v1_motion_absolute(input.pointer, now_ms(), (uint32_t)x, (uint32_t)y, POINTER_EXTENT,
                                            POINTER_EXTENT);
    finish_pointer_frame();
}

void input_button(int32_t code, int32_t pressed) {
    if (!input.pointer || code < 0 || code >= MAX_CODE) return;
    input.pressed_buttons[code] = pressed;
    zwlr_virtual_pointer_v1_button(input.pointer, now_ms(), (uint32_t)code, pressed ? 1 : 0);
    finish_pointer_frame();
}

void input_scroll(int32_t dx, int32_t dy) {
    if (!input.pointer) return;
    if (dx) zwlr_virtual_pointer_v1_axis(input.pointer, now_ms(), WL_POINTER_AXIS_HORIZONTAL_SCROLL, dx);
    if (dy) zwlr_virtual_pointer_v1_axis(input.pointer, now_ms(), WL_POINTER_AXIS_VERTICAL_SCROLL, dy);
    finish_pointer_frame();
}

void input_key(int32_t code, int32_t pressed) {
    if (!input.keyboard || !input.xkb_state || code < 0 || code >= MAX_CODE) return;
    input.pressed_keys[code] = pressed;
    zwp_virtual_keyboard_v1_key(input.keyboard, now_ms(), (uint32_t)code, pressed ? 1 : 0);
    xkb_state_update_key(input.xkb_state, (uint32_t)code + EVDEV_TO_XKB_OFFSET, pressed ? 1 : 0);
    zwp_virtual_keyboard_v1_modifiers(input.keyboard, xkb_state_serialize_mods(input.xkb_state, XKB_MODS_DEPRESSED),
                                      xkb_state_serialize_mods(input.xkb_state, XKB_MODS_LATCHED),
                                      xkb_state_serialize_mods(input.xkb_state, XKB_MODS_LOCKED),
                                      xkb_state_serialize_layout(input.xkb_state, XKB_LAYOUT_EFFECTIVE));
    wl_display_flush(desktop.display);
}

void input_release_all(void) {
    for (int code = 0; code < MAX_CODE; code++) {
        if (input.pressed_keys[code]) input_key(code, 0);
        if (input.pressed_buttons[code]) input_button(code, 0);
    }
}

void input_close(void) {
    if (!input.pointer) return;
    input_release_all();
    zwlr_virtual_pointer_v1_destroy(input.pointer);
    zwp_virtual_keyboard_v1_destroy(input.keyboard);
    if (input.physical_keyboard) wl_keyboard_destroy(input.physical_keyboard);
    if (input.xkb_state) xkb_state_unref(input.xkb_state);
    if (input.xkb_keymap) xkb_keymap_unref(input.xkb_keymap);
    if (input.xkb_context) xkb_context_unref(input.xkb_context);
    wl_display_flush(desktop.display);
    memset(&input, 0, sizeof input);
}
