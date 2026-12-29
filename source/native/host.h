#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "encoder.h"

enum { POINTER_EXTENT = 65535 };

struct host {
    bool (*start)(int width, int height, const char *output);
    void (*stop)(void);
    int (*fd)(void);
    bool (*dispatch)(void);
    void (*frame_taken)(void);
    void (*move)(int x, int y);
    void (*button)(int code, bool pressed);
    void (*scroll)(int dx, int dy);
    void (*key)(int code, bool pressed);
    int (*read_clipboard)(const char *type);
    void (*own_clipboard)(const char *const *types);
};

extern const struct host portal_host;
extern const struct host wlroots_host;
extern const struct host demo_host;

void host_publish_image(const struct image *image);
void host_publish_clipboard(const char *types, bool is_initial);
void host_deliver_clipboard(int fd, void (*finished)(void *data), void *data);
void host_report_lost(void);
bool host_has_events(void);
