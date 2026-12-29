#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wayland-client.h>

struct zwlr_virtual_pointer_manager_v1;
struct zwp_virtual_keyboard_manager_v1;
struct zwlr_screencopy_manager_v1;
struct ext_data_control_manager_v1;

enum event_kind {
    EVENT_FRAME = 1,
    EVENT_CAPTURE_LOST = 2,
    EVENT_CLIPBOARD_OFFER = 3,
};

struct event {
    int32_t kind;
    int32_t first;
    int32_t second;
};

struct desktop {
    struct wl_display *display;
    struct wl_registry *registry;
    struct wl_seat *seat;
    bool has_keyboard;
    struct wl_shm *shm;
    struct zwlr_virtual_pointer_manager_v1 *pointer_manager;
    struct zwp_virtual_keyboard_manager_v1 *keyboard_manager;
    struct zwlr_screencopy_manager_v1 *screencopy_manager;
    struct ext_data_control_manager_v1 *clipboard_manager;
};

extern struct desktop desktop;

struct wl_output *desktop_find_output(const uint8_t *name, size_t len);
void desktop_push_event(int32_t kind, int32_t first, int32_t second);
void clipboard_open(void);
void clipboard_close(void);
