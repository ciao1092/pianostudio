#pragma once

#include <gtk/gtk.h>

#include "api_client.h"
#include "config.h"
#include "slots.h"

G_BEGIN_DECLS

/**
 * Whole application state. Pointers in here are owned by the widget tree
 * (except api/cfg/slots/selected_day, managed explicitly). The App itself
 * lives for the life of the process.
 */
typedef struct {
    GtkApplication *app;
    GtkWidget *window;
    ApiClient api;
    Config cfg;
    GArray *slots; /* Slot*, sorted by start then id */
    gboolean busy;
    gboolean slots_inflight;
    gboolean logged_in;
    gboolean timers_started;
    gint seconds_since_refresh;
    gpointer chime_state; /* internal (chime.c) */

    gchar *user_name;
    gchar *full_name;
    gchar *user_picture;
    gboolean user_local;
    gboolean user_picture_requested;

    GtkWidget *stack; /* "login" / "main" pages */
    GtkWidget *header_bar;
    GtkWidget *main_inner_stack; /* "normal" / "fullscreen" inside main page */

    /* Automatic GitHub update check */
    guint update_timer;
    gboolean update_check_inflight;
    gboolean update_available;
    gboolean update_dismissed;
    gchar *update_url;
    gchar *update_latest_version;
    GtkWidget *update_bar;
    GtkWidget *update_label;

    /* Fullscreen dashboard (shown when the window is fullscreen) */
    GtkCssProvider *fs_css_provider;
    gdouble fs_ui_scale;
    gdouble fs_progress_fraction;
    gboolean fs_current_is_pausa;
    gint cursor_timer;
    gboolean cursor_hidden;
    GtkWidget *fs_root;
    GtkWidget *fs_date_label;
    GtkWidget *fs_clock_label;
    GtkWidget *fs_user_label;
    GtkWidget *fs_banner;
    GtkWidget *fs_banner_label;
    GtkWidget *fs_content;
    GtkWidget *fs_cur_card;
    GtkWidget *fs_cur_subject;
    GtkWidget *fs_cur_topic;
    GtkWidget *fs_cur_range;
    GtkWidget *fs_cur_remaining_row;
    GtkWidget *fs_cur_remaining_value;
    GtkWidget *fs_cur_progress;
    GtkWidget *fs_next_card;
    GtkWidget *fs_next_subject;
    GtkWidget *fs_next_topic;
    GtkWidget *fs_next_range;
    GtkWidget *fs_after_card;
    GtkWidget *fs_after_subject;
    GtkWidget *fs_after_topic;
    GtkWidget *fs_after_range;
    GtkWidget *fs_status_label;
    GtkWidget *fs_spinner;
    GtkWidget *fs_hint_label;

    /* login page */
    GtkWidget *login_base_url;
    GtkWidget *login_username;
    GtkWidget *login_password;
    GtkWidget *login_remember;
    GtkWidget *login_error;
    GtkWidget *login_button;
    GtkWidget *login_spinner;
    GtkWidget *login_expander;
    GtkWidget *login_code_entry;  /* one-time code shown after Nextcloud login */
    GtkWidget *login_code_button;

    /* main page chrome */
    GtkWidget *user_label;
    GtkWidget *user_avatar;         /* avatar box (picture or initial) */
    GtkWidget *user_avatar_image;   /* GtkImage with the profile picture, or NULL */
    GtkWidget *user_avatar_initial; /* GtkLabel with the initial, or NULL */
    GtkWidget *clock_label;
    GtkWidget *refresh_button;
    GtkWidget *banner;
    GtkWidget *banner_label;
    GtkWidget *save_status_label;
    GtkWidget *notebook;

    /* "Oggi" (day) page */
    GtkWidget *day_list;
    GtkWidget *day_heading;
    GtkWidget *day_empty;
    GtkWidget *day_show_past;
    GtkWidget *day_prev_button;
    GtkWidget *day_next_button;
    GDateTime *selected_day; /* midnight, local */
    gchar *day_signature;

    /* "Adesso" (now) page */
    GtkWidget *now_cur_subject;
    GtkWidget *now_cur_topic;
    GtkWidget *now_cur_range;
    GtkWidget *now_cur_remaining;
    GtkWidget *now_next_subject;
    GtkWidget *now_next_topic;
    GtkWidget *now_next_range;
    GtkWidget *now_after_box;
    GtkWidget *now_after_subject;
    GtkWidget *now_after_topic;
    GtkWidget *now_after_range;

    /* "Modifica" (edit) page */
    GtkWidget *edit_list;
    GtkWidget *edit_search;
    GtkWidget *edit_show_past;
    GtkWidget *edit_empty_label;
    GtkWidget *edit_count_label;
} App;

/* Construction (app.c + view builders) */
void app_build_ui(App *app);
GtkWidget *login_view_build(App *app);
GtkWidget *day_view_build(App *app);
GtkWidget *now_view_build(App *app);
GtkWidget *fullscreen_view_build(App *app);
GtkWidget *edit_view_build(App *app);

/* Session flow */
void app_try_restore(App *app);
void app_start_login(App *app);
void app_start_login_silent(App *app);
void app_start_login_with_code(App *app);
void app_logout(App *app);
void app_enter_main(App *app);
void app_show_login(App *app, const gchar *error_message);
void app_handle_session_expired(App *app);

/* Data */
void app_refresh_slots(App *app);
void app_perform_update(App *app, gint id, GDateTime *start, GDateTime *end,
                        const gchar *materia, const gchar *argomento, gboolean deleted);
void app_rebuild_all_lists(App *app);
void app_set_banner(App *app, const gchar *message);
void app_set_save_status(App *app, const gchar *message);
void app_set_busy(App *app, gboolean busy);

/* View refresh (implemented in the respective view files) */
void app_day_rebuild(App *app);
void app_day_tick(App *app);
void app_now_refresh(App *app);
void app_edit_rebuild(App *app);

/* Fullscreen "Adesso" dashboard (fullscreen_view.c) */
void app_fullscreen_init_css(App *app);
void app_fullscreen_scale_update(App *app, gboolean force);
void app_fullscreen_clock_refresh(App *app);
void app_fullscreen_refresh(App *app);
void app_fullscreen_set_refreshing(App *app, gboolean refreshing);
void app_fullscreen_set_updated(App *app);

/* Update check (GitHub releases) */
void app_check_updates(App *app);

/* Helpers */
void app_clear_listbox(GtkListBox *list);
void app_open_in_browser(App *app, const gchar *url);
GtkWidget *app_make_card(void);

/* Editor dialog (editor.c): editing==NULL creates a new slot. */
void editor_open(App *app, Slot *editing);

G_END_DECLS
