#include "app.h"

typedef struct {
    App *app;
    gint slot_id;
} SlotActionCtx;

static Slot *
find_slot(App *app, gint id)
{
    if (!app->slots) return NULL;
    for (guint i = 0; i < app->slots->len; i++) {
        Slot *s = g_array_index(app->slots, Slot *, i);
        if (s->id == id) return s;
    }
    return NULL;
}

static void
on_add_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    editor_open(user_data, NULL);
}

static void
on_edit_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    SlotActionCtx *ctx = user_data;
    Slot *slot = find_slot(ctx->app, ctx->slot_id);
    if (slot) editor_open(ctx->app, slot);
}

/* ---- delete confirmation ---- */

typedef struct {
    App *app;
    gint slot_id;
    GDateTime *start;
    GDateTime *end;
    gchar *materia;
    gchar *argomento;
} DeleteCtx;

static void
delete_ctx_free(DeleteCtx *ctx)
{
    if (!ctx) return;
    if (ctx->start) g_date_time_unref(ctx->start);
    if (ctx->end) g_date_time_unref(ctx->end);
    g_free(ctx->materia);
    g_free(ctx->argomento);
    g_free(ctx);
}

static void
delete_confirmed(GObject *source, GAsyncResult *result, gpointer user_data)
{
    DeleteCtx *ctx = user_data;
    GError *error = NULL;
    gint choice = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(source), result, &error);
    g_clear_error(&error);
    if (choice == 1) {
        app_perform_update(ctx->app, ctx->slot_id, ctx->start, ctx->end,
                           ctx->materia, ctx->argomento, TRUE);
    }
    delete_ctx_free(ctx);
}

static void
on_delete_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    SlotActionCtx *actx = user_data;
    App *app = actx->app;
    Slot *slot = find_slot(app, actx->slot_id);
    if (!slot) return;

    gchar *range_start = slot_format_datetime_it(slot->start);
    gchar *range_end = slot_format_datetime_it(slot->end);
    gchar *detail = g_strdup_printf("%s — %s – %s",
                                    slot->materia && slot->materia[0] ? slot->materia : "slot",
                                    range_start, range_end);
    g_free(range_start);
    g_free(range_end);

    GtkAlertDialog *dialog = gtk_alert_dialog_new("Eliminare questa riga?");
    gtk_alert_dialog_set_detail(dialog, detail);
    const gchar *buttons[] = {"Annulla", "Elimina", NULL};
    gtk_alert_dialog_set_buttons(dialog, buttons);
    gtk_alert_dialog_set_cancel_button(dialog, 0);
    gtk_alert_dialog_set_default_button(dialog, 0);

    DeleteCtx *ctx = g_new0(DeleteCtx, 1);
    ctx->app = app;
    ctx->slot_id = slot->id;
    ctx->start = g_date_time_ref(slot->start);
    ctx->end = g_date_time_ref(slot->end);
    ctx->materia = g_strdup(slot->materia);
    ctx->argomento = g_strdup(slot->argomento);

    gtk_alert_dialog_choose(dialog, GTK_WINDOW(app->window), NULL, delete_confirmed, ctx);
    g_object_unref(dialog);
    g_free(detail);
}

/* ---- list ---- */

/* Fixed column widths shared by the header row and every data row, so
   columns line up exactly. Materia/Argomento share the leftover space. */
#define COL_START_W 136
#define COL_END_W 204
#define COL_MATERIA_W 150
#define COL_TOPIC_W 250
#define COL_ACTIONS_W 176

static GtkWidget *
column_label(const gchar *text, gint width, gboolean expand, const gchar *tooltip)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_widget_set_valign(label, GTK_ALIGN_CENTER);
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    gtk_widget_set_size_request(label, width, -1);
    gtk_widget_set_hexpand(label, expand);
    if (tooltip && tooltip[0] != '\0')
        gtk_widget_set_tooltip_text(label, tooltip);
    return label;
}

static GtkWidget *
header_row(void)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_start(box, 6);
    gtk_widget_set_margin_end(box, 6);
    gtk_widget_set_margin_bottom(box, 2);
    struct { const gchar *title; gint width; gboolean expand; } cols[] = {
        {"Inizio", COL_START_W, FALSE},
        {"Fine", COL_END_W, FALSE},
        {"Materia", COL_MATERIA_W, TRUE},
        {"Argomento", COL_TOPIC_W, TRUE},
        {"Azioni", COL_ACTIONS_W, FALSE},
    };
    for (guint i = 0; i < G_N_ELEMENTS(cols); i++) {
        GtkWidget *label = column_label(cols[i].title, cols[i].width, cols[i].expand, NULL);
        gtk_widget_add_css_class(label, "section-label");
        gtk_box_append(GTK_BOX(box), label);
    }
    return box;
}

void
app_edit_rebuild(App *app)
{
    if (!app || !app->edit_list) return;
    app_clear_listbox(GTK_LIST_BOX(app->edit_list));

    GDateTime *now = g_date_time_new_now_local();
    gboolean show_past = app->edit_show_past &&
        gtk_check_button_get_active(GTK_CHECK_BUTTON(app->edit_show_past));
    const gchar *search = app->edit_search
        ? gtk_editable_get_text(GTK_EDITABLE(app->edit_search)) : "";
    GPtrArray *visible = app->slots
        ? slots_for_edit(app->slots, show_past, search, now)
        : g_ptr_array_new();

    if (app->edit_count_label) {
        gchar *text = g_strdup_printf("%u slot da mostrare", visible->len);
        gtk_label_set_text(GTK_LABEL(app->edit_count_label), text);
        g_free(text);
    }
    if (app->edit_empty_label) {
        gboolean no_slots = !app->slots || app->slots->len == 0;
        if (no_slots)
            gtk_label_set_text(GTK_LABEL(app->edit_empty_label),
                               "Non ci sono ancora slot in programma.");
        else
            gtk_label_set_text(GTK_LABEL(app->edit_empty_label),
                               "Nessuno slot corrisponde ai filtri correnti.");
        gtk_widget_set_visible(app->edit_empty_label, visible->len == 0);
    }

    for (guint i = 0; i < visible->len; i++) {
        Slot *slot = g_ptr_array_index(visible, i);

        GtkWidget *row_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        gtk_widget_set_margin_start(row_box, 6);
        gtk_widget_set_margin_end(row_box, 6);
        gtk_widget_set_margin_top(row_box, 5);
        gtk_widget_set_margin_bottom(row_box, 5);
        if (slot_is_current(slot, now))
            gtk_widget_add_css_class(row_box, "slot-current");
        if (slot_is_past(slot, now))
            gtk_widget_add_css_class(row_box, "slot-past");

        gchar *start_text = slot_format_datetime_it(slot->start);
        gchar *end_text = slot_format_datetime_it(slot->end);
        gchar *duration = slot_format_duration_label(slot);
        gchar *end_full = g_strdup_printf("%s (%s)", end_text, duration);

        gtk_box_append(GTK_BOX(row_box),
                       column_label(start_text, COL_START_W, FALSE, NULL));
        gtk_box_append(GTK_BOX(row_box),
                       column_label(end_full, COL_END_W, FALSE, NULL));
        gtk_box_append(GTK_BOX(row_box),
                       column_label(slot->materia && slot->materia[0] ? slot->materia : "—",
                                    COL_MATERIA_W, TRUE, slot->materia));
        gtk_box_append(GTK_BOX(row_box),
                       column_label(slot->argomento && slot->argomento[0] ? slot->argomento : "—",
                                    COL_TOPIC_W, TRUE, slot->argomento));

        GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_widget_set_size_request(actions, COL_ACTIONS_W, -1);
        gtk_widget_set_valign(actions, GTK_ALIGN_CENTER);
        GtkWidget *edit_button = gtk_button_new_with_label("Modifica");
        GtkWidget *delete_button = gtk_button_new_with_label("Elimina");
        gtk_widget_add_css_class(delete_button, "destructive-action");

        SlotActionCtx *ctx = g_new0(SlotActionCtx, 1);
        ctx->app = app;
        ctx->slot_id = slot->id;
        g_signal_connect(edit_button, "clicked", G_CALLBACK(on_edit_clicked), ctx);
        g_signal_connect(delete_button, "clicked", G_CALLBACK(on_delete_clicked), ctx);

        gtk_widget_set_valign(edit_button, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(delete_button, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(actions), edit_button);
        gtk_box_append(GTK_BOX(actions), delete_button);
        gtk_box_append(GTK_BOX(row_box), actions);

        GtkWidget *row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), row_box);
        /* Owns ctx; freed when the row is destroyed on rebuild. */
        g_object_set_data_full(G_OBJECT(row), "slot-action-ctx", ctx, g_free);
        gtk_list_box_append(GTK_LIST_BOX(app->edit_list), row);

        g_free(start_text);
        g_free(end_text);
        g_free(duration);
        g_free(end_full);
    }

    g_ptr_array_free(visible, TRUE);
    g_date_time_unref(now);
}

static void
on_search_changed(GtkSearchEntry *entry, gpointer user_data)
{
    (void) entry;
    app_edit_rebuild(user_data);
}

static void
on_show_past_toggled(GtkCheckButton *button, gpointer user_data)
{
    (void) button;
    App *app = user_data;
    app->cfg.show_past = gtk_check_button_get_active(GTK_CHECK_BUTTON(app->edit_show_past));
    config_save(&app->cfg);
    app_edit_rebuild(app);
}

GtkWidget *
edit_view_build(App *app)
{
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(page, 16);
    gtk_widget_set_margin_end(page, 16);
    gtk_widget_set_margin_top(page, 8);
    gtk_widget_set_margin_bottom(page, 8);

    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);

    GtkWidget *add_button = gtk_button_new_with_label("+ Nuova riga");
    gtk_widget_add_css_class(add_button, "suggested-action");
    g_signal_connect(add_button, "clicked", G_CALLBACK(on_add_clicked), app);
    gtk_box_append(GTK_BOX(toolbar), add_button);

    app->edit_show_past = gtk_check_button_new_with_label("Mostra terminati");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(app->edit_show_past), app->cfg.show_past);
    g_signal_connect(app->edit_show_past, "toggled", G_CALLBACK(on_show_past_toggled), app);
    gtk_box_append(GTK_BOX(toolbar), app->edit_show_past);

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(toolbar), spacer);

    app->edit_search = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(app->edit_search),
                                          "Cerca materia o argomento…");
    gtk_widget_set_size_request(app->edit_search, 240, -1);
    g_signal_connect(app->edit_search, "search-changed", G_CALLBACK(on_search_changed), app);
    gtk_box_append(GTK_BOX(toolbar), app->edit_search);

    gtk_box_append(GTK_BOX(page), toolbar);

    GtkWidget *status_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    app->edit_count_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->edit_count_label), 0.0);
    gtk_widget_add_css_class(app->edit_count_label, "dim-label");
    gtk_box_append(GTK_BOX(status_row), app->edit_count_label);

    app->save_status_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->save_status_label), 0.0);
    gtk_box_append(GTK_BOX(status_row), app->save_status_label);
    gtk_box_append(GTK_BOX(page), status_row);

    gtk_box_append(GTK_BOX(page), header_row());

    GtkWidget *scrolled = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scrolled, TRUE);
    app->edit_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(app->edit_list), GTK_SELECTION_NONE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), app->edit_list);

    app->edit_empty_label = gtk_label_new("");
    gtk_widget_add_css_class(app->edit_empty_label, "dim-label");
    gtk_widget_set_halign(app->edit_empty_label, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(app->edit_empty_label, GTK_ALIGN_CENTER);
    gtk_widget_set_can_target(app->edit_empty_label, FALSE);
    gtk_widget_set_visible(app->edit_empty_label, FALSE);

    GtkWidget *overlay = gtk_overlay_new();
    gtk_widget_set_vexpand(overlay, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), scrolled);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), app->edit_empty_label);
    gtk_overlay_set_measure_overlay(GTK_OVERLAY(overlay), app->edit_empty_label, TRUE);
    gtk_box_append(GTK_BOX(page), overlay);

    return page;
}
