#include "app.h"

#include <string.h>

static GDateTime *
today_midnight(void)
{
    GDateTime *now = g_date_time_new_now_local();
    GDateTime *midnight = g_date_time_new_local(g_date_time_get_year(now),
                                                g_date_time_get_month(now),
                                                g_date_time_get_day_of_month(now),
                                                0, 0, 0);
    g_date_time_unref(now);
    return midnight;
}

static gboolean
is_today(App *app)
{
    if (!app->selected_day) return FALSE;
    GDateTime *now = g_date_time_new_now_local();
    gboolean same = g_date_time_get_year(app->selected_day) == g_date_time_get_year(now) &&
                    g_date_time_get_month(app->selected_day) == g_date_time_get_month(now) &&
                    g_date_time_get_day_of_month(app->selected_day) ==
                    g_date_time_get_day_of_month(now);
    g_date_time_unref(now);
    return same;
}

static void
update_show_past_sensitivity(App *app)
{
    if (!app->day_show_past) return;
    gboolean today = is_today(app);
    gtk_widget_set_sensitive(app->day_show_past, today);
    gtk_widget_set_visible(app->day_show_past, today);
}

static gchar *
remaining_text(Slot *slot, GDateTime *now)
{
    if (slot_is_current(slot, now)) {
        gint64 seconds = (gint64) (g_date_time_difference(slot->end, now) / 1000000);
        gchar *left = slot_format_countdown(seconds);
        gchar *text = g_strdup_printf("Ancora %s", left);
        g_free(left);
        return text;
    }
    gchar *duration = slot_format_duration_label(slot);
    gchar *text = g_strdup_printf("Durata: %s", duration);
    g_free(duration);
    return text;
}

static gchar *
compute_signature(App *app, GPtrArray *day_slots, GDateTime *now)
{
    GString *sig = g_string_new(NULL);
    Slot *current = app->slots ? slots_current(app->slots, now) : NULL;
    g_string_append_printf(sig, "cur=%d;", current ? current->id : 0);
    for (guint i = 0; i < day_slots->len; i++) {
        Slot *s = g_ptr_array_index(day_slots, i);
        g_string_append_printf(sig, "%d,", s->id);
    }
    return g_string_free(sig, FALSE);
}

void
app_day_rebuild(App *app)
{
    if (!app || !app->day_list) return;
    if (!app->selected_day)
        app->selected_day = today_midnight();

    app_clear_listbox(GTK_LIST_BOX(app->day_list));

    GDateTime *now = g_date_time_new_now_local();
    gboolean show_past = app->day_show_past &&
        gtk_check_button_get_active(GTK_CHECK_BUTTON(app->day_show_past));
    GPtrArray *day_slots = app->slots
        ? slots_for_day(app->slots, app->selected_day, show_past, now)
        : g_ptr_array_new();

    g_free(app->day_signature);
    app->day_signature = compute_signature(app, day_slots, now);

    if (app->day_heading) {
        gchar *heading = slot_format_day_heading(app->selected_day);
        gtk_label_set_text(GTK_LABEL(app->day_heading), heading);
        g_free(heading);
    }
    if (app->day_empty)
        gtk_widget_set_visible(app->day_empty, day_slots->len == 0);

    for (guint i = 0; i < day_slots->len; i++) {
        Slot *slot = g_ptr_array_index(day_slots, i);

        GtkWidget *card = app_make_card();
        if (slot_is_current(slot, now))
            gtk_widget_add_css_class(card, "slot-current");
        if (slot_is_pausa(slot))
            gtk_widget_add_css_class(card, "slot-pausa");
        if (slot_is_past(slot, now))
            gtk_widget_add_css_class(card, "slot-past");

        GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        gtk_box_append(GTK_BOX(card), top);

        GtkWidget *subject = gtk_label_new(slot->materia ? slot->materia : "");
        gtk_label_set_xalign(GTK_LABEL(subject), 0.0);
        gtk_widget_add_css_class(subject, "subject-label");
        gtk_box_append(GTK_BOX(top), subject);

        GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_set_hexpand(spacer, TRUE);
        gtk_box_append(GTK_BOX(top), spacer);

        GtkWidget *remaining = gtk_label_new("");
        gchar *rtext = remaining_text(slot, now);
        gtk_label_set_text(GTK_LABEL(remaining), rtext);
        g_free(rtext);
        gtk_box_append(GTK_BOX(top), remaining);

        if (slot->argomento && slot->argomento[0] != '\0') {
            GtkWidget *topic = gtk_label_new(slot->argomento);
            gtk_label_set_xalign(GTK_LABEL(topic), 0.0);
            gtk_label_set_wrap(GTK_LABEL(topic), TRUE);
            gtk_box_append(GTK_BOX(card), topic);
        }

        GtkWidget *range = gtk_label_new("");
        gchar *range_text = slot_format_time_range(slot);
        gtk_label_set_text(GTK_LABEL(range), range_text);
        g_free(range_text);
        gtk_widget_add_css_class(range, "dim-label");
        gtk_box_append(GTK_BOX(card), range);

        GtkWidget *row = gtk_list_box_row_new();
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), card);
        g_object_set_data(G_OBJECT(row), "remaining-label", remaining);
        g_object_set_data(G_OBJECT(row), "slot-id", GINT_TO_POINTER(slot->id));
        gtk_list_box_append(GTK_LIST_BOX(app->day_list), row);
    }

    g_ptr_array_free(day_slots, TRUE);
    g_date_time_unref(now);
    update_show_past_sensitivity(app);
}

void
app_day_tick(App *app)
{
    if (!app || !app->day_list || !app->selected_day) return;
    GDateTime *now = g_date_time_new_now_local();

    /* Update the live countdown labels in place. */
    GtkWidget *child = gtk_widget_get_first_child(app->day_list);
    while (child) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        GtkWidget *label = g_object_get_data(G_OBJECT(child), "remaining-label");
        gint slot_id = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), "slot-id"));
        if (label && app->slots) {
            for (guint i = 0; i < app->slots->len; i++) {
                Slot *s = g_array_index(app->slots, Slot *, i);
                if (s->id == slot_id) {
                    gchar *text = remaining_text(s, now);
                    gtk_label_set_text(GTK_LABEL(label), text);
                    g_free(text);
                    break;
                }
            }
        }
        child = next;
    }

    /* Rebuild only when membership or the current slot changes. */
    gboolean show_past = app->day_show_past &&
        gtk_check_button_get_active(GTK_CHECK_BUTTON(app->day_show_past));
    GPtrArray *day_slots = app->slots
        ? slots_for_day(app->slots, app->selected_day, show_past, now)
        : g_ptr_array_new();
    gchar *sig = compute_signature(app, day_slots, now);
    gboolean changed = !app->day_signature || strcmp(sig, app->day_signature) != 0;
    g_free(sig);
    g_ptr_array_free(day_slots, TRUE);
    g_date_time_unref(now);

    if (changed)
        app_day_rebuild(app);
}

static void
move_day(App *app, gint days)
{
    if (!app->selected_day) app->selected_day = today_midnight();
    GDateTime *next_day = g_date_time_add_days(app->selected_day, days);
    g_date_time_unref(app->selected_day);
    app->selected_day = next_day;
    app_day_rebuild(app);
}

static void
on_prev_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    move_day(user_data, -1);
}

static void
on_next_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    move_day(user_data, 1);
}

static void
on_today_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    App *app = user_data;
    if (app->selected_day) g_date_time_unref(app->selected_day);
    app->selected_day = today_midnight();
    app_day_rebuild(app);
}

static void
on_show_past_toggled(GtkCheckButton *button, gpointer user_data)
{
    (void) button;
    App *app = user_data;
    app->cfg.show_past = gtk_check_button_get_active(GTK_CHECK_BUTTON(app->day_show_past));
    config_save(&app->cfg);
    app_day_rebuild(app);
}

GtkWidget *
day_view_build(App *app)
{
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(page, 16);
    gtk_widget_set_margin_end(page, 16);
    gtk_widget_set_margin_top(page, 8);
    gtk_widget_set_margin_bottom(page, 8);

    GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);

    app->day_prev_button = gtk_button_new_from_icon_name("go-previous-symbolic");
    gtk_widget_set_tooltip_text(app->day_prev_button, "Giorno precedente");
    g_signal_connect(app->day_prev_button, "clicked", G_CALLBACK(on_prev_clicked), app);
    gtk_box_append(GTK_BOX(toolbar), app->day_prev_button);

    GtkWidget *today_button = gtk_button_new_with_label("Oggi");
    g_signal_connect(today_button, "clicked", G_CALLBACK(on_today_clicked), app);
    gtk_box_append(GTK_BOX(toolbar), today_button);

    app->day_next_button = gtk_button_new_from_icon_name("go-next-symbolic");
    gtk_widget_set_tooltip_text(app->day_next_button, "Giorno successivo");
    g_signal_connect(app->day_next_button, "clicked", G_CALLBACK(on_next_clicked), app);
    gtk_box_append(GTK_BOX(toolbar), app->day_next_button);

    app->day_show_past = gtk_check_button_new_with_label("Mostra terminati");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(app->day_show_past), app->cfg.show_past);
    g_signal_connect(app->day_show_past, "toggled", G_CALLBACK(on_show_past_toggled), app);
    gtk_box_append(GTK_BOX(toolbar), app->day_show_past);

    gtk_box_append(GTK_BOX(page), toolbar);

    app->day_heading = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->day_heading), 0.0);
    gtk_widget_add_css_class(app->day_heading, "title-2");
    gtk_box_append(GTK_BOX(page), app->day_heading);

    GtkWidget *scrolled = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(scrolled, TRUE);

    app->day_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(app->day_list), GTK_SELECTION_NONE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), app->day_list);

    app->day_empty = gtk_label_new("Nessuno slot da visualizzare per questo giorno");
    gtk_widget_add_css_class(app->day_empty, "dim-label");
    gtk_widget_set_halign(app->day_empty, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(app->day_empty, GTK_ALIGN_CENTER);
    gtk_widget_set_can_target(app->day_empty, FALSE);
    gtk_widget_set_visible(app->day_empty, FALSE);

    GtkWidget *overlay = gtk_overlay_new();
    gtk_widget_set_vexpand(overlay, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), scrolled);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), app->day_empty);
    gtk_overlay_set_measure_overlay(GTK_OVERLAY(overlay), app->day_empty, TRUE);
    gtk_box_append(GTK_BOX(page), overlay);

    app->selected_day = today_midnight();
    return page;
}
