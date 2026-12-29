#include <gio/gio.h>
#include <gio/gunixfdlist.h>
#include <glib-unix.h>
#include <unistd.h>

#include "host.h"
#include "stream.h"

enum {
    SOURCE_VIRTUAL = 4,
    DEVICES_KEYBOARD_AND_POINTER = 3,
    CURSOR_HIDDEN = 1,
    PERSIST_UNTIL_REVOKED = 2,
    CALL_TIMEOUT_MS = 5000,
    CLIPBOARD_SETTLING_US = 1000000,
    SCROLL_UNITS = 256,
};

static const char SERVICE[] = "org.freedesktop.portal.Desktop";
static const char PATH[] = "/org/freedesktop/portal/desktop";
static const char REMOTE_DESKTOP[] = "org.freedesktop.portal.RemoteDesktop";
static const char SCREEN_CAST[] = "org.freedesktop.portal.ScreenCast";
static const char CLIPBOARD[] = "org.freedesktop.portal.Clipboard";

static struct {
    GDBusConnection *bus;
    char *session;
    guint subscriptions[3];
    uint32_t node;
    bool has_clipboard;
    gint64 started_at;
} portal;

struct answer {
    bool received;
    guint32 code;
    GVariant *results;
};

static GVariant *call(const char *interface, const char *method, GVariant *arguments, GUnixFDList **fds) {
    GError *error = NULL;
    GVariant *reply =
        g_dbus_connection_call_with_unix_fd_list_sync(portal.bus, SERVICE, PATH, interface, method, arguments, NULL,
                                                      G_DBUS_CALL_FLAGS_NONE, CALL_TIMEOUT_MS, NULL, fds, NULL, &error);
    if (error) {
        g_printerr("osviz: %s: %s\n", method, error->message);
        g_error_free(error);
    }
    return reply;
}

static bool call_for_nothing(const char *interface, const char *method, GVariant *arguments) {
    GVariant *reply = call(interface, method, arguments, NULL);
    if (!reply) return false;
    g_variant_unref(reply);
    return true;
}

static int call_for_fd(const char *interface, const char *method, GVariant *arguments) {
    GUnixFDList *fds = NULL;
    GVariant *reply = call(interface, method, arguments, &fds);
    if (!reply) return -1;
    gint32 index;
    g_variant_get(reply, "(h)", &index);
    int fd = fds ? g_unix_fd_list_get(fds, index, NULL) : -1;
    g_clear_object(&fds);
    g_variant_unref(reply);
    return fd;
}

static void notify(const char *method, GVariant *arguments) {
    g_dbus_connection_call(portal.bus, SERVICE, PATH, REMOTE_DESKTOP, method, arguments, NULL,
                           G_DBUS_CALL_FLAGS_NO_AUTO_START, CALL_TIMEOUT_MS, NULL, NULL, NULL);
}

static guint32 read_property(const char *interface, const char *name) {
    guint32 number = 0;
    GVariant *reply = g_dbus_connection_call_sync(
        portal.bus, SERVICE, PATH, "org.freedesktop.DBus.Properties", "Get", g_variant_new("(ss)", interface, name),
        G_VARIANT_TYPE("(v)"), G_DBUS_CALL_FLAGS_NONE, CALL_TIMEOUT_MS, NULL, NULL);
    if (!reply) return 0;
    GVariant *value;
    g_variant_get(reply, "(v)", &value);
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_UINT32)) number = g_variant_get_uint32(value);
    g_variant_unref(value);
    g_variant_unref(reply);
    return number;
}

static void on_response(GDBusConnection *bus, const char *sender, const char *path, const char *interface,
                        const char *signal, GVariant *parameters, void *data) {
    struct answer *answer = data;
    if (answer->received) return;
    answer->received = true;
    g_variant_get(parameters, "(u@a{sv})", &answer->code, &answer->results);
}

static gboolean on_viewer_gone(int fd, GIOCondition condition, void *data) {
    struct answer *answer = data;
    answer->received = true;
    answer->code = 1;
    return G_SOURCE_CONTINUE;
}

static char *request_path(const char *token) {
    char *sender = g_strdup(g_dbus_connection_get_unique_name(portal.bus) + 1);
    char *path = g_strdup_printf("/org/freedesktop/portal/desktop/request/%s/%s", g_strdelimit(sender, ".", '_'), token);
    g_free(sender);
    return path;
}

static GVariant *request(const char *interface, const char *method, GVariant **leading, size_t count,
                         GVariantDict *options) {
    static unsigned serial;
    struct answer answer = {0};
    char *token = g_strdup_printf("osviz%d_%u", getpid(), serial++);
    char *path = request_path(token);
    guint subscription =
        g_dbus_connection_signal_subscribe(portal.bus, SERVICE, "org.freedesktop.portal.Request", "Response", path,
                                           NULL, G_DBUS_SIGNAL_FLAGS_NONE, on_response, &answer, NULL);
    guint viewer = g_unix_fd_add(STDIN_FILENO, G_IO_HUP | G_IO_ERR, on_viewer_gone, &answer);
    g_variant_dict_insert(options, "handle_token", "s", token);
    GVariant *arguments[4];
    for (size_t i = 0; i < count; i++) arguments[i] = leading[i];
    arguments[count] = g_variant_dict_end(options);
    if (call_for_nothing(interface, method, g_variant_new_tuple(arguments, count + 1)))
        while (!answer.received) g_main_context_iteration(NULL, TRUE);
    g_source_remove(viewer);
    g_dbus_connection_signal_unsubscribe(portal.bus, subscription);
    g_free(path);
    g_free(token);
    if (answer.received && answer.code == 0) return answer.results;
    g_clear_pointer(&answer.results, g_variant_unref);
    return NULL;
}

static bool request_for_nothing(const char *interface, const char *method, GVariant **leading, size_t count,
                                GVariantDict *options) {
    GVariant *results = request(interface, method, leading, count, options);
    if (!results) return false;
    g_variant_unref(results);
    return true;
}

static char *token_path(void) {
    return g_build_filename(g_get_user_state_dir(), "osviz", "portal-token", NULL);
}

static char *load_token(void) {
    char *path = token_path(), *token = NULL;
    g_file_get_contents(path, &token, NULL, NULL);
    g_free(path);
    return token;
}

static void save_token(const char *token) {
    char *path = token_path(), *directory = g_path_get_dirname(path);
    g_mkdir_with_parents(directory, 0700);
    g_file_set_contents_full(path, token, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL);
    g_free(directory);
    g_free(path);
}

static bool create_session(void) {
    GVariantDict options;
    g_variant_dict_init(&options, NULL);
    g_variant_dict_insert(&options, "session_handle_token", "s", "osviz");
    GVariant *results = request(REMOTE_DESKTOP, "CreateSession", NULL, 0, &options);
    if (!results) return false;
    g_variant_lookup(results, "session_handle", "s", &portal.session);
    g_variant_unref(results);
    return portal.session;
}

static bool select_devices(void) {
    GVariantDict options;
    char *token = load_token();
    g_variant_dict_init(&options, NULL);
    g_variant_dict_insert(&options, "types", "u", DEVICES_KEYBOARD_AND_POINTER);
    if (read_property(REMOTE_DESKTOP, "version") >= 2) {
        g_variant_dict_insert(&options, "persist_mode", "u", PERSIST_UNTIL_REVOKED);
        if (token) g_variant_dict_insert(&options, "restore_token", "s", token);
    }
    g_free(token);
    GVariant *leading[] = {g_variant_new_object_path(portal.session)};
    return request_for_nothing(REMOTE_DESKTOP, "SelectDevices", leading, 1, &options);
}

static bool select_virtual_monitor(void) {
    GVariantDict options;
    g_variant_dict_init(&options, NULL);
    g_variant_dict_insert(&options, "types", "u", SOURCE_VIRTUAL);
    g_variant_dict_insert(&options, "cursor_mode", "u", CURSOR_HIDDEN);
    GVariant *leading[] = {g_variant_new_object_path(portal.session)};
    return request_for_nothing(SCREEN_CAST, "SelectSources", leading, 1, &options);
}

static void request_clipboard(void) {
    if (read_property(CLIPBOARD, "version") == 0) return;
    portal.has_clipboard = call_for_nothing(CLIPBOARD, "RequestClipboard",
                                            g_variant_new("(oa{sv})", portal.session, NULL));
}

static bool begin_session(void) {
    GVariantDict options;
    g_variant_dict_init(&options, NULL);
    GVariant *leading[] = {g_variant_new_object_path(portal.session), g_variant_new_string("")};
    GVariant *results = request(REMOTE_DESKTOP, "Start", leading, 2, &options);
    if (!results) return false;
    const char *token;
    gboolean clipboard_enabled;
    if (g_variant_lookup(results, "restore_token", "&s", &token)) save_token(token);
    if (g_variant_lookup(results, "clipboard_enabled", "b", &clipboard_enabled))
        portal.has_clipboard = portal.has_clipboard && clipboard_enabled;
    GVariant *streams = g_variant_lookup_value(results, "streams", G_VARIANT_TYPE("a(ua{sv})"));
    bool has_stream = streams && g_variant_n_children(streams) > 0;
    if (has_stream) g_variant_get_child(streams, 0, "(u@a{sv})", &portal.node, NULL);
    g_clear_pointer(&streams, g_variant_unref);
    g_variant_unref(results);
    portal.started_at = g_get_monotonic_time();
    return has_stream;
}

static void on_session_closed(GDBusConnection *bus, const char *sender, const char *path, const char *interface,
                              const char *signal, GVariant *parameters, void *data) {
    host_report_lost();
}

static void on_owner_changed(GDBusConnection *bus, const char *sender, const char *path, const char *interface,
                             const char *signal, GVariant *parameters, void *data) {
    GVariant *options = g_variant_get_child_value(parameters, 1);
    gboolean is_own = FALSE;
    char **types = NULL;
    g_variant_lookup(options, "session_is_owner", "b", &is_own);
    if (!g_variant_lookup(options, "mime_types", "^as", &types)) g_variant_lookup(options, "mime_types", "(^as)", &types);
    if (types && types[0] && !is_own) {
        char *joined = g_strjoinv("\n", types);
        host_publish_clipboard(joined, g_get_monotonic_time() - portal.started_at < CLIPBOARD_SETTLING_US);
        g_free(joined);
    }
    g_strfreev(types);
    g_variant_unref(options);
}

static void finish_transfer(void *data) {
    GVariant *arguments = data;
    g_dbus_connection_call(portal.bus, SERVICE, PATH, CLIPBOARD, "SelectionWriteDone", arguments, NULL,
                           G_DBUS_CALL_FLAGS_NONE, CALL_TIMEOUT_MS, NULL, NULL, NULL);
    g_variant_unref(arguments);
}

static void on_transfer(GDBusConnection *bus, const char *sender, const char *path, const char *interface,
                        const char *signal, GVariant *parameters, void *data) {
    guint32 serial;
    g_variant_get(parameters, "(&o&su)", NULL, NULL, &serial);
    int fd = call_for_fd(CLIPBOARD, "SelectionWrite", g_variant_new("(ou)", portal.session, serial));
    GVariant *done = g_variant_ref_sink(g_variant_new("(oub)", portal.session, serial, fd >= 0));
    if (fd >= 0)
        host_deliver_clipboard(fd, finish_transfer, done);
    else
        finish_transfer(done);
}

static guint subscribe(const char *interface, const char *signal, const char *path, const char *first_argument,
                       GDBusSignalCallback callback) {
    return g_dbus_connection_signal_subscribe(portal.bus, SERVICE, interface, signal, path, first_argument,
                                              G_DBUS_SIGNAL_FLAGS_NONE, callback, NULL, NULL);
}

static void subscribe_to_session(void) {
    portal.subscriptions[0] =
        subscribe("org.freedesktop.portal.Session", "Closed", portal.session, NULL, on_session_closed);
    portal.subscriptions[1] = subscribe(CLIPBOARD, "SelectionOwnerChanged", PATH, NULL, on_owner_changed);
    portal.subscriptions[2] = subscribe(CLIPBOARD, "SelectionTransfer", PATH, NULL, on_transfer);
}

static bool start(int width, int height, const char *output) {
    portal.bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (!portal.bus || !(read_property(SCREEN_CAST, "AvailableSourceTypes") & SOURCE_VIRTUAL) ||
        !read_property(REMOTE_DESKTOP, "AvailableDeviceTypes") || !create_session())
        return false;
    subscribe_to_session();
    if (!select_devices() || !select_virtual_monitor()) return false;
    request_clipboard();
    if (!begin_session()) return false;
    int remote = call_for_fd(SCREEN_CAST, "OpenPipeWireRemote", g_variant_new("(oa{sv})", portal.session, NULL));
    return remote >= 0 && stream_open(remote, portal.node, width, height);
}

static void stop(void) {
    stream_close();
    if (!portal.bus) return;
    for (size_t i = 0; i < G_N_ELEMENTS(portal.subscriptions); i++)
        if (portal.subscriptions[i]) g_dbus_connection_signal_unsubscribe(portal.bus, portal.subscriptions[i]);
    if (portal.session)
        g_dbus_connection_call(portal.bus, SERVICE, portal.session, "org.freedesktop.portal.Session", "Close", NULL,
                               NULL, G_DBUS_CALL_FLAGS_NONE, CALL_TIMEOUT_MS, NULL, NULL, NULL);
    g_dbus_connection_flush_sync(portal.bus, NULL, NULL);
    g_free(portal.session);
    g_object_unref(portal.bus);
    portal = (__typeof__(portal)){0};
}

static void move(int x, int y) {
    int width, height;
    stream_size(&width, &height);
    notify("NotifyPointerMotionAbsolute",
           g_variant_new("(oa{sv}udd)", portal.session, NULL, portal.node, (double)x * (width - 1) / POINTER_EXTENT,
                         (double)y * (height - 1) / POINTER_EXTENT));
}

static void button(int code, bool pressed) {
    notify("NotifyPointerButton", g_variant_new("(oa{sv}iu)", portal.session, NULL, code, pressed));
}

static void scroll(int dx, int dy) {
    notify("NotifyPointerAxis", g_variant_new("(oa{sv}dd)", portal.session, NULL, (double)dx / SCROLL_UNITS,
                                              (double)dy / SCROLL_UNITS));
}

static void key(int code, bool pressed) {
    notify("NotifyKeyboardKeycode", g_variant_new("(oa{sv}iu)", portal.session, NULL, code, pressed));
}

static int read_clipboard(const char *type) {
    if (!portal.has_clipboard) return -1;
    return call_for_fd(CLIPBOARD, "SelectionRead", g_variant_new("(os)", portal.session, type));
}

static void own_clipboard(const char *const *types) {
    if (!portal.has_clipboard) return;
    GVariantDict options;
    g_variant_dict_init(&options, NULL);
    g_variant_dict_insert_value(&options, "mime_types", g_variant_new_strv(types, -1));
    call_for_nothing(CLIPBOARD, "SetSelection", g_variant_new("(o@a{sv})", portal.session, g_variant_dict_end(&options)));
}

const struct host portal_host = {
    .start = start,
    .stop = stop,
    .fd = stream_fd,
    .dispatch = stream_dispatch,
    .move = move,
    .button = button,
    .scroll = scroll,
    .key = key,
    .read_clipboard = read_clipboard,
    .own_clipboard = own_clipboard,
};
