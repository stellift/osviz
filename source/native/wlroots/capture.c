#define _GNU_SOURCE
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "host.h"
#include "wlroots.h"
#include "wlr-screencopy-unstable-v1.h"

enum { MAX_CONSECUTIVE_FAILURES = 30 };

static struct {
    struct wl_output *output;
    struct zwlr_screencopy_frame_v1 *frame;
    struct wl_buffer *buffer;
    struct image image;
    uint32_t format;
    size_t size;
    void *memory;
    int failures;
    bool has_first_frame;
} capture;

static void release_buffer(void) {
    if (capture.buffer) wl_buffer_destroy(capture.buffer);
    if (capture.memory) munmap(capture.memory, capture.size);
    capture.buffer = NULL;
    capture.memory = NULL;
}

static bool allocate_buffer(uint32_t format, int width, int height, int stride) {
    release_buffer();
    capture.size = (size_t)stride * (size_t)height;
    int fd = memfd_create("osviz-frame", MFD_CLOEXEC);
    if (fd < 0) return false;
    void *memory = MAP_FAILED;
    if (ftruncate(fd, (off_t)capture.size) == 0)
        memory = mmap(NULL, capture.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (memory == MAP_FAILED) {
        close(fd);
        return false;
    }
    struct wl_shm_pool *pool = wl_shm_create_pool(desktop.shm, fd, (int32_t)capture.size);
    capture.buffer = wl_shm_pool_create_buffer(pool, 0, width, height, stride, format);
    wl_shm_pool_destroy(pool);
    close(fd);
    capture.memory = memory;
    capture.format = format;
    capture.image = (struct image){
        .pixels = memory,
        .width = width,
        .height = height,
        .stride = stride,
        .red_first = format == WL_SHM_FORMAT_XBGR8888 || format == WL_SHM_FORMAT_ABGR8888,
    };
    return true;
}

static bool is_supported(uint32_t format) {
    return format == WL_SHM_FORMAT_XRGB8888 || format == WL_SHM_FORMAT_ARGB8888 ||
           format == WL_SHM_FORMAT_XBGR8888 || format == WL_SHM_FORMAT_ABGR8888;
}

static void finish_frame(void) {
    zwlr_screencopy_frame_v1_destroy(capture.frame);
    capture.frame = NULL;
}

static void on_buffer(void *data, struct zwlr_screencopy_frame_v1 *frame, uint32_t format, uint32_t width,
                      uint32_t height, uint32_t stride) {
    const struct image *image = &capture.image;
    bool reusable = capture.buffer && capture.format == format && image->width == (int)width &&
                    image->height == (int)height && image->stride == (int)stride;
    if (reusable) return;
    release_buffer();
    if (is_supported(format)) allocate_buffer(format, (int)width, (int)height, (int)stride);
}

static void on_buffer_done(void *data, struct zwlr_screencopy_frame_v1 *frame) {
    if (!capture.buffer) {
        finish_frame();
        host_report_lost();
    } else if (capture.has_first_frame) {
        zwlr_screencopy_frame_v1_copy_with_damage(frame, capture.buffer);
    } else {
        zwlr_screencopy_frame_v1_copy(frame, capture.buffer);
    }
}

static void on_flags(void *data, struct zwlr_screencopy_frame_v1 *frame, uint32_t flags) {
    capture.image.bottom_up = flags & ZWLR_SCREENCOPY_FRAME_V1_FLAGS_Y_INVERT;
}

static void on_ready(void *data, struct zwlr_screencopy_frame_v1 *frame, uint32_t high, uint32_t low,
                     uint32_t nanoseconds) {
    finish_frame();
    capture.failures = 0;
    capture.has_first_frame = true;
    host_publish_image(&capture.image);
}

static void on_failed(void *data, struct zwlr_screencopy_frame_v1 *frame) {
    finish_frame();
    if (++capture.failures > MAX_CONSECUTIVE_FAILURES)
        host_report_lost();
    else
        capture_request_frame();
}

static void on_damage(void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {}
static void on_dmabuf(void *data, struct zwlr_screencopy_frame_v1 *f, uint32_t format, uint32_t w, uint32_t h) {}
static const struct zwlr_screencopy_frame_v1_listener frame_listener = {
    .buffer = on_buffer,
    .flags = on_flags,
    .ready = on_ready,
    .failed = on_failed,
    .damage = on_damage,
    .linux_dmabuf = on_dmabuf,
    .buffer_done = on_buffer_done,
};

void capture_request_frame(void) {
    capture.frame = zwlr_screencopy_manager_v1_capture_output(desktop.screencopy_manager, 0, capture.output);
    zwlr_screencopy_frame_v1_add_listener(capture.frame, &frame_listener, NULL);
}

bool capture_open(struct wl_output *output) {
    capture.output = output;
    capture_request_frame();
    return true;
}

void capture_close(void) {
    if (capture.frame) finish_frame();
    release_buffer();
    memset(&capture, 0, sizeof capture);
}
