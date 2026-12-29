#include <glib.h>
#include <sys/timerfd.h>
#include <unistd.h>

#include "host.h"

enum { FRAME_NANOSECONDS = 16666667, BALL = 80 };

static int timer = -1;
static uint8_t *pixels;
static int width, height, tick;

static bool start(int requested_width, int requested_height, const char *output) {
    struct itimerspec interval = {{0, FRAME_NANOSECONDS}, {0, FRAME_NANOSECONDS}};
    width = MAX(requested_width, 2 * BALL);
    height = MAX(requested_height, 2 * BALL);
    pixels = g_malloc0((size_t)width * (size_t)height * 4);
    timer = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC);
    return timer >= 0 && timerfd_settime(timer, 0, &interval, NULL) == 0;
}

static void stop(void) {
    if (timer >= 0) close(timer);
    timer = -1;
    g_clear_pointer(&pixels, g_free);
}

static int fd(void) {
    return timer;
}

static void draw(void) {
    int ball_x = tick * 8 % (width - BALL), ball_y = tick * 5 % (height - BALL);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            uint8_t *pixel = pixels + ((size_t)y * (size_t)width + (size_t)x) * 4;
            bool inside = x >= ball_x && x < ball_x + BALL && y >= ball_y && y < ball_y + BALL;
            pixel[0] = inside ? 40 : (uint8_t)(x * 255 / width);
            pixel[1] = inside ? 140 : 60;
            pixel[2] = inside ? 255 : (uint8_t)(y * 255 / height);
        }
    }
    tick++;
}

static bool dispatch(void) {
    uint64_t expirations;
    if (read(timer, &expirations, sizeof expirations) < 0) return false;
    draw();
    host_publish_image(&(struct image){.pixels = pixels, .width = width, .height = height, .stride = width * 4});
    return true;
}

static void move(int x, int y) {
    g_printerr("move %d %d\n", x, y);
}

static void button(int code, bool pressed) {
    g_printerr("button %d %d\n", code, pressed);
}

static void scroll(int dx, int dy) {
    g_printerr("scroll %d %d\n", dx, dy);
}

static void key(int code, bool pressed) {
    g_printerr("key %d %d\n", code, pressed);
}

const struct host demo_host = {
    .start = start,
    .stop = stop,
    .fd = fd,
    .dispatch = dispatch,
    .move = move,
    .button = button,
    .scroll = scroll,
    .key = key,
};
