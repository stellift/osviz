#pragma once
#include <stdbool.h>
#include <stdint.h>

struct image {
    const uint8_t *pixels;
    int width;
    int height;
    int stride;
    bool red_first;
    bool bottom_up;
};

bool encoder_encode(const struct image *image, const uint8_t **bytes, int *size);
void encoder_reset(void);
