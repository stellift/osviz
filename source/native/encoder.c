#include "encoder.h"

#include <stdlib.h>
#include <string.h>

#define MINIH264_IMPLEMENTATION
#include "minih264e.h"

enum { ALIGNMENT = 64, QUANTIZER = 24, HD_HEIGHT = 576 };

struct color_matrix {
    int y[3], u[3], v[3];
};

static const struct color_matrix BT601 = {{66, 129, 25}, {-38, -74, 112}, {112, -94, -18}};
static const struct color_matrix BT709 = {{47, 157, 16}, {-26, -86, 112}, {112, -102, -10}};

static struct {
    int width;
    int height;
    H264E_persist_t *state;
    H264E_scratch_t *scratch;
    uint8_t *planes;
    H264E_io_yuv_t yuv;
} encoder;

static void *allocate(size_t size) {
    return aligned_alloc(ALIGNMENT, (size + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT);
}

void encoder_reset(void) {
    free(encoder.state);
    free(encoder.scratch);
    free(encoder.planes);
    memset(&encoder, 0, sizeof encoder);
}

static bool configure(int width, int height) {
    if (encoder.width == width && encoder.height == height) return true;
    encoder_reset();
    H264E_create_param_t options = {.width = width, .height = height, .const_input_flag = 1, .num_layers = 1};
    int state_size, scratch_size;
    if (H264E_sizeof(&options, &state_size, &scratch_size) != H264E_STATUS_SUCCESS) return false;
    size_t stride = (size_t)(width + 31) / 32 * 32, rows = (size_t)(height + 15) / 16 * 16;
    encoder.state = allocate((size_t)state_size);
    encoder.scratch = allocate((size_t)scratch_size);
    encoder.planes = allocate(stride * rows * 3 / 2);
    if (!encoder.state || !encoder.scratch || !encoder.planes ||
        H264E_init(encoder.state, &options) != H264E_STATUS_SUCCESS) {
        encoder_reset();
        return false;
    }
    encoder.yuv = (H264E_io_yuv_t){
        .yuv = {encoder.planes, encoder.planes + stride * rows, encoder.planes + stride * rows * 5 / 4},
        .stride = {(int)stride, (int)stride / 2, (int)stride / 2},
    };
    encoder.width = width;
    encoder.height = height;
    return true;
}

static const uint8_t *image_row(const struct image *image, int row) {
    return image->pixels + (ptrdiff_t)(image->bottom_up ? image->height - 1 - row : row) * image->stride;
}

static void convert_luma(const struct image *image, const int *weights) {
    int red = image->red_first ? 0 : 2, blue = 2 - red;
    for (int y = 0; y < encoder.height; y++) {
        const uint8_t *restrict in = image_row(image, y);
        uint8_t *restrict out = encoder.yuv.yuv[0] + (ptrdiff_t)y * encoder.yuv.stride[0];
        for (int x = 0; x < encoder.width; x++)
            out[x] = (uint8_t)(((weights[0] * in[4 * x + red] + weights[1] * in[4 * x + 1] +
                                 weights[2] * in[4 * x + blue] + 128) >> 8) + 16);
    }
}

static void convert_chroma(const struct image *image, const int *weights, int plane) {
    int red = image->red_first ? 0 : 2, blue = 2 - red;
    for (int y = 0; y < encoder.height / 2; y++) {
        const uint8_t *restrict top = image_row(image, 2 * y);
        const uint8_t *restrict bottom = image_row(image, 2 * y + 1);
        uint8_t *restrict out = encoder.yuv.yuv[plane] + (ptrdiff_t)y * encoder.yuv.stride[plane];
        for (int x = 0; x < encoder.width / 2; x++) {
            int r = top[8 * x + red] + top[8 * x + 4 + red] + bottom[8 * x + red] + bottom[8 * x + 4 + red];
            int g = top[8 * x + 1] + top[8 * x + 5] + bottom[8 * x + 1] + bottom[8 * x + 5];
            int b = top[8 * x + blue] + top[8 * x + 4 + blue] + bottom[8 * x + blue] + bottom[8 * x + 4 + blue];
            out[x] = (uint8_t)(((weights[0] * r + weights[1] * g + weights[2] * b + 512) >> 10) + 128);
        }
    }
}

bool encoder_encode(const struct image *image, const uint8_t **bytes, int *size) {
    if (!configure(image->width & ~1, image->height & ~1)) return false;
    const struct color_matrix *matrix = encoder.height > HD_HEIGHT ? &BT709 : &BT601;
    convert_luma(image, matrix->y);
    convert_chroma(image, matrix->u, 1);
    convert_chroma(image, matrix->v, 2);
    H264E_run_param_t options = {
        .encode_speed = H264E_SPEED_FASTEST,
        .qp_min = QUANTIZER,
        .qp_max = QUANTIZER,
    };
    unsigned char *coded;
    if (H264E_encode(encoder.state, encoder.scratch, &options, &encoder.yuv, &coded, size) != H264E_STATUS_SUCCESS)
        return false;
    *bytes = coded;
    return true;
}
