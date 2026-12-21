#include "app.h"

static GtkWidget *
make_now_card(App *app, const gchar *title, GtkWidget **subject, GtkWidget **topic,
              GtkWidget **range, GtkWidget **remaining)
{
    (void) app;
    GtkWidget *box = app_make_card();
    gtk_widget_set_margin_top(box, 8);
    gtk_widget_set_margin_bottom(box, 8);

    GtkWidget *label = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_widget_add_css_class(label, "section-label");
    gtk_widget_add_css_class(label, "dim-label");
    gtk_box_append(GTK_BOX(box), label);

    *subject = gtk_label_new("—");
    gtk_label_set_xalign(GTK_LABEL(*subject), 0.0);
    gtk_widget_add_css_class(*subject, "now-subject-label");
    gtk_box_append(GTK_BOX(box), *subject);

    *topic = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(*topic), 0.0);
    gtk_label_set_wrap(GTK_LABEL(*topic), TRUE);
    gtk_box_append(GTK_BOX(box), *topic);

    *range = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(*range), 0.0);
    gtk_box_append(GTK_BOX(box), *range);

    if (remaining) {
        *remaining = gtk_label_new("");
        gtk_label_set_xalign(GTK_LABEL(*remaining), 0.0);
        gtk_box_append(GTK_BOX(box), *remaining);
    }
    return box;
}

static void
fill_card(Slot *slot, GtkWidget *subject, GtkWidget *topic, GtkWidget *range,
          GtkWidget *remaining, GDateTime *now, gboolean show_remaining)
{
    if (!subject) return;
    if (!slot) {
        gtk_label_set_text(GTK_LABEL(subject), "—");
        if (topic) { gtk_label_set_text(GTK_LABEL(topic), ""); gtk_widget_set_visible(topic, FALSE); }
        if (range) { gtk_label_set_text(GTK_LABEL(range), ""); gtk_widget_set_visible(range, FALSE); }
        if (remaining) { gtk_label_set_text(GTK_LABEL(remaining), ""); gtk_widget_set_visible(remaining, FALSE); }
        return;
    }
    gtk_label_set_text(GTK_LABEL(subject), slot->materia ? slot->materia : "");
    if (topic) {
        gboolean has_topic = slot->argomento && slot->argomento[0] != '\0';
        gtk_label_set_text(GTK_LABEL(topic), has_topic ? slot->argomento : "");
        gtk_widget_set_visible(topic, has_topic);
    }
    if (range) {
        gchar *text = slot_format_time_range(slot);
        gtk_label_set_text(GTK_LABEL(range), text);
        gtk_widget_set_visible(range, TRUE);
        g_free(text);
    }
    if (remaining) gtk_widget_set_visible(remaining, TRUE);
    if (remaining) {
        if (show_remaining) {
            gint64 seconds = (gint64) (g_date_time_difference(slot->end, now) / 1000000);
            gchar *left = slot_format_countdown(seconds);
            gchar *text = g_strdup_printf("Tempo rimanente: %s", left);
            gtk_label_set_text(GTK_LABEL(remaining), text);
            g_free(text);
            g_free(left);
        } else {
            gchar *duration = slot_format_duration_label(slot);
            gchar *text = g_strdup_printf("Durata: %s", duration);
            gtk_label_set_text(GTK_LABEL(remaining), text);
            g_free(text);
            g_free(duration);
        }
    }
}

GtkWidget *
now_view_build(App *app)
{
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(page, 24);
    gtk_widget_set_margin_end(page, 24);
    gtk_widget_set_margin_top(page, 16);
    gtk_widget_set_margin_bottom(page, 16);

    GtkWidget *current = make_now_card(app, "SLOT ATTUALE",
                                       &app->now_cur_subject, &app->now_cur_topic,
                                       &app->now_cur_range, &app->now_cur_remaining);
    gtk_widget_add_css_class(current, "slot-current");
    gtk_box_append(GTK_BOX(page), current);

    GtkWidget *next = make_now_card(app, "SLOT SUCCESSIVO",
                                    &app->now_next_subject, &app->now_next_topic,
                                    &app->now_next_range, NULL);
    gtk_box_append(GTK_BOX(page), next);

    GtkWidget *after = make_now_card(app, "DOPO…",
                                     &app->now_after_subject, &app->now_after_topic,
                                     &app->now_after_range, NULL);
    app->now_after_box = after;
    gtk_box_append(GTK_BOX(page), after);

    return page;
}

void
app_now_refresh(App *app)
{
    if (!app || !app->now_cur_subject) return;
    GDateTime *now = g_date_time_new_now_local();

    Slot *current = app->slots ? slots_current(app->slots, now) : NULL;
    Slot *next = app->slots ? slots_next(app->slots, now) : NULL;
    Slot *after = next ? slots_next_after(app->slots, next) : NULL;

    fill_card(current, app->now_cur_subject, app->now_cur_topic,
              app->now_cur_range, app->now_cur_remaining, now, TRUE);
    fill_card(next, app->now_next_subject, app->now_next_topic,
              app->now_next_range, NULL, now, FALSE);
    fill_card(after, app->now_after_subject, app->now_after_topic,
              app->now_after_range, NULL, now, FALSE);

    /* Empty states with the same wording as attuale.html */
    if (!current && app->now_cur_subject)
        gtk_label_set_text(GTK_LABEL(app->now_cur_subject), "Nessuno slot in corso");
    if (!next && app->now_next_subject)
        gtk_label_set_text(GTK_LABEL(app->now_next_subject), "Nessuno slot successivo");
    if (app->now_after_box)
        gtk_widget_set_visible(app->now_after_box, after != NULL);

    g_date_time_unref(now);
}
