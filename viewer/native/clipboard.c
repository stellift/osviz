#include "clipboard.h"

#include <gtk/gtk.h>

#include "events.h"

enum { FORMAT_TEXT = 0, FORMAT_PNG = 1 };

static const char SECRET_HINT[] = "x-kde-passwordManagerHint";
static const char PNG_TYPE[] = "image/png";

static struct {
    GCancellable *reading;
    GBytes *copied_here;
    GBytes *received;
    int32_t received_format;
    gboolean focused;
} state;

static GdkClipboard *system_clipboard(void) {
    return gdk_display_get_clipboard(gdk_display_get_default());
}

static void cancel_reading(void) {
    if (!state.reading) return;
    g_cancellable_cancel(state.reading);
    g_clear_object(&state.reading);
}

static void publish(int32_t format, GBytes *bytes) {
    g_clear_pointer(&state.copied_here, g_bytes_unref);
    state.copied_here = bytes;
    events_push(EVENT_CLIPBOARD, format, (int32_t)g_bytes_get_size(bytes));
}

static void on_text_read(GObject *clipboard, GAsyncResult *result, void *data) {
    char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(clipboard), result, NULL);
    if (text) publish(FORMAT_TEXT, g_bytes_new_take(text, strlen(text)));
}

static void on_image_copied(GObject *stream, GAsyncResult *result, void *data) {
    if (g_output_stream_splice_finish(G_OUTPUT_STREAM(stream), result, NULL) >= 0)
        publish(FORMAT_PNG, g_memory_output_stream_steal_as_bytes(G_MEMORY_OUTPUT_STREAM(stream)));
    g_object_unref(stream);
}

static void on_image_opened(GObject *clipboard, GAsyncResult *result, void *data) {
    GInputStream *input = gdk_clipboard_read_finish(GDK_CLIPBOARD(clipboard), result, NULL, NULL);
    if (!input) return;
    GOutputStream *output = g_memory_output_stream_new_resizable();
    g_output_stream_splice_async(output, input,
                                 G_OUTPUT_STREAM_SPLICE_CLOSE_SOURCE | G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET,
                                 G_PRIORITY_DEFAULT, state.reading, on_image_copied, NULL);
    g_object_unref(input);
}

static gboolean offers_text(GdkContentFormats *formats) {
    return gdk_content_formats_contain_mime_type(formats, "text/plain;charset=utf-8") ||
           gdk_content_formats_contain_mime_type(formats, "text/plain");
}

static void on_changed(GdkClipboard *clipboard, void *data) {
    GdkContentFormats *formats = gdk_clipboard_get_formats(clipboard);
    if (gdk_clipboard_is_local(clipboard) || state.received) return;
    cancel_reading();
    if (gdk_content_formats_contain_mime_type(formats, SECRET_HINT)) return;
    state.reading = g_cancellable_new();
    if (offers_text(formats)) {
        gdk_clipboard_read_text_async(clipboard, state.reading, on_text_read, NULL);
    } else if (gdk_content_formats_contain_mime_type(formats, PNG_TYPE)) {
        const char *types[] = {PNG_TYPE, NULL};
        gdk_clipboard_read_async(clipboard, types, G_PRIORITY_DEFAULT, state.reading, on_image_opened, NULL);
    }
}

static void apply_received(void) {
    if (!state.received || !state.focused) return;
    cancel_reading();
    if (state.received_format == FORMAT_PNG) {
        GdkContentProvider *image = gdk_content_provider_new_for_bytes(PNG_TYPE, state.received);
        gdk_clipboard_set_content(system_clipboard(), image);
        g_object_unref(image);
    } else {
        size_t size;
        const char *bytes = g_bytes_get_data(state.received, &size);
        char *text = g_utf8_make_valid(bytes, (gssize)size);
        gdk_clipboard_set_text(system_clipboard(), text);
        g_free(text);
    }
    g_clear_pointer(&state.received, g_bytes_unref);
}

void clipboard_set_focused(int focused) {
    state.focused = focused;
    apply_received();
}

void clipboard_watch(void) {
    g_signal_connect(system_clipboard(), "changed", G_CALLBACK(on_changed), NULL);
}

int32_t clipboard_take(uint8_t *buffer, size_t len) {
    if (!state.copied_here || g_bytes_get_size(state.copied_here) != len) return -1;
    memcpy(buffer, g_bytes_get_data(state.copied_here, NULL), len);
    g_clear_pointer(&state.copied_here, g_bytes_unref);
    return 0;
}

void clipboard_store(int32_t format, const uint8_t *bytes, size_t len) {
    g_clear_pointer(&state.received, g_bytes_unref);
    state.received = g_bytes_new(bytes, len);
    state.received_format = format;
    apply_received();
}
