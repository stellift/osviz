#include <gtk/gtk.h>

#include "clipboard.h"
#include "events.h"

typedef struct _GstElement GstElement;
typedef struct _GstBuffer GstBuffer;
typedef struct _GstBus GstBus;
typedef struct _GstMessage GstMessage;
void gst_init(int *argc, char ***argv);
GstElement *gst_parse_launch(const char *description, GError **error);
GstElement *gst_bin_get_by_name(void *bin, const char *name);
int gst_element_set_state(GstElement *element, int state);
GstBus *gst_element_get_bus(GstElement *element);
void gst_bus_add_signal_watch(GstBus *bus);
void gst_bus_remove_signal_watch(GstBus *bus);
void gst_message_parse_error(GstMessage *message, GError **error, char **debug);
GstBuffer *gst_buffer_new_memdup(const void *data, size_t size);
void gst_mini_object_unref(void *object);
void gst_object_unref(void *object);

enum {
    GST_STATE_NULL = 1,
    GST_STATE_PLAYING = 4,
    EVDEV_TO_XKB_OFFSET = 8,
    EVDEV_BUTTON_LEFT = 0x110,
    EVDEV_BUTTON_RIGHT = 0x111,
    EVDEV_BUTTON_MIDDLE = 0x112,
    EVDEV_BUTTON_SIDE = 0x113,
    POINTER_EXTENT = 65535,
    SCROLL_STEP = 15 * 256,
    SNAPSHOT_FRAME = 60,
    DEFAULT_WIDTH = 1920,
    DEFAULT_HEIGHT = 1080,
};

static const char PIPELINE[] =
    "appsrc name=video is-live=true format=time do-timestamp=true caps=video/x-h264,stream-format=byte-stream,alignment=au "
    "! h264parse ! openh264dec ! videoconvert ! gtk4paintablesink name=screen sync=false";

static GQueue events = G_QUEUE_INIT;

static struct {
    GtkWidget *window;
    GtkWidget *picture;
    GdkPaintable *paintable;
    GstElement *pipeline;
    GstElement *video;
    GstBus *bus;
    int frames;
} view;

void events_push(int32_t kind, int32_t first, int32_t second) {
    struct event *last = g_queue_peek_tail(&events);
    if (kind == EVENT_MOVE && last && last->kind == EVENT_MOVE) {
        last->first = first;
        last->second = second;
        return;
    }
    struct event *event = g_new(struct event, 1);
    *event = (struct event){kind, first, second};
    g_queue_push_tail(&events, event);
}

void viewer_next_event(struct event *out) {
    while (g_queue_is_empty(&events)) g_main_context_iteration(NULL, TRUE);
    struct event *event = g_queue_pop_head(&events);
    *out = *event;
    g_free(event);
}

static void announce_monitor(void) {
    GListModel *monitors = gdk_display_get_monitors(gdk_display_get_default());
    GdkMonitor *monitor = g_list_model_get_item(monitors, 0);
    if (!monitor) {
        events_push(EVENT_MONITOR, DEFAULT_WIDTH, DEFAULT_HEIGHT);
        return;
    }
    GdkRectangle geometry;
    gdk_monitor_get_geometry(monitor, &geometry);
    events_push(EVENT_MONITOR, geometry.width, geometry.height);
    g_object_unref(monitor);
}

int32_t viewer_init(void) {
    if (!gtk_init_check()) return -1;
    gst_init(NULL, NULL);
    announce_monitor();
    return 0;
}

static int32_t to_extent(double position, double size) {
    return (int32_t)(CLAMP(position / size, 0.0, 1.0) * POINTER_EXTENT);
}

static void on_motion(GtkEventController *controller, double x, double y, void *data) {
    double width = gtk_widget_get_width(view.picture), height = gtk_widget_get_height(view.picture);
    double ratio = gdk_paintable_get_intrinsic_aspect_ratio(view.paintable);
    if (width <= 0 || height <= 0 || ratio <= 0) return;
    double shown_width = MIN(width, height * ratio), shown_height = shown_width / ratio;
    events_push(EVENT_MOVE, to_extent(x - (width - shown_width) / 2, shown_width),
                to_extent(y - (height - shown_height) / 2, shown_height));
}

static int32_t to_evdev_button(guint button) {
    switch (button) {
        case GDK_BUTTON_PRIMARY: return EVDEV_BUTTON_LEFT;
        case GDK_BUTTON_MIDDLE: return EVDEV_BUTTON_MIDDLE;
        case GDK_BUTTON_SECONDARY: return EVDEV_BUTTON_RIGHT;
        default: return EVDEV_BUTTON_SIDE + (int32_t)button - 8;
    }
}

static gboolean on_button(GtkEventControllerLegacy *controller, GdkEvent *event, void *data) {
    GdkEventType type = gdk_event_get_event_type(event);
    if (type != GDK_BUTTON_PRESS && type != GDK_BUTTON_RELEASE) return FALSE;
    events_push(EVENT_BUTTON, to_evdev_button(gdk_button_event_get_button(event)), type == GDK_BUTTON_PRESS);
    return TRUE;
}

static gboolean on_scroll(GtkEventControllerScroll *controller, double dx, double dy, void *data) {
    gboolean wheel = gtk_event_controller_scroll_get_unit(controller) == GDK_SCROLL_UNIT_WHEEL;
    double scale = wheel ? SCROLL_STEP : 256;
    events_push(EVENT_SCROLL, (int32_t)(dx * scale), (int32_t)(dy * scale));
    return TRUE;
}

static void toggle_fullscreen(void) {
    if (gtk_window_is_fullscreen(GTK_WINDOW(view.window)))
        gtk_window_unfullscreen(GTK_WINDOW(view.window));
    else
        gtk_window_fullscreen(GTK_WINDOW(view.window));
}

static gboolean on_key_pressed(GtkEventControllerKey *c, guint symbol, guint code, GdkModifierType m, void *d) {
    if (symbol == GDK_KEY_F11) {
        toggle_fullscreen();
        return TRUE;
    }
    events_push(EVENT_KEY, (int32_t)code - EVDEV_TO_XKB_OFFSET, 1);
    return TRUE;
}

static void on_key_released(GtkEventControllerKey *c, guint symbol, guint code, GdkModifierType m, void *d) {
    events_push(EVENT_KEY, (int32_t)code - EVDEV_TO_XKB_OFFSET, 0);
}

static void on_active_changed(GObject *window, GParamSpec *property, void *data) {
    gboolean active = gtk_window_is_active(GTK_WINDOW(window));
    clipboard_set_focused(active);
    if (!active) events_push(EVENT_FOCUS_LOST, 0, 0);
}

static gboolean on_close(GtkWindow *window, void *data) {
    events_push(EVENT_CLOSE_REQUESTED, 0, 0);
    return TRUE;
}

static void on_pipeline_error(GstBus *bus, GstMessage *message, void *data) {
    GError *error = NULL;
    gst_message_parse_error(message, &error, NULL);
    g_printerr("osviz: video: %s\n", error->message);
    g_error_free(error);
    events_push(EVENT_CLOSE_REQUESTED, 0, 0);
}

static void save_snapshot(const char *path) {
    GtkSnapshot *snapshot = gtk_snapshot_new();
    gdk_paintable_snapshot(view.paintable, snapshot, gdk_paintable_get_intrinsic_width(view.paintable),
                           gdk_paintable_get_intrinsic_height(view.paintable));
    GskRenderNode *node = gtk_snapshot_free_to_node(snapshot);
    if (!node) return;
    GskRenderer *renderer = gtk_native_get_renderer(GTK_NATIVE(view.window));
    GdkTexture *texture = gsk_renderer_render_texture(renderer, node, NULL);
    gdk_texture_save_to_png(texture, path);
    g_object_unref(texture);
    gsk_render_node_unref(node);
}

static void on_frame(GdkPaintable *paintable, void *data) {
    const char *path = g_getenv("OSVIZ_SNAPSHOT");
    if (++view.frames == SNAPSHOT_FRAME && path) save_snapshot(path);
}

static void attach_input_controllers(void) {
    GtkEventController *motion = gtk_event_controller_motion_new();
    g_signal_connect(motion, "motion", G_CALLBACK(on_motion), NULL);
    gtk_widget_add_controller(view.picture, motion);

    GtkEventController *button = gtk_event_controller_legacy_new();
    g_signal_connect(button, "event", G_CALLBACK(on_button), NULL);
    gtk_widget_add_controller(view.picture, button);

    GtkEventController *scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
    g_signal_connect(scroll, "scroll", G_CALLBACK(on_scroll), NULL);
    gtk_widget_add_controller(view.picture, scroll);

    GtkEventController *key = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);
    g_signal_connect(key, "key-pressed", G_CALLBACK(on_key_pressed), NULL);
    g_signal_connect(key, "key-released", G_CALLBACK(on_key_released), NULL);
    gtk_widget_add_controller(view.window, key);
}

static int open_pipeline(void) {
    GError *error = NULL;
    view.pipeline = gst_parse_launch(PIPELINE, &error);
    if (error) {
        g_printerr("osviz: video: %s\n", error->message);
        g_error_free(error);
        return -1;
    }
    view.video = gst_bin_get_by_name(view.pipeline, "video");
    view.bus = gst_element_get_bus(view.pipeline);
    gst_bus_add_signal_watch(view.bus);
    g_signal_connect(view.bus, "message::error", G_CALLBACK(on_pipeline_error), NULL);
    GstElement *screen = gst_bin_get_by_name(view.pipeline, "screen");
    g_object_get(screen, "paintable", &view.paintable, NULL);
    g_signal_connect(view.paintable, "invalidate-contents", G_CALLBACK(on_frame), NULL);
    gst_object_unref(screen);
    return 0;
}

void viewer_close(void) {
    if (view.window) gtk_window_destroy(GTK_WINDOW(view.window));
    if (view.pipeline) gst_element_set_state(view.pipeline, GST_STATE_NULL);
    if (view.bus) {
        gst_bus_remove_signal_watch(view.bus);
        gst_object_unref(view.bus);
    }
    if (view.video) gst_object_unref(view.video);
    if (view.paintable) {
        g_signal_handlers_disconnect_by_func(view.paintable, on_frame, NULL);
        g_object_unref(view.paintable);
    }
    if (view.pipeline) gst_object_unref(view.pipeline);
    memset(&view, 0, sizeof view);
}

void viewer_open(int32_t width, int32_t height, const uint8_t *title, size_t title_len) {
    viewer_close();
    if (open_pipeline() < 0) {
        viewer_close();
        events_push(EVENT_CLOSE_REQUESTED, 0, 0);
        return;
    }
    char *name = g_strndup((const char *)title, title_len);
    view.window = gtk_window_new();
    view.picture = gtk_picture_new_for_paintable(view.paintable);
    gtk_window_set_title(GTK_WINDOW(view.window), name);
    gtk_window_set_default_size(GTK_WINDOW(view.window), width, height);
    gtk_window_set_child(GTK_WINDOW(view.window), view.picture);
    g_signal_connect(view.window, "close-request", G_CALLBACK(on_close), NULL);
    g_signal_connect(view.window, "notify::is-active", G_CALLBACK(on_active_changed), NULL);
    attach_input_controllers();
    gtk_window_maximize(GTK_WINDOW(view.window));
    gtk_window_present(GTK_WINDOW(view.window));
    gst_element_set_state(view.pipeline, GST_STATE_PLAYING);
    g_free(name);
}

void viewer_push_video(const uint8_t *bytes, size_t len) {
    if (!view.video) return;
    int result;
    GstBuffer *buffer = gst_buffer_new_memdup(bytes, len);
    g_signal_emit_by_name(view.video, "push-buffer", buffer, &result);
    gst_mini_object_unref(buffer);
}
