#include "app.h"
#include "chime.h"
#include "update_check.h"

#include <gdk/gdkkeysyms.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <math.h>
#include <string.h>

#include <ctype.h>

/* Size in pixels of the circular user avatar in the toolbar. */
#define USER_AVATAR_SIZE 36

/* ------------------------------------------------------------ small helpers */

static void app_capture_renewed_cookie(App *app, const ApiResult *result);
static void app_update_user_avatar(App *app);

void
app_clear_listbox(GtkListBox *list)
{
    if (!list) return;
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(GTK_WIDGET(list))) != NULL)
        gtk_list_box_remove(list, child);
}

GtkWidget *
app_make_card(void)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(box, "slot-card");
    gtk_widget_set_margin_start(box, 6);
    gtk_widget_set_margin_end(box, 6);
    gtk_widget_set_margin_top(box, 3);
    gtk_widget_set_margin_bottom(box, 3);
    return box;
}

static void
uri_launch_done(GObject *source, GAsyncResult *result, gpointer user_data)
{
    (void) user_data;
    GError *error = NULL;
    gtk_uri_launcher_launch_finish(GTK_URI_LAUNCHER(source), result, &error);
    g_clear_error(&error); /* Best effort: opening the browser is a shortcut. */
}

void
app_open_in_browser(App *app, const gchar *url)
{
    if (!url || !app || !app->window) return;
    GtkUriLauncher *launcher = gtk_uri_launcher_new(url);
    gtk_uri_launcher_launch(launcher, GTK_WINDOW(app->window), NULL,
                            uri_launch_done, NULL);
    g_object_unref(launcher);
}

void
app_set_banner(App *app, const gchar *message)
{
    if (!app) return;
    gboolean show = message && message[0] != '\0';
    if (app->banner && app->banner_label) {
        if (show)
            gtk_label_set_text(GTK_LABEL(app->banner_label), message);
        gtk_widget_set_visible(app->banner, show);
    }
    if (app->fs_banner && app->fs_banner_label) {
        if (show)
            gtk_label_set_text(GTK_LABEL(app->fs_banner_label), message);
        gtk_widget_set_visible(app->fs_banner, show);
    }
}

void
app_set_save_status(App *app, const gchar *message)
{
    if (!app || !app->save_status_label) return;
    gtk_label_set_text(GTK_LABEL(app->save_status_label), message ? message : "");
}

void
app_set_busy(App *app, gboolean busy)
{
    app->busy = busy;
    if (app->refresh_button)
        gtk_widget_set_sensitive(app->refresh_button, !busy);
    if (busy) {
        if (app->login_spinner) {
            /* Hidden when idle so it does not push the Accedi button right. */
            gtk_widget_set_visible(app->login_spinner, TRUE);
            gtk_spinner_start(GTK_SPINNER(app->login_spinner));
        }
    } else {
        if (app->login_spinner) {
            gtk_spinner_stop(GTK_SPINNER(app->login_spinner));
            gtk_widget_set_visible(app->login_spinner, FALSE);
        }
    }
    if (app->login_button)
        gtk_widget_set_sensitive(app->login_button, !busy);
    if (app->login_code_button)
        gtk_widget_set_sensitive(app->login_code_button, !busy);
}

/* ------------------------------------------------------------ update check */

static void
update_bar_refresh_visibility(App *app)
{
    if (!app || !app->update_bar) return;
    gboolean fullscreen = app->window &&
        gtk_window_is_fullscreen(GTK_WINDOW(app->window));
    gboolean show = app->update_available && !app->update_dismissed && !fullscreen;
    gtk_widget_set_visible(app->update_bar, show);
}

static void
on_update_dismiss_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    App *app = user_data;
    app->update_dismissed = TRUE;
    update_bar_refresh_visibility(app);
}

static void
on_update_open_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    App *app = user_data;
    if (app->update_url && app->update_url[0] != '\0')
        app_open_in_browser(app, app->update_url);
}

static void
update_check_done(const UpdateInfo *info, const gchar *error, gpointer user_data)
{
    App *app = user_data;
    app->update_check_inflight = FALSE;
    if (error || !info || !info->latest_version) return;

    gboolean same_version =
        g_strcmp0(app->update_latest_version, info->latest_version) == 0;
    if (!same_version) {
        g_free(app->update_url);
        app->update_url = g_strdup(info->release_url);
        g_free(app->update_latest_version);
        app->update_latest_version = g_strdup(info->latest_version);
        app->update_dismissed = FALSE;
    }

    app->update_available = info->update_available;
    if (app->update_available && app->update_label) {
        gchar *text = g_strdup_printf(
            "Aggiornamento disponibile: versione %s (installata %s).",
            info->latest_version, info->current_version);
        gtk_label_set_text(GTK_LABEL(app->update_label), text);
        g_free(text);
    }
    update_bar_refresh_visibility(app);
}

void
app_check_updates(App *app)
{
    if (!app || app->update_check_inflight) return;
    app->update_check_inflight = TRUE;
    update_check_async(update_check_done, app);
}

static gboolean
update_check_periodic_cb(gpointer user_data)
{
    app_check_updates(user_data);
    return G_SOURCE_CONTINUE;
}

/* ------------------------------------------------------------ fullscreen / cursor */

static gboolean
app_is_fullscreen_dashboard(App *app)
{
    return app && app->window && app->logged_in &&
           gtk_window_is_fullscreen(GTK_WINDOW(app->window));
}

static gboolean
hide_cursor_cb(gpointer user_data)
{
    App *app = user_data;
    app->cursor_timer = 0;
    if (app_is_fullscreen_dashboard(app)) {
        gtk_widget_set_cursor_from_name(app->window, "none");
        app->cursor_hidden = TRUE;
    }
    return G_SOURCE_REMOVE;
}

static void
cursor_reset(App *app)
{
    if (!app) return;
    if (app->cursor_timer) {
        g_source_remove(app->cursor_timer);
        app->cursor_timer = 0;
    }
    if (app->cursor_hidden && app->window) {
        gtk_widget_set_cursor_from_name(app->window, NULL);
        app->cursor_hidden = FALSE;
    }
}

static void
cursor_poke(App *app)
{
    if (!app || !app->window) return;
    if (app->cursor_hidden) {
        gtk_widget_set_cursor_from_name(app->window, NULL);
        app->cursor_hidden = FALSE;
    }
    if (app->cursor_timer) {
        g_source_remove(app->cursor_timer);
        app->cursor_timer = 0;
    }
    if (app_is_fullscreen_dashboard(app))
        app->cursor_timer = g_timeout_add_seconds(3, hide_cursor_cb, app);
}

static gboolean
fs_scale_timeout_cb(gpointer user_data)
{
    App *app = user_data;
    if (app_is_fullscreen_dashboard(app))
        app_fullscreen_scale_update(app, TRUE);
    return G_SOURCE_REMOVE;
}

/* Switches between the normal tabbed UI and the fullscreen "Adesso"
   dashboard whenever the window's fullscreen state changes (F11, compositor
   shortcut, WM button, ...). */
static void
app_update_fullscreen_view(App *app)
{
    if (!app || !app->window) return;
    gboolean fullscreen = gtk_window_is_fullscreen(GTK_WINDOW(app->window));
    gboolean show_fs = fullscreen && app->logged_in;

    if (app->header_bar)
        gtk_widget_set_visible(app->header_bar, !fullscreen);
    update_bar_refresh_visibility(app);
    if (app->main_inner_stack)
        gtk_stack_set_visible_child_name(GTK_STACK(app->main_inner_stack),
                                         show_fs ? "fullscreen" : "normal");
    if (show_fs) {
        app_fullscreen_clock_refresh(app);
        app_fullscreen_refresh(app);
        app_fullscreen_scale_update(app, TRUE);
        cursor_poke(app);
        g_timeout_add(250, fs_scale_timeout_cb, app);
    } else {
        cursor_reset(app);
    }
}

static void
on_window_fullscreened(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    (void) object;
    (void) pspec;
    app_update_fullscreen_view(user_data);
}

static void
on_window_map(GtkWidget *widget, gpointer user_data)
{
    (void) widget;
    App *app = user_data;
    app_update_fullscreen_view(app);
    cursor_poke(app);
}

static void
on_window_destroy(GtkWidget *widget, gpointer user_data)
{
    (void) widget;
    App *app = user_data;
    if (app->cursor_timer) {
        g_source_remove(app->cursor_timer);
        app->cursor_timer = 0;
    }
    if (app->update_timer) {
        g_source_remove(app->update_timer);
        app->update_timer = 0;
    }
    g_clear_pointer(&app->update_url, g_free);
    g_clear_pointer(&app->update_latest_version, g_free);
}

static void
toggle_fullscreen(App *app)
{
    if (!app || !app->window) return;
    if (gtk_window_is_fullscreen(GTK_WINDOW(app->window)))
        gtk_window_unfullscreen(GTK_WINDOW(app->window));
    else
        gtk_window_fullscreen(GTK_WINDOW(app->window));
}

static gboolean
on_window_key_pressed(GtkEventControllerKey *controller, guint keyval,
                      guint keycode, GdkModifierType state, gpointer user_data)
{
    (void) controller;
    (void) keycode;
    App *app = user_data;
    cursor_poke(app);
    GdkModifierType mods = state & gtk_accelerator_get_default_mod_mask();

    if (keyval == GDK_KEY_F11) {
        toggle_fullscreen(app);
        return TRUE;
    }
    if (keyval == GDK_KEY_Escape) {
        if (app->window && gtk_window_is_fullscreen(GTK_WINDOW(app->window))) {
            gtk_window_unfullscreen(GTK_WINDOW(app->window));
            return TRUE;
        }
        return FALSE;
    }
    if (keyval == GDK_KEY_F5 && app->logged_in) {
        app_refresh_slots(app);
        return TRUE;
    }
    /* Letter shortcuts only on the fullscreen dashboard, never while typing. */
    if (mods == 0 && app_is_fullscreen_dashboard(app) &&
        (keyval == GDK_KEY_r || keyval == GDK_KEY_R)) {
        app_refresh_slots(app);
        return TRUE;
    }
    return FALSE;
}

static void
on_window_motion(GtkEventControllerMotion *controller, gdouble x, gdouble y,
                 gpointer user_data)
{
    (void) controller;
    (void) x;
    (void) y;
    cursor_poke(user_data);
}

/* ------------------------------------------------------------ JSON parsing */

static GArray *
parse_slots_json(const gchar *body)
{
    GArray *slots = g_array_new(FALSE, FALSE, sizeof(Slot *));
    if (!body || body[0] == '\0') return slots;

    JsonParser *parser = json_parser_new();
    GError *error = NULL;
    if (!json_parser_load_from_data(parser, body, -1, &error)) {
        g_clear_error(&error);
        g_object_unref(parser);
        return slots;
    }
    JsonNode *root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_ARRAY(root)) {
        g_object_unref(parser);
        return slots;
    }

    JsonArray *array = json_node_get_array(root);
    guint len = json_array_get_length(array);
    for (guint i = 0; i < len; i++) {
        JsonObject *obj = json_array_get_object_element(array, i);
        if (!obj) continue;
        GDateTime *start = NULL, *end = NULL;
        const gchar *start_s = json_object_get_string_member(obj, "startDateTime");
        const gchar *end_s = json_object_get_string_member(obj, "endDateTime");
        if (!slot_parse_datetime(start_s, &start)) continue;
        if (!slot_parse_datetime(end_s, &end)) {
            g_date_time_unref(start);
            continue;
        }
        gint id = (gint) json_object_get_int_member_with_default(obj, "id", 0);
        const gchar *materia = json_object_get_string_member_with_default(obj, "materia", "");
        const gchar *argomento = json_object_get_string_member_with_default(obj, "argomento", "");
        Slot *slot = slot_new(id, start, end, materia, argomento);
        g_date_time_unref(start);
        g_date_time_unref(end);
        g_array_append_val(slots, slot);
    }
    g_object_unref(parser);
    slots_sort(slots);
    return slots;
}

static gboolean
parse_first_update_id(const gchar *body, gint *out_id)
{
    if (!body || !out_id) return FALSE;
    JsonParser *parser = json_parser_new();
    GError *error = NULL;
    gboolean ok = FALSE;
    if (json_parser_load_from_data(parser, body, -1, &error)) {
        JsonNode *root = json_parser_get_root(parser);
        if (root && JSON_NODE_HOLDS_ARRAY(root)) {
            JsonArray *array = json_node_get_array(root);
            if (json_array_get_length(array) > 0) {
                JsonObject *obj = json_array_get_object_element(array, 0);
                if (obj && json_object_has_member(obj, "id")) {
                    *out_id = (gint) json_object_get_int_member(obj, "id");
                    ok = TRUE;
                }
            }
        }
    }
    g_clear_error(&error);
    g_object_unref(parser);
    return ok;
}

/* ------------------------------------------------------------ slot refresh */

typedef struct {
    App *app;
    gboolean silent;
} RefreshCtx;

static void
refresh_done(ApiResult *result, gpointer user_data)
{
    RefreshCtx *ctx = user_data;
    App *app = ctx->app;
    gboolean silent = ctx->silent;
    g_free(ctx);

    app->slots_inflight = FALSE;
    app_fullscreen_set_refreshing(app, FALSE);
    app_capture_renewed_cookie(app, result);

    if (result->error) {
        if (!silent) app_set_banner(app, result->error);
        return;
    }
    if (result->status == 401 || result->status == 302 || result->status == 301 ||
        result->status == 307 || result->status == 308) {
        app_handle_session_expired(app);
        return;
    }
    if (result->status != 200) {
        if (!silent)
            app_set_banner(app, "Impossibile caricare gli slot. Premere «Aggiorna» (o R) per riprovare.");
        return;
    }

    GArray *new_slots = parse_slots_json(result->body);
    if (app->slots) slots_free(app->slots);
    app->slots = new_slots;
    app->seconds_since_refresh = 0;
    app_fullscreen_set_updated(app);
    if (!silent) app_set_banner(app, NULL);
    app_rebuild_all_lists(app);
}

static void
app_refresh_slots_impl(App *app, gboolean silent)
{
    if (!app->logged_in) return;
    if (app->slots_inflight) return;
    app->slots_inflight = TRUE;
    app_fullscreen_set_refreshing(app, TRUE);
    RefreshCtx *ctx = g_new0(RefreshCtx, 1);
    ctx->app = app;
    ctx->silent = silent;
    api_perform_async(&app->api, API_GET, "pianostudio.json", NULL, refresh_done, ctx);
}

void
app_refresh_slots(App *app)
{
    app_refresh_slots_impl(app, FALSE);
}

/* ------------------------------------------------------------ user avatar */

static const gchar *
app_display_name(const App *app)
{
    if (app->full_name && app->full_name[0])
        return app->full_name;
    if (app->user_name && app->user_name[0])
        return app->user_name;
    return NULL;
}

/* Decodes the profile picture, centre-crops it to a square, scales it to
   USER_AVATAR_SIZE and applies a circular alpha mask so the avatar is
   rounded like the web client's .avatar (CSS border-radius does not clip
   GtkImage contents in GTK4). Returns NULL if the data is not an image. */
static GdkTexture *
avatar_texture_from_bytes(const void *data, gsize len)
{
    GInputStream *stream = g_memory_input_stream_new_from_data(data, len, NULL);
    GError *error = NULL;
    GdkPixbuf *src = gdk_pixbuf_new_from_stream(stream, NULL, &error);
    g_object_unref(stream);
    if (!src)
        return NULL;

    int w = gdk_pixbuf_get_width(src);
    int h = gdk_pixbuf_get_height(src);
    if (w <= 0 || h <= 0) {
        g_object_unref(src);
        return NULL;
    }
    GdkPixbuf *dst = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8,
                                    USER_AVATAR_SIZE, USER_AVATAR_SIZE);
    if (!dst) {
        g_object_unref(src);
        return NULL;
    }
    double scale = MAX((double) USER_AVATAR_SIZE / w,
                       (double) USER_AVATAR_SIZE / h);
    double sw = w * scale;
    double sh = h * scale;
    gdk_pixbuf_scale(src, dst, 0, 0, USER_AVATAR_SIZE, USER_AVATAR_SIZE,
                     (USER_AVATAR_SIZE - sw) / 2.0,
                     (USER_AVATAR_SIZE - sh) / 2.0,
                     scale, scale, GDK_INTERP_BILINEAR);
    g_object_unref(src);

    /* Circular alpha mask with a soft edge for anti-aliasing. */
    guint8 *pixels = gdk_pixbuf_get_pixels(dst);
    int stride = gdk_pixbuf_get_rowstride(dst);
    int channels = gdk_pixbuf_get_n_channels(dst);
    double radius = USER_AVATAR_SIZE / 2.0;
    for (int y = 0; y < USER_AVATAR_SIZE; y++) {
        guint8 *row = pixels + y * stride;
        for (int x = 0; x < USER_AVATAR_SIZE; x++) {
            double dx = x + 0.5 - radius;
            double dy = y + 0.5 - radius;
            double coverage = CLAMP(radius - sqrt(dx * dx + dy * dy), 0.0, 1.0);
            guint8 *pixel = row + x * channels;
            pixel[3] = (guint8) (pixel[3] * coverage + 0.5);
        }
    }

    GBytes *bytes = g_bytes_new(pixels, (gsize) stride * USER_AVATAR_SIZE);
    GdkTexture *texture = gdk_memory_texture_new(USER_AVATAR_SIZE, USER_AVATAR_SIZE,
                                                 GDK_MEMORY_R8G8B8A8,
                                                 bytes, (gsize) stride);
    g_bytes_unref(bytes);
    g_object_unref(dst);
    return texture;
}

/* Downloads the profile picture through the server proxy
   ("user/picture") once per login and shows it in the avatar; on any
   failure (local user, network error, not an image) the avatar falls
   back to the initial. */
static void
fetch_user_picture_done(ApiResult *result, gpointer user_data)
{
    App *app = user_data;
    if (result->error || result->status != 200 || !result->body ||
        result->body_len < 8) {
        if (app->user_avatar_image)
            gtk_widget_set_visible(app->user_avatar_image, FALSE);
        if (app->user_avatar_initial)
            gtk_widget_set_visible(app->user_avatar_initial, TRUE);
        return;
    }
    GdkTexture *texture = avatar_texture_from_bytes(result->body, result->body_len);
    if (texture) {
        if (app->user_avatar_image)
            gtk_image_set_from_paintable(GTK_IMAGE(app->user_avatar_image),
                                         GDK_PAINTABLE(texture));
        g_object_unref(texture);
    } else {
        if (app->user_avatar_image)
            gtk_widget_set_visible(app->user_avatar_image, FALSE);
        if (app->user_avatar_initial)
            gtk_widget_set_visible(app->user_avatar_initial, TRUE);
    }
}

static void
app_fetch_user_picture(App *app)
{
    api_perform_async(&app->api, API_GET, "user/picture", NULL,
                      fetch_user_picture_done, app);
}

static void
app_update_user_avatar(App *app)
{
    if (!app->user_avatar)
        return;
    const gchar *name = app_display_name(app);
    gchar initial[2] = { '?', '\0' };
    if (name && name[0])
        initial[0] = (gchar) toupper((int) name[0]);
    if (app->user_avatar_initial)
        gtk_label_set_text(GTK_LABEL(app->user_avatar_initial), initial);
    if (app->user_picture && app->user_picture[0]) {
        if (app->user_avatar_image)
            gtk_widget_set_visible(app->user_avatar_image, TRUE);
        if (app->user_avatar_initial)
            gtk_widget_set_visible(app->user_avatar_initial, FALSE);
        if (!app->user_picture_requested) {
            app->user_picture_requested = TRUE;
            app_fetch_user_picture(app);
        }
    } else {
        if (app->user_avatar_image)
            gtk_widget_set_visible(app->user_avatar_image, FALSE);
        if (app->user_avatar_initial)
            gtk_widget_set_visible(app->user_avatar_initial, TRUE);
    }
}

/* ------------------------------------------------------------ user info */

static void
fetch_user_done(ApiResult *result, gpointer user_data)
{
    App *app = user_data;
    app_capture_renewed_cookie(app, result);
    if (result->error || result->status != 200 || !result->body) return;

    JsonParser *parser = json_parser_new();
    GError *error = NULL;
    if (!json_parser_load_from_data(parser, result->body, -1, &error)) {
        g_clear_error(&error);
        g_object_unref(parser);
        return;
    }
    JsonNode *root = json_parser_get_root(parser);
    if (root && JSON_NODE_HOLDS_OBJECT(root)) {
        JsonObject *obj = json_node_get_object(root);
        g_free(app->user_name);
        g_free(app->full_name);
        app->user_name = g_strdup(json_object_get_string_member_with_default(obj, "userName", ""));
        app->full_name = g_strdup(json_object_get_string_member_with_default(obj, "fullName", ""));
        app->user_local = json_object_get_boolean_member_with_default(obj, "local", FALSE);
        const gchar *picture = json_object_get_string_member_with_default(obj, "picture", "");
        g_free(app->user_picture);
        app->user_picture = g_strdup(picture);

        const gchar *display = (app->full_name && app->full_name[0]) ? app->full_name
            : (app->user_name ? app->user_name : "");
        gchar *text;
        if (app->user_name && app->user_name[0] && app->full_name &&
            app->full_name[0] && strcmp(app->user_name, app->full_name) != 0)
            text = g_strdup_printf("Benvenuto, %s (%s)%s", display, app->user_name,
                                     app->user_local ? " · utente locale" : "");
        else
            text = g_strdup_printf("Benvenuto, %s%s", display,
                                    app->user_local ? " · utente locale" : "");
        if (app->user_label) gtk_label_set_text(GTK_LABEL(app->user_label), text);
        if (app->fs_user_label) gtk_label_set_text(GTK_LABEL(app->fs_user_label), text);
        g_free(text);
        app_update_user_avatar(app);
    }
    g_object_unref(parser);
}

static void
app_fetch_user(App *app)
{
    api_perform_async(&app->api, API_GET, "user", NULL, fetch_user_done, app);
}

/* ------------------------------------------------------------ update (save) */

typedef struct {
    App *app;
    gint id;                  /* -1 = create */
    GDateTime *start;
    GDateTime *end;
    gchar *materia;
    gchar *argomento;
    gboolean deleted;
} UpdateCtx;

static void
update_ctx_free(UpdateCtx *ctx)
{
    if (!ctx) return;
    if (ctx->start) g_date_time_unref(ctx->start);
    if (ctx->end) g_date_time_unref(ctx->end);
    g_free(ctx->materia);
    g_free(ctx->argomento);
    g_free(ctx);
}

/* The auth cookie is sliding: the server may renew it (including the
   chunked C1..Cn variants) on any response. Keep the stored session in
   sync so the app does not silently lose access later. */
static void
app_capture_renewed_cookie(App *app, const ApiResult *result)
{
    if (!app->logged_in || !result->set_cookie || result->set_cookie[0] == '\0')
        return;
    if (g_strcmp0(result->set_cookie, app->api.cookie) == 0)
        return;
    g_free(app->api.cookie);
    app->api.cookie = g_strdup(result->set_cookie);
    g_free(app->cfg.auth_cookie);
    app->cfg.auth_cookie = g_strdup(result->set_cookie);
    config_save(&app->cfg);
}

static void
update_done(ApiResult *result, gpointer user_data)
{
    UpdateCtx *ctx = user_data;
    App *app = ctx->app;

    app_capture_renewed_cookie(app, result);
    if (result->error || result->status != 200) {
        if (result->status == 401 || result->status == 302)
            app_handle_session_expired(app);
        else
            app_set_banner(app, "Impossibile salvare la riga. Controllare la connessione e riprovare.");
        app_set_save_status(app, "Errore di salvataggio");
        update_ctx_free(ctx);
        return;
    }

    gint effective_id = ctx->id;
    if (ctx->id == -1) {
        gint returned = -1;
        if (parse_first_update_id(result->body, &returned))
            effective_id = returned;
    }

    if (!app->slots) app->slots = g_array_new(FALSE, FALSE, sizeof(Slot *));

    if (ctx->deleted) {
        for (guint i = 0; i < app->slots->len; i++) {
            Slot *s = g_array_index(app->slots, Slot *, i);
            if (s->id == ctx->id) {
                slot_free(s);
                g_array_remove_index(app->slots, i);
                break;
            }
        }
    } else if (ctx->id == -1) {
        Slot *slot = slot_new(effective_id, ctx->start, ctx->end, ctx->materia, ctx->argomento);
        g_array_append_val(app->slots, slot);
    } else {
        for (guint i = 0; i < app->slots->len; i++) {
            Slot *s = g_array_index(app->slots, Slot *, i);
            if (s->id == ctx->id) {
                g_date_time_unref(s->start);
                g_date_time_unref(s->end);
                s->start = g_date_time_ref(ctx->start);
                s->end = g_date_time_ref(ctx->end);
                g_free(s->materia);
                g_free(s->argomento);
                s->materia = g_strdup(ctx->materia ? ctx->materia : "");
                s->argomento = g_strdup(ctx->argomento ? ctx->argomento : "");
                break;
            }
        }
    }

    slots_sort(app->slots);
    app_rebuild_all_lists(app);

    GDateTime *now = g_date_time_new_now_local();
    gchar *stamp = g_date_time_format(now, "%H:%M:%S");
    gchar *status = g_strdup_printf("Salvato alle %s", stamp);
    app_set_save_status(app, status);
    g_free(status);
    g_free(stamp);
    g_date_time_unref(now);

    update_ctx_free(ctx);
    /* Reconcile with the server (gets the real id for new slots too). */
    app_refresh_slots_impl(app, TRUE);
}

void
app_perform_update(App *app, gint id, GDateTime *start, GDateTime *end,
                   const gchar *materia, const gchar *argomento, gboolean deleted)
{
    if (!app || !start || !end) return;
    app_set_save_status(app, "Salvataggio in corso…");

    gchar *start_iso = slot_format_datetime(start);
    gchar *end_iso = slot_format_datetime(end);
    gchar *payload = api_build_update_json(id, start_iso, end_iso, materia, argomento, deleted);
    g_free(start_iso);
    g_free(end_iso);

    UpdateCtx *ctx = g_new0(UpdateCtx, 1);
    ctx->app = app;
    ctx->id = id;
    ctx->start = g_date_time_ref(start);
    ctx->end = g_date_time_ref(end);
    ctx->materia = g_strdup(materia ? materia : "");
    ctx->argomento = g_strdup(argomento ? argomento : "");
    ctx->deleted = deleted;

    api_perform_async(&app->api, API_POST, "update", payload, update_done, ctx);
    g_free(payload);
}

/* ------------------------------------------------------------ session flow */

void
app_rebuild_all_lists(App *app)
{
    app_day_rebuild(app);
    app_now_refresh(app);
    app_fullscreen_refresh(app);
    app_edit_rebuild(app);
}

void
app_show_login(App *app, const gchar *error_message)
{
    app->logged_in = FALSE;
    app_set_busy(app, FALSE);
    app_chime_reset(app);
    if (app->stack)
        gtk_stack_set_visible_child_name(GTK_STACK(app->stack), "login");
    if (app->login_error) {
        if (error_message && error_message[0] != '\0') {
            gtk_label_set_text(GTK_LABEL(app->login_error), error_message);
            gtk_widget_set_visible(app->login_error, TRUE);
        } else {
            gtk_widget_set_visible(app->login_error, FALSE);
        }
    }
    app_update_fullscreen_view(app);
}

void
app_handle_session_expired(App *app)
{
    g_clear_pointer(&app->api.cookie, g_free);
    g_clear_pointer(&app->cfg.auth_cookie, g_free);
    config_save(&app->cfg);
    app_show_login(app, "Sessione scaduta. Effettuare di nuovo l’accesso.");
    if (app->login_password)
        gtk_editable_set_text(GTK_EDITABLE(app->login_password), "");
}

typedef struct {
    App *app;
    gboolean silent;
    gchar *username;
    gchar *password;
    gboolean remember;
} LoginCtx;

static void
login_ctx_free(LoginCtx *ctx)
{
    if (!ctx) return;
    g_free(ctx->username);
    g_free(ctx->password);
    g_free(ctx);
}

static void
login_done(ApiResult *result, gpointer user_data)
{
    LoginCtx *ctx = user_data;
    App *app = ctx->app;

    app_set_busy(app, FALSE);

    if (result->error) {
        if (!ctx->silent)
            app_show_login(app, result->error);
        else
            app_show_login(app, "Impossibile contattare il server. Verificare l’indirizzo del server.");
        login_ctx_free(ctx);
        return;
    }
    if (result->status == 401) {
        app_show_login(app, "Credenziali non valide.");
        if (app->login_password)
            gtk_editable_set_text(GTK_EDITABLE(app->login_password), "");
        login_ctx_free(ctx);
        return;
    }
    if (result->status != 200) {
        app_show_login(app, "Accesso non riuscito. Riprovare.");
        login_ctx_free(ctx);
        return;
    }

    /* Persist session (and, only if requested, credentials for re-login). */
    g_free(app->api.cookie);
    app->api.cookie = g_strdup(result->set_cookie);
    g_free(app->cfg.auth_cookie);
    app->cfg.auth_cookie = g_strdup(app->api.cookie);
    g_free(app->cfg.base_url);
    app->cfg.base_url = g_strdup(app->api.base_url);
    g_free(app->cfg.username);
    app->cfg.username = g_strdup(ctx->username ? ctx->username : "admin");
    app->cfg.remember_credentials = ctx->remember;
    g_free(app->cfg.password);
    app->cfg.password = ctx->remember ? g_strdup(ctx->password) : NULL;
    config_save(&app->cfg);

    login_ctx_free(ctx);
    app_enter_main(app);
}

static void
start_login_with(App *app, const gchar *base_url, const gchar *username,
                 const gchar *password, gboolean remember, gboolean silent)
{
    api_client_set_base_url(&app->api, base_url);
    app_set_busy(app, TRUE);
    if (app->login_error)
        gtk_widget_set_visible(app->login_error, FALSE);

    LoginCtx *ctx = g_new0(LoginCtx, 1);
    ctx->app = app;
    ctx->silent = silent;
    ctx->username = g_strdup(username ? username : "");
    ctx->password = g_strdup(password ? password : "");
    ctx->remember = remember;

    gchar *payload = api_build_login_json(ctx->username, ctx->password);
    api_perform_async(&app->api, API_POST, "login", payload, login_done, ctx);
    g_free(payload);
}

void
app_start_login(App *app)
{
    const gchar *base_url = app->login_base_url
        ? gtk_editable_get_text(GTK_EDITABLE(app->login_base_url)) : app->cfg.base_url;
    const gchar *username = app->login_username
        ? gtk_editable_get_text(GTK_EDITABLE(app->login_username)) : app->cfg.username;
    const gchar *password = app->login_password
        ? gtk_editable_get_text(GTK_EDITABLE(app->login_password)) : "";
    gboolean remember = app->login_remember
        ? gtk_check_button_get_active(GTK_CHECK_BUTTON(app->login_remember)) : FALSE;

    if (!username || username[0] == '\0') username = "admin";

    start_login_with(app, base_url, username, password, remember, FALSE);
}

void
app_start_login_silent(App *app)
{
    if (!app->cfg.password) return;
    start_login_with(app, app->cfg.base_url, app->cfg.username,
                     app->cfg.password, TRUE, TRUE);
}

static void code_auth_status_done(ApiResult *result, gpointer user_data);

static void
code_exchange_done(ApiResult *result, gpointer user_data)
{
    App *app = user_data;

    if (result->error) {
        app_show_login(app, result->error);
        return;
    }
    if (result->status == 429) {
        g_clear_pointer(&app->api.cookie, g_free);
        app_show_login(app, "Troppi tentativi. Attendere qualche minuto e riprovare.");
        return;
    }
    if (result->status == 400 || result->status == 401 || result->status == 404) {
        g_clear_pointer(&app->api.cookie, g_free);
        app_show_login(app, "Codice non valido o scaduto. "
                            "Generare un nuovo codice dal browser e riprovare.");
        return;
    }
    if (result->status != 200) {
        g_clear_pointer(&app->api.cookie, g_free);
        app_show_login(app, "Accesso non riuscito. Riprovare.");
        return;
    }
    if (!result->set_cookie || result->set_cookie[0] == '\0') {
        g_clear_pointer(&app->api.cookie, g_free);
        app_show_login(app, "Il server non ha restituito una sessione valida. Riprovare.");
        return;
    }

    g_free(app->api.cookie);
    app->api.cookie = g_strdup(result->set_cookie);
    if (app->login_error)
        gtk_widget_set_visible(app->login_error, FALSE);
    api_perform_async(&app->api, API_GET, "auth-status", NULL, code_auth_status_done, app);
}

static void
code_auth_status_done(ApiResult *result, gpointer user_data)
{
    App *app = user_data;

    if (result->error) {
        g_clear_pointer(&app->api.cookie, g_free);
        app_show_login(app, result->error);
        return;
    }
    if (result->status != 200) {
        g_clear_pointer(&app->api.cookie, g_free);
        app_show_login(app, "Codice non valido o sessione scaduta. "
                            "Generare un nuovo codice dal browser e riprovare.");
        return;
    }

    /* auth-status renews the sliding cookie: prefer the renewed value. */
    if (result->set_cookie && result->set_cookie[0] != '\0') {
        g_free(app->api.cookie);
        app->api.cookie = g_strdup(result->set_cookie);
    }

    g_free(app->cfg.auth_cookie);
    app->cfg.auth_cookie = g_strdup(app->api.cookie);
    g_free(app->cfg.base_url);
    app->cfg.base_url = g_strdup(app->api.base_url);
    /* Using Nextcloud must drop any old remembered local PIN so it cannot
       silently log back in later (after logout or session expiry). */
    g_clear_pointer(&app->cfg.password, g_free);
    app->cfg.remember_credentials = FALSE;
    if (app->login_password)
        gtk_editable_set_text(GTK_EDITABLE(app->login_password), "");
    if (app->login_remember)
        gtk_check_button_set_active(GTK_CHECK_BUTTON(app->login_remember), FALSE);
    config_save(&app->cfg);
    if (app->login_code_entry)
        gtk_editable_set_text(GTK_EDITABLE(app->login_code_entry), "");
    app_enter_main(app);
}

void
app_start_login_with_code(App *app)
{
    if (!app || app->busy || !app->login_code_entry) return;

    gchar *code = g_strstrip(g_strdup(
        gtk_editable_get_text(GTK_EDITABLE(app->login_code_entry))));
    if (code[0] == '\0') {
        g_free(code);
        app_show_login(app, "Inserire il codice mostrato dal browser.");
        return;
    }

    const gchar *base_url = app->login_base_url
        ? gtk_editable_get_text(GTK_EDITABLE(app->login_base_url)) : app->cfg.base_url;
    api_client_set_base_url(&app->api, base_url);
    g_clear_pointer(&app->api.cookie, g_free);

    gchar *payload = api_build_exchange_json(code);
    g_free(code);

    app_set_busy(app, TRUE);
    if (app->login_error)
        gtk_widget_set_visible(app->login_error, FALSE);
    api_perform_async(&app->api, API_POST, "auth/exchange", payload,
                      code_exchange_done, app);
    g_free(payload);
}

static void
restore_done(ApiResult *result, gpointer user_data)
{
    App *app = user_data;
    if (!result->error && result->status == 200) {
        app_enter_main(app);
        return;
    }
    if (result->error) {
        app_show_login(app, result->error);
        return;
    }
    /* Cookie expired: try remembered credentials, else show the form. */
    g_clear_pointer(&app->api.cookie, g_free);
    if (app->cfg.remember_credentials && app->cfg.password) {
        app_start_login_silent(app);
    } else {
        app_show_login(app, NULL);
    }
}

void
app_try_restore(App *app)
{
    if (app->cfg.auth_cookie && app->cfg.auth_cookie[0] != '\0') {
        g_free(app->api.cookie);
        app->api.cookie = g_strdup(app->cfg.auth_cookie);
        app_set_busy(app, TRUE);
        api_perform_async(&app->api, API_GET, "auth-status", NULL, restore_done, app);
    } else if (app->cfg.remember_credentials && app->cfg.password) {
        app_start_login_silent(app);
    } else {
        app_show_login(app, NULL);
    }
}

static gboolean
tick_cb(gpointer user_data)
{
    App *app = user_data;
    if (!app->logged_in) return G_SOURCE_CONTINUE;

    GDateTime *now = g_date_time_new_now_local();
    if (app->clock_label) {
        gchar *long_date = slot_format_long_date(now);
        gchar *time = g_date_time_format(now, "%H:%M:%S");
        gchar *text = g_strdup_printf("%s — %s", long_date, time);
        gtk_label_set_text(GTK_LABEL(app->clock_label), text);
        g_free(text);
        g_free(time);
        g_free(long_date);
    }

    app_now_refresh(app);
    app_fullscreen_clock_refresh(app);
    app_fullscreen_refresh(app);
    if (app_is_fullscreen_dashboard(app))
        app_fullscreen_scale_update(app, FALSE);
    app_day_tick(app);
    app_chime_check(app, now);
    g_date_time_unref(now);

    app->seconds_since_refresh++;
    if (app->seconds_since_refresh >= 120) {
        app->seconds_since_refresh = 0;
        app_refresh_slots(app);
    }
    return G_SOURCE_CONTINUE;
}

void
app_enter_main(App *app)
{
    app->logged_in = TRUE;
    app_set_busy(app, FALSE);
    app_set_banner(app, NULL);
    if (app->stack)
        gtk_stack_set_visible_child_name(GTK_STACK(app->stack), "main");
    if (!app->slots && app->fs_status_label)
        gtk_label_set_text(GTK_LABEL(app->fs_status_label), "Caricamento…");
    app_update_fullscreen_view(app);
    if (!app->timers_started) {
        app->timers_started = TRUE;
        g_timeout_add_seconds(1, tick_cb, app);
        tick_cb(app);
    }
    app_fetch_user(app);
    app_refresh_slots(app);
}

static void
clear_logged_in_state(App *app)
{
    if (app->slots) {
        slots_free(app->slots);
        app->slots = NULL;
    }
    g_free(app->user_name);
    g_free(app->full_name);
    app->user_name = NULL;
    app->full_name = NULL;
    g_free(app->user_picture);
    app->user_picture = NULL;
    app->user_picture_requested = FALSE;
    app->user_local = FALSE;
    if (app->user_label) gtk_label_set_text(GTK_LABEL(app->user_label), "");
    if (app->fs_user_label) gtk_label_set_text(GTK_LABEL(app->fs_user_label), "");
    if (app->user_avatar) app_update_user_avatar(app);
}

void
app_logout(App *app)
{
    if (!app->logged_in) {
        app_show_login(app, NULL);
        return;
    }

    /* The async helper snapshots the current cookie synchronously, so the
       server-side logout still receives it. */
    api_perform_async(&app->api, API_POST, "logout", NULL, NULL, NULL);

    /* Logout must be immediate and persistent: forget both the session and
       any remembered PIN, otherwise the next launch silently logs back in. */
    g_clear_pointer(&app->api.cookie, g_free);
    g_clear_pointer(&app->cfg.auth_cookie, g_free);
    g_clear_pointer(&app->cfg.password, g_free);
    app->cfg.remember_credentials = FALSE;
    config_save(&app->cfg);

    clear_logged_in_state(app);
    if (app->login_password)
        gtk_editable_set_text(GTK_EDITABLE(app->login_password), "");
    if (app->login_remember)
        gtk_check_button_set_active(GTK_CHECK_BUTTON(app->login_remember), FALSE);
    if (app->login_code_entry)
        gtk_editable_set_text(GTK_EDITABLE(app->login_code_entry), "");
    app_show_login(app, NULL);
}

/* ------------------------------------------------------------ UI construction */

static void
apply_css(void)
{
    static const gchar *css =
        ".slot-card { border-radius: 12px; border: 1px solid alpha(currentColor, 0.15);"
        " background: alpha(currentColor, 0.03); padding: 12px 16px; }"
        ".slot-current { border-left: 6px solid #3584e4; background: rgba(53, 132, 228, 0.16); }"
        ".slot-pausa { border-left: 6px solid #e5a50a; background: rgba(229, 165, 10, 0.14); }"
        ".slot-past { opacity: 0.55; }"
        ".update-banner { padding: 8px 12px; background: alpha(#3584e4, 0.14);"
        " border-bottom: 1px solid alpha(currentColor, 0.15); }"
        ".error-label { color: #e01b24; }"
        ".warning-label { color: #9a6a00; }"
        ".subject-label { font-size: 20px; font-weight: bold; }"
        ".now-subject-label { font-size: 28px; font-weight: bold; }"
        ".section-label { font-weight: bold; letter-spacing: 1px; }"
        ".login-title { font-size: 28px; font-weight: bold; }"
        ".user-avatar { min-width: 36px; min-height: 36px; }"
        ".user-avatar-initial { min-width: 36px; min-height: 36px; border-radius: 50%;"
        " background: #1976d2; color: #fff; font-weight: 600; font-size: 16px; }";
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider, css);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(),
                                               GTK_STYLE_PROVIDER(provider),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

static void
on_refresh_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    app_refresh_slots(user_data);
}

static void
on_logout_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    app_logout(user_data);
}

void
app_build_ui(App *app)
{
    apply_css();
    app_chime_init(app);
    app_fullscreen_init_css(app);

    app->window = gtk_application_window_new(app->app);
    gtk_window_set_title(GTK_WINDOW(app->window), "Piano di studio");
    gtk_window_set_default_size(GTK_WINDOW(app->window), 1100, 750);
    /* Icon theme lookup: the installed theme provides the app id, and the
       embedded resource tree covers running straight from the build dir.
       GtkHeaderBar renders this icon and the standard window title itself. */
    gtk_icon_theme_add_resource_path(
        gtk_icon_theme_get_for_display(gdk_display_get_default()),
        "/net/ccond/pianostudio/icons");
    gtk_window_set_icon_name(GTK_WINDOW(app->window), "net.ccond.pianostudio");
    gtk_window_set_default_icon_name("net.ccond.pianostudio");

    app->header_bar = gtk_header_bar_new();
    gtk_window_set_titlebar(GTK_WINDOW(app->window), app->header_bar);

    GtkWidget *root_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    app->update_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(app->update_bar, "update-banner");
    app->update_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->update_label), 0.0);
    gtk_widget_set_hexpand(app->update_label, TRUE);
    gtk_label_set_wrap(GTK_LABEL(app->update_label), TRUE);
    gtk_box_append(GTK_BOX(app->update_bar), app->update_label);
    GtkWidget *update_open_button = gtk_button_new_with_label("Apri release");
    g_signal_connect(update_open_button, "clicked",
                     G_CALLBACK(on_update_open_clicked), app);
    gtk_box_append(GTK_BOX(app->update_bar), update_open_button);
    GtkWidget *update_close_button =
        gtk_button_new_from_icon_name("window-close-symbolic");
    gtk_widget_set_tooltip_text(update_close_button, "Chiudi");
    gtk_widget_set_valign(update_close_button, GTK_ALIGN_CENTER);
    g_signal_connect(update_close_button, "clicked",
                     G_CALLBACK(on_update_dismiss_clicked), app);
    gtk_box_append(GTK_BOX(app->update_bar), update_close_button);
    gtk_widget_set_visible(app->update_bar, FALSE);
    gtk_box_append(GTK_BOX(root_box), app->update_bar);

    app->stack = gtk_stack_new();
    gtk_widget_set_vexpand(app->stack, TRUE);
    gtk_stack_set_transition_type(GTK_STACK(app->stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_box_append(GTK_BOX(root_box), app->stack);
    gtk_window_set_child(GTK_WINDOW(app->window), root_box);

    gtk_stack_add_named(GTK_STACK(app->stack), login_view_build(app), "login");

    /* ---- main page ---- */
    GtkWidget *main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(toolbar, 12);
    gtk_widget_set_margin_end(toolbar, 12);
    gtk_widget_set_margin_top(toolbar, 10);
    gtk_widget_set_margin_bottom(toolbar, 6);

    /* User avatar: profile picture when available, otherwise the first
       letter of the display name (mirrors the web client navbar). */
    app->user_avatar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_size_request(app->user_avatar, USER_AVATAR_SIZE, USER_AVATAR_SIZE);
    gtk_widget_add_css_class(app->user_avatar, "user-avatar");
    gtk_box_append(GTK_BOX(toolbar), app->user_avatar);

    app->user_avatar_image = gtk_image_new();
    gtk_image_set_pixel_size(GTK_IMAGE(app->user_avatar_image), USER_AVATAR_SIZE);
    gtk_widget_set_size_request(app->user_avatar_image, USER_AVATAR_SIZE, USER_AVATAR_SIZE);
    gtk_widget_set_halign(app->user_avatar_image, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(app->user_avatar_image, GTK_ALIGN_CENTER);
    gtk_widget_set_visible(app->user_avatar_image, FALSE);
    gtk_box_append(GTK_BOX(app->user_avatar), app->user_avatar_image);

    app->user_avatar_initial = gtk_label_new("?");
    gtk_widget_set_size_request(app->user_avatar_initial, USER_AVATAR_SIZE, USER_AVATAR_SIZE);
    gtk_widget_set_halign(app->user_avatar_initial, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(app->user_avatar_initial, GTK_ALIGN_CENTER);
    gtk_label_set_xalign(GTK_LABEL(app->user_avatar_initial), 0.5f);
    gtk_widget_add_css_class(app->user_avatar_initial, "user-avatar-initial");
    gtk_box_append(GTK_BOX(app->user_avatar), app->user_avatar_initial);
    app_update_user_avatar(app);

    app->user_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->user_label), 0.0);
    gtk_widget_add_css_class(app->user_label, "dim-label");
    gtk_box_append(GTK_BOX(toolbar), app->user_label);

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(toolbar), spacer);

    app->clock_label = gtk_label_new("");
    gtk_box_append(GTK_BOX(toolbar), app->clock_label);

    app->refresh_button = gtk_button_new_from_icon_name("view-refresh-symbolic");
    gtk_widget_set_tooltip_text(app->refresh_button, "Aggiorna");
    g_signal_connect(app->refresh_button, "clicked", G_CALLBACK(on_refresh_clicked), app);
    gtk_box_append(GTK_BOX(toolbar), app->refresh_button);

    GtkWidget *logout_button = gtk_button_new_with_label("Esci");
    g_signal_connect(logout_button, "clicked", G_CALLBACK(on_logout_clicked), app);
    gtk_box_append(GTK_BOX(toolbar), logout_button);

    gtk_box_append(GTK_BOX(main_box), toolbar);

    /* error banner */
    app->banner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(app->banner, "error");
    gtk_widget_set_margin_start(app->banner, 12);
    gtk_widget_set_margin_end(app->banner, 12);
    gtk_widget_set_margin_bottom(app->banner, 6);
    gtk_widget_set_visible(app->banner, FALSE);
    app->banner_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->banner_label), 0.0);
    gtk_label_set_wrap(GTK_LABEL(app->banner_label), TRUE);
    gtk_box_append(GTK_BOX(app->banner), app->banner_label);
    gtk_box_append(GTK_BOX(main_box), app->banner);

    app->notebook = gtk_notebook_new();
    gtk_widget_set_vexpand(app->notebook, TRUE);
    gtk_box_append(GTK_BOX(main_box), app->notebook);

    GtkWidget *day_page = day_view_build(app);
    GtkWidget *now_page = now_view_build(app);
    GtkWidget *edit_page = edit_view_build(app);
    gtk_notebook_append_page(GTK_NOTEBOOK(app->notebook), day_page, gtk_label_new("Oggi"));
    gtk_notebook_append_page(GTK_NOTEBOOK(app->notebook), now_page, gtk_label_new("Adesso"));
    gtk_notebook_append_page(GTK_NOTEBOOK(app->notebook), edit_page, gtk_label_new("Modifica"));

    /* Inner stack: normal tabbed client vs. fullscreen "Adesso" dashboard. */
    app->main_inner_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(app->main_inner_stack),
                                  GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_widget_set_vexpand(app->main_inner_stack, TRUE);
    gtk_stack_add_named(GTK_STACK(app->main_inner_stack), main_box, "normal");
    gtk_stack_add_named(GTK_STACK(app->main_inner_stack),
                        fullscreen_view_build(app), "fullscreen");
    gtk_stack_set_visible_child_name(GTK_STACK(app->main_inner_stack), "normal");

    gtk_stack_add_named(GTK_STACK(app->stack), app->main_inner_stack, "main");
    gtk_stack_set_visible_child_name(GTK_STACK(app->stack), "login");

    /* Keyboard: F11 toggles fullscreen, Esc leaves it, F5/R refreshes the
       fullscreen dashboard (same keys as the standalone status app). */
    GtkEventController *key = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);
    g_signal_connect(key, "key-pressed", G_CALLBACK(on_window_key_pressed), app);
    gtk_widget_add_controller(GTK_WIDGET(app->window), key);

    GtkEventController *motion = gtk_event_controller_motion_new();
    gtk_event_controller_set_propagation_phase(motion, GTK_PHASE_CAPTURE);
    g_signal_connect(motion, "motion", G_CALLBACK(on_window_motion), app);
    gtk_widget_add_controller(GTK_WIDGET(app->window), motion);

    g_signal_connect(app->window, "notify::fullscreened",
                     G_CALLBACK(on_window_fullscreened), app);
    g_signal_connect(app->window, "map", G_CALLBACK(on_window_map), app);
    g_signal_connect(app->window, "destroy", G_CALLBACK(on_window_destroy), app);

    /* Check GitHub as soon as the app starts (independently of login), and
       refresh the check periodically while the client stays open. */
    app_check_updates(app);
    app->update_timer = g_timeout_add_seconds(6 * 60 * 60,
                                              update_check_periodic_cb, app);
}
