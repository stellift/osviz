#pragma once
#include <stdint.h>

enum event_kind {
    EVENT_SOURCE_READY = 1,
    EVENT_MOVE = 2,
    EVENT_BUTTON = 3,
    EVENT_SCROLL = 4,
    EVENT_KEY = 5,
    EVENT_FOCUS_LOST = 6,
    EVENT_CLOSE_REQUESTED = 7,
    EVENT_CLIPBOARD = 8,
    EVENT_MONITOR = 9,
};

struct event {
    int32_t kind;
    int32_t first;
    int32_t second;
};

void events_push(int32_t kind, int32_t first, int32_t second);
