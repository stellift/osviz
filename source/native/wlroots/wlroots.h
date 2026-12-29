#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <wayland-client.h>

struct zwlr_virtual_pointer_manager_v1;
struct zwp_virtual_keyboard_manager_v1;
struct zwlr_screencopy_manager_v1;
struct ext_data_control_manager_v1;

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

struct wl_output *desktop_find_output(const char *name);

bool capture_open(struct wl_output *output);
void capture_close(void);
void capture_request_frame(void);

bool input_open(struct wl_output *output);
void input_close(void);
void input_move(int x, int y);
void input_button(int code, bool pressed);
void input_scroll(int dx, int dy);
void input_key(int code, bool pressed);

void clipboard_open(void);
void clipboard_close(void);
int clipboard_read(const char *type);
void clipboard_own(const char *const *types);
