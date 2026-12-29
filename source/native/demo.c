#include <string.h>
#include <sys/timerfd.h>
#include <unistd.h>

#include "desktop.h"
#include "encoder.h"

enum { WIDTH = 1280, HEIGHT = 720, FRAME_NANOSECONDS = 16666667, BALL = 80 };

static uint8_t pixels[WIDTH * HEIGHT * 4];
static const uint8_t *encoded;
static int encoded_size;
static int tick;

int32_t demo_start(void) {
    int fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC);
    struct itimerspec interval = {{0, FRAME_NANOSECONDS}, {0, FRAME_NANOSECONDS}};
    timerfd_settime(fd, 0, &interval, NULL);
    return fd;
}

static void draw(void) {
    int ball_x = tick * 8 % (WIDTH - BALL), ball_y = tick * 5 % (HEIGHT - BALL);
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            uint8_t *pixel = pixels + (y * WIDTH + x) * 4;
            bool inside = x >= ball_x && x < ball_x + BALL && y >= ball_y && y < ball_y + BALL;
            pixel[0] = inside ? 40 : (uint8_t)(x * 255 / WIDTH);
            pixel[1] = inside ? 140 : 60;
            pixel[2] = inside ? 255 : (uint8_t)(y * 255 / HEIGHT);
        }
    }
    tick++;
}

int32_t demo_next_frame(int32_t timer) {
    uint64_t expirations;
    if (read(timer, &expirations, sizeof expirations) < 0) return -1;
    draw();
    struct image image = {.pixels = pixels, .width = WIDTH, .height = HEIGHT, .stride = WIDTH * 4};
    return encoder_encode(&image, &encoded, &encoded_size) ? encoded_size : -1;
}

void demo_take(uint8_t *buffer, size_t len) {
    memcpy(buffer, encoded, len);
}
