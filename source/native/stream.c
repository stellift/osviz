#include "stream.h"

#include <dlfcn.h>
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
#include <unistd.h>

#include "host.h"

enum { POD_SIZE = 1024, MAX_SIZE = 8192 };

#define FUNCTIONS(X)              \
    X(pw_init)                    \
    X(pw_main_loop_new)           \
    X(pw_main_loop_get_loop)      \
    X(pw_main_loop_destroy)       \
    X(pw_context_new)             \
    X(pw_context_connect_fd)      \
    X(pw_context_destroy)         \
    X(pw_core_disconnect)         \
    X(pw_properties_new)          \
    X(pw_stream_new)              \
    X(pw_stream_add_listener)     \
    X(pw_stream_connect)          \
    X(pw_stream_update_params)    \
    X(pw_stream_dequeue_buffer)   \
    X(pw_stream_queue_buffer)     \
    X(pw_stream_destroy)

#define DECLARE(name) static __typeof__(&name) call_##name;
FUNCTIONS(DECLARE)

static struct {
    struct pw_main_loop *main_loop;
    struct pw_loop *loop;
    struct pw_context *context;
    struct pw_core *core;
    struct pw_stream *stream;
    struct spa_hook listener;
    struct spa_video_info_raw format;
    int width;
    int height;
    bool failed;
} state;

static bool load_library(void) {
    void *library = dlopen("libpipewire-0.3.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!library) return false;
#define LOAD(name) \
    if (!(call_##name = (__typeof__(&name))dlsym(library, #name))) return false;
    FUNCTIONS(LOAD)
    return true;
}

static void on_state_changed(void *data, enum pw_stream_state old, enum pw_stream_state current, const char *error) {
    bool ended = old == PW_STREAM_STATE_STREAMING && current == PW_STREAM_STATE_UNCONNECTED;
    if (current == PW_STREAM_STATE_ERROR || ended) state.failed = true;
}

static void on_param_changed(void *data, uint32_t id, const struct spa_pod *param) {
    if (!param || id != SPA_PARAM_Format || spa_format_video_raw_parse(param, &state.format) < 0) return;
    state.width = (int)state.format.size.width;
    state.height = (int)state.format.size.height;
    uint8_t memory[POD_SIZE];
    struct spa_pod_builder builder = SPA_POD_BUILDER_INIT(memory, sizeof memory);
    const struct spa_pod *buffers = spa_pod_builder_add_object(
        &builder, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_dataType,
        SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr)));
    call_pw_stream_update_params(state.stream, &buffers, 1);
}

static void publish(const struct spa_buffer *buffer) {
    const struct spa_data *data = &buffer->datas[0];
    if (!data->data || data->chunk->size == 0 || data->chunk->flags & SPA_CHUNK_FLAG_CORRUPTED) return;
    host_publish_image(&(struct image){
        .pixels = (const uint8_t *)data->data + data->chunk->offset,
        .width = state.width,
        .height = state.height,
        .stride = data->chunk->stride,
        .red_first = state.format.format == SPA_VIDEO_FORMAT_RGBx || state.format.format == SPA_VIDEO_FORMAT_RGBA,
    });
}

static void on_process(void *data) {
    struct pw_buffer *newest = NULL, *next;
    while ((next = call_pw_stream_dequeue_buffer(state.stream))) {
        if (newest) call_pw_stream_queue_buffer(state.stream, newest);
        newest = next;
    }
    if (!newest) return;
    publish(newest->buffer);
    call_pw_stream_queue_buffer(state.stream, newest);
}

static const struct pw_stream_events stream_events = {
    PW_VERSION_STREAM_EVENTS,
    .state_changed = on_state_changed,
    .param_changed = on_param_changed,
    .process = on_process,
};

static const struct spa_pod *build_format(struct spa_pod_builder *builder, const struct spa_pod *size) {
    return spa_pod_builder_add_object(
        builder, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), SPA_FORMAT_VIDEO_format,
        SPA_POD_CHOICE_ENUM_Id(5, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA,
                               SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBA),
        SPA_FORMAT_VIDEO_size, SPA_POD_Pod(size), SPA_FORMAT_VIDEO_framerate,
        SPA_POD_CHOICE_RANGE_Fraction(&SPA_FRACTION(60, 1), &SPA_FRACTION(0, 1), &SPA_FRACTION(240, 1)));
}

static bool connect_stream(uint32_t node, int width, int height) {
    struct spa_rectangle wanted = SPA_RECTANGLE((uint32_t)width, (uint32_t)height);
    uint8_t memory[POD_SIZE], exact_memory[POD_SIZE / 4], range_memory[POD_SIZE / 4];
    struct spa_pod_builder builder = SPA_POD_BUILDER_INIT(memory, sizeof memory);
    struct spa_pod_builder exact = SPA_POD_BUILDER_INIT(exact_memory, sizeof exact_memory);
    struct spa_pod_builder range = SPA_POD_BUILDER_INIT(range_memory, sizeof range_memory);
    struct spa_pod_frame choice;
    spa_pod_builder_rectangle(&exact, wanted.width, wanted.height);
    spa_pod_builder_push_choice(&range, &choice, SPA_CHOICE_Range, 0);
    spa_pod_builder_rectangle(&range, wanted.width, wanted.height);
    spa_pod_builder_rectangle(&range, 1, 1);
    spa_pod_builder_rectangle(&range, MAX_SIZE, MAX_SIZE);
    const struct spa_pod *any_size = spa_pod_builder_pop(&range, &choice);
    const struct spa_pod *formats[] = {
        build_format(&builder, (const struct spa_pod *)exact_memory),
        build_format(&builder, any_size),
    };
    return call_pw_stream_connect(state.stream, PW_DIRECTION_INPUT, node,
                                  PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS, formats, 2) >= 0;
}

bool stream_open(int remote, uint32_t node, int width, int height) {
    if (!load_library()) {
        close(remote);
        return false;
    }
    call_pw_init(NULL, NULL);
    state.main_loop = call_pw_main_loop_new(NULL);
    state.loop = call_pw_main_loop_get_loop(state.main_loop);
    pw_loop_enter(state.loop);
    state.context = call_pw_context_new(state.loop, NULL, 0);
    state.core = call_pw_context_connect_fd(state.context, remote, NULL, 0);
    if (!state.core) return false;
    state.stream = call_pw_stream_new(state.core, "osviz",
                                      call_pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY,
                                                             "Capture", PW_KEY_MEDIA_ROLE, "Screen", NULL));
    call_pw_stream_add_listener(state.stream, &state.listener, &stream_events, NULL);
    state.width = width;
    state.height = height;
    return connect_stream(node, width, height);
}

void stream_close(void) {
    if (state.stream) call_pw_stream_destroy(state.stream);
    if (state.core) call_pw_core_disconnect(state.core);
    if (state.context) call_pw_context_destroy(state.context);
    if (state.main_loop) {
        pw_loop_leave(state.loop);
        call_pw_main_loop_destroy(state.main_loop);
    }
    memset(&state, 0, sizeof state);
}

int stream_fd(void) {
    return state.loop ? pw_loop_get_fd(state.loop) : -1;
}

bool stream_dispatch(void) {
    return pw_loop_iterate(state.loop, 0) >= 0 && !state.failed;
}

void stream_size(int *width, int *height) {
    *width = state.width;
    *height = state.height;
}
