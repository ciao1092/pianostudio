#include "app.h"

#include <limits.h>
#include <string.h>

typedef struct Editor Editor;

typedef struct {
    Editor *editor;
    gboolean is_start;
    GtkWidget *date_entry;
    GtkWidget *time_entry;
    GtkWidget *calendar;         /* valid while calendar_window is open */
    GtkWidget *calendar_window;  /* transient popup window, or NULL */
} DateField;

struct Editor {
    App *app;
    GtkWidget *window;
    gint editing_id; /* -1 = new slot */
    GtkWidget *materia;
    GtkWidget *argomento;
    GtkWidget *start_date;
    GtkWidget *start_time;
    GtkWidget *end_date;
    GtkWidget *end_time;
    GtkWidget *materia_error;
    GtkWidget *start_error;
    GtkWidget *end_error;
    GtkWidget *warning;
    GtkWidget *duration_label;
    DateField *fields[2];
    gint preset_minutes; /* 0 = none */
    gboolean applying;
};

static void refresh_derived(Editor *ed);

static void
editor_free(Editor *ed)
{
    if (!ed) return;
    for (int i = 0; i < 2; i++) {
        DateField *field = ed->fields[i];
        if (field && field->calendar_window)
            gtk_window_destroy(GTK_WINDOW(field->calendar_window));
        g_free(field);
    }
    g_free(ed);
}

static void
set_error(GtkWidget *label, const gchar *message)
{
    if (!label) return;
    if (message && message[0] != '\0') {
        gtk_label_set_text(GTK_LABEL(label), message);
        gtk_widget_set_visible(label, TRUE);
    } else {
        gtk_widget_set_visible(label, FALSE);
    }
}

static gchar *
format_minutes(gint64 minutes)
{
    if (minutes < 0) minutes = 0;
    if (minutes < 60) return g_strdup_printf("%" G_GINT64_FORMAT " min", minutes);
    gint64 h = minutes / 60, rest = minutes % 60;
    if (rest == 0) return g_strdup_printf("%" G_GINT64_FORMAT " h", h);
    return g_strdup_printf("%" G_GINT64_FORMAT " h %" G_GINT64_FORMAT " min", h, rest);
}

static void
set_datetime_entries(Editor *ed, GtkWidget *date_entry, GtkWidget *time_entry, GDateTime *dt)
{
    gchar *date = g_date_time_format(dt, "%Y-%m-%d");
    gchar *time = g_date_time_format(dt, "%H:%M");
    ed->applying = TRUE;
    gtk_editable_set_text(GTK_EDITABLE(date_entry), date);
    gtk_editable_set_text(GTK_EDITABLE(time_entry), time);
    ed->applying = FALSE;
    g_free(date);
    g_free(time);
}

static GDateTime *
parse_entry(GtkWidget *date_entry, GtkWidget *time_entry)
{
    GDateTime *dt = NULL;
    slot_parse_fields(gtk_editable_get_text(GTK_EDITABLE(date_entry)),
                      gtk_editable_get_text(GTK_EDITABLE(time_entry)), &dt);
    return dt;
}

static GDateTime *
entry_start(Editor *ed) { return parse_entry(ed->start_date, ed->start_time); }
static GDateTime *
entry_end(Editor *ed) { return parse_entry(ed->end_date, ed->end_time); }

static void
apply_preset_to_end(Editor *ed)
{
    if (ed->preset_minutes <= 0) return;
    GDateTime *start = entry_start(ed);
    if (!start) return;
    GDateTime *end = g_date_time_add_minutes(start, ed->preset_minutes);
    set_datetime_entries(ed, ed->end_date, ed->end_time, end);
    g_date_time_unref(end);
    g_date_time_unref(start);
}

static void
refresh_derived(Editor *ed)
{
    GDateTime *start = entry_start(ed);
    GDateTime *end = entry_end(ed);

    if (ed->duration_label) {
        if (start && end && g_date_time_compare(end, start) > 0) {
            gint64 minutes = (gint64) (g_date_time_difference(end, start) / G_TIME_SPAN_MINUTE);
            gchar *dur = format_minutes(minutes);
            gchar *text = g_strdup_printf("Durata attuale: %s", dur);
            gtk_label_set_text(GTK_LABEL(ed->duration_label), text);
            g_free(text);
            g_free(dur);
        } else {
            gtk_label_set_text(GTK_LABEL(ed->duration_label), "");
        }
    }

    if (ed->warning) {
        Slot *overlap = NULL;
        if (start && end && g_date_time_compare(end, start) > 0)
            overlap = ed->app->slots ? slots_find_overlap(
                ed->app->slots, start, end,
                ed->editing_id == -1 ? INT_MIN : ed->editing_id) : NULL;
        if (overlap) {
            gchar *s = slot_format_datetime_it(overlap->start);
            gchar *e = slot_format_datetime_it(overlap->end);
            gchar *text = g_strdup_printf(
                "Attenzione: si sovrappone a «%s» (%s – %s).",
                overlap->materia && overlap->materia[0] ? overlap->materia : "un altro slot",
                s, e);
            gtk_label_set_text(GTK_LABEL(ed->warning), text);
            gtk_widget_set_visible(ed->warning, TRUE);
            g_free(text);
            g_free(s);
            g_free(e);
        } else {
            gtk_widget_set_visible(ed->warning, FALSE);
        }
    }

    if (start) g_date_time_unref(start);
    if (end) g_date_time_unref(end);
}

/* ---- entry change handlers ---- */

static void
on_start_changed(GtkEntry *entry, gpointer user_data)
{
    (void) entry;
    Editor *ed = user_data;
    if (ed->applying) return;
    set_error(ed->start_error, NULL);
    if (ed->preset_minutes > 0)
        apply_preset_to_end(ed);
    refresh_derived(ed);
}

static void
on_end_changed(GtkEntry *entry, gpointer user_data)
{
    (void) entry;
    Editor *ed = user_data;
    if (ed->applying) return;
    ed->preset_minutes = 0;
    set_error(ed->end_error, NULL);
    refresh_derived(ed);
}

static void
on_materia_changed(GtkEntry *entry, gpointer user_data)
{
    (void) entry;
    Editor *ed = user_data;
    set_error(ed->materia_error, NULL);
}

/* ---- calendar picker window ----
 * A small transient window is used instead of an inline revealer/popover:
 * a zero-height revealer containing a calendar leaks clipped glyph
 * fragments into the hint label below it on some renderers. */

static void
on_calendar_window_destroy(GtkWidget *widget, gpointer user_data)
{
    (void) widget;
    DateField *field = user_data;
    field->calendar_window = NULL;
    field->calendar = NULL;
}

static void
on_calendar_day_selected(GtkCalendar *calendar, gpointer user_data)
{
    DateField *field = user_data;
    Editor *ed = field->editor;
    GDateTime *selected = gtk_calendar_get_date(calendar);
    if (!selected) return;
    gchar *date = g_date_time_format(selected, "%Y-%m-%d");
    ed->applying = TRUE;
    gtk_editable_set_text(GTK_EDITABLE(field->date_entry), date);
    ed->applying = FALSE;
    g_free(date);
    if (field->is_start) {
        set_error(ed->start_error, NULL);
        if (ed->preset_minutes > 0)
            apply_preset_to_end(ed);
    } else {
        ed->preset_minutes = 0;
        set_error(ed->end_error, NULL);
    }
    refresh_derived(ed);
    if (field->calendar_window)
        gtk_window_destroy(GTK_WINDOW(field->calendar_window));
}

static void
on_calendar_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    DateField *field = user_data;
    Editor *ed = field->editor;

    if (field->calendar_window) {
        gtk_window_present(GTK_WINDOW(field->calendar_window));
        return;
    }

    GtkWidget *win = gtk_window_new();
    field->calendar_window = win;
    gtk_window_set_title(GTK_WINDOW(win),
                         field->is_start ? "Data di inizio" : "Data di fine");
    gtk_window_set_transient_for(GTK_WINDOW(win), GTK_WINDOW(ed->window));
    gtk_window_set_modal(GTK_WINDOW(win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(win), 340, 320);
    gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
    g_signal_connect(win, "destroy", G_CALLBACK(on_calendar_window_destroy), field);

    field->calendar = gtk_calendar_new();
    GDateTime *current = parse_entry(field->date_entry, field->time_entry);
    if (current) {
        gtk_calendar_set_date(GTK_CALENDAR(field->calendar), current);
        g_date_time_unref(current);
    }
    g_signal_connect(field->calendar, "day-selected",
                     G_CALLBACK(on_calendar_day_selected), field);

    gtk_window_set_child(GTK_WINDOW(win), field->calendar);
    gtk_window_present(GTK_WINDOW(win));
}

static GtkWidget *
build_datetime_row(Editor *ed, gboolean is_start, DateField **out_field)
{
    DateField *field = g_new0(DateField, 1);
    field->editor = ed;
    field->is_start = is_start;

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

    field->date_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(field->date_entry), "2026-12-21");
    gtk_widget_set_hexpand(field->date_entry, TRUE);
    gtk_box_append(GTK_BOX(box), field->date_entry);

    GtkWidget *cal_button = gtk_button_new_from_icon_name("calendar-symbolic");
    gtk_widget_set_tooltip_text(cal_button, "Apri il calendario");
    gtk_box_append(GTK_BOX(box), cal_button);

    field->time_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(field->time_entry), "16:00");
    gtk_widget_set_size_request(field->time_entry, 84, -1);
    gtk_box_append(GTK_BOX(box), field->time_entry);

    g_signal_connect(cal_button, "clicked", G_CALLBACK(on_calendar_clicked), field);

    *out_field = field;
    return box;
}

/* ---- duration presets ---- */

static void
on_preset_clicked(GtkButton *button, gpointer user_data)
{
    Editor *ed = user_data;
    gint minutes = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "preset-minutes"));
    GDateTime *start = entry_start(ed);
    if (!start) {
        GDateTime *now = g_date_time_new_now_local();
        start = ed->app->slots ? slots_default_start(ed->app->slots, now)
                               : g_date_time_ref(now);
        set_datetime_entries(ed, ed->start_date, ed->start_time, start);
        g_date_time_unref(now);
    }
    ed->preset_minutes = minutes;
    GDateTime *end = g_date_time_add_minutes(start, minutes);
    set_datetime_entries(ed, ed->end_date, ed->end_time, end);
    g_date_time_unref(end);
    g_date_time_unref(start);
    set_error(ed->start_error, NULL);
    set_error(ed->end_error, NULL);
    refresh_derived(ed);
}

/* ---- save / cancel ---- */

static gboolean
validate(Editor *ed, GDateTime **out_start, GDateTime **out_end,
         gchar **out_materia, gchar **out_argomento)
{
    gboolean ok = TRUE;
    const gchar *materia_text = gtk_editable_get_text(GTK_EDITABLE(ed->materia));
    const gchar *sd = gtk_editable_get_text(GTK_EDITABLE(ed->start_date));
    const gchar *st = gtk_editable_get_text(GTK_EDITABLE(ed->start_time));
    const gchar *ed_text = gtk_editable_get_text(GTK_EDITABLE(ed->end_date));
    const gchar *et = gtk_editable_get_text(GTK_EDITABLE(ed->end_time));

    gchar *materia_trim = g_strstrip(g_strdup(materia_text ? materia_text : ""));
    if (materia_trim[0] == '\0') {
        set_error(ed->materia_error, "Inserisci la materia (es. Matematica o Pausa).");
        ok = FALSE;
    }

    GDateTime *start = entry_start(ed);
    GDateTime *end = entry_end(ed);

    if (!start) {
        const gchar *msg = (!sd[0] && !st[0])
            ? "Inserisci data e ora di inizio (es. 2026-12-21 16:00)."
            : "Data e ora di inizio non valide: usare il formato AAAA-MM-GG HH:MM (es. 2026-12-21 16:00).";
        set_error(ed->start_error, msg);
        ok = FALSE;
    }
    if (!end) {
        const gchar *msg = (!ed_text[0] && !et[0])
            ? "Inserisci data e ora di fine (es. 2026-12-21 17:00)."
            : "Data e ora di fine non valide: usare il formato AAAA-MM-GG HH:MM (es. 2026-12-21 17:00).";
        set_error(ed->end_error, msg);
        ok = FALSE;
    } else if (start && g_date_time_compare(end, start) <= 0) {
        set_error(ed->end_error, "La fine deve essere successiva all’inizio.");
        ok = FALSE;
    }

    if (ok) {
        *out_start = start;
        *out_end = end;
        *out_materia = materia_trim;
        *out_argomento = g_strstrip(g_strdup(
            gtk_editable_get_text(GTK_EDITABLE(ed->argomento)) ?: ""));
        return TRUE;
    }
    g_free(materia_trim);
    if (start) g_date_time_unref(start);
    if (end) g_date_time_unref(end);
    return FALSE;
}

static void
on_save_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    Editor *ed = user_data;
    GDateTime *start = NULL, *end = NULL;
    gchar *materia = NULL, *argomento = NULL;
    if (!validate(ed, &start, &end, &materia, &argomento))
        return;
    GtkWidget *window = ed->window;
    app_perform_update(ed->app, ed->editing_id, start, end, materia, argomento, FALSE);
    g_date_time_unref(start);
    g_date_time_unref(end);
    g_free(materia);
    g_free(argomento);
    gtk_window_destroy(GTK_WINDOW(window));
}

static void
on_cancel_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    Editor *ed = user_data;
    gtk_window_destroy(GTK_WINDOW(ed->window));
}

/* ---- construction ---- */

static GtkWidget *
field_label(const gchar *text)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_widget_add_css_class(label, "section-label");
    return label;
}

static GtkWidget *
error_label_new(void)
{
    GtkWidget *label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    gtk_widget_add_css_class(label, "error-label");
    gtk_widget_set_visible(label, FALSE);
    return label;
}

static GtkWidget *
hint_label(const gchar *text)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_widget_add_css_class(label, "dim-label");
    return label;
}

static void
on_completion_match(GtkEntryCompletion *completion, GtkTreeModel *model,
                    GtkTreeIter *iter, gpointer user_data)
{
    (void) completion;
    (void) model;
    Editor *ed = user_data;
    gchar *value = NULL;
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_tree_model_get(model, iter, 0, &value, -1);
    G_GNUC_END_IGNORE_DEPRECATIONS
    if (value) {
        gtk_editable_set_text(GTK_EDITABLE(ed->materia), value);
        g_free(value);
    }
    set_error(ed->materia_error, NULL);
}

void
editor_open(App *app, Slot *editing)
{
    Editor *ed = g_new0(Editor, 1);
    ed->app = app;
    ed->editing_id = editing ? editing->id : -1;

    GtkWidget *window = gtk_window_new();
    ed->window = window;
    gtk_window_set_title(GTK_WINDOW(window),
                         editing ? "Modifica riga" : "Nuova riga");
    gtk_window_set_transient_for(GTK_WINDOW(window), GTK_WINDOW(app->window));
    gtk_window_set_modal(GTK_WINDOW(window), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(window), 560, 640);
    gtk_window_set_resizable(GTK_WINDOW(window), TRUE);
    /* Editor owns its heap state; freed when the window is destroyed. */
    g_object_set_data_full(G_OBJECT(window), "editor", ed, (GDestroyNotify) editor_free);

    GtkWidget *scrolled = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_window_set_child(GTK_WINDOW(window), scrolled);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(box, 16);
    gtk_widget_set_margin_end(box, 16);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), box);

    GtkWidget *subtitle = gtk_label_new(editing
        ? "Aggiorna i dati dello slot e conferma."
        : "Inserisci materia, argomento e orari.");
    gtk_label_set_xalign(GTK_LABEL(subtitle), 0.0);
    gtk_label_set_wrap(GTK_LABEL(subtitle), TRUE);
    gtk_widget_add_css_class(subtitle, "dim-label");
    gtk_box_append(GTK_BOX(box), subtitle);

    /* Materia */
    gtk_box_append(GTK_BOX(box), field_label("Materia *"));
    ed->materia = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ed->materia), "Es. Matematica, Storia, Pausa…");
    gtk_box_append(GTK_BOX(box), ed->materia);
    gtk_box_append(GTK_BOX(box), hint_label("Scegli dalle proposte o scrivi una nuova materia."));
    ed->materia_error = error_label_new();
    gtk_box_append(GTK_BOX(box), ed->materia_error);
    g_signal_connect(ed->materia, "changed", G_CALLBACK(on_materia_changed), ed);

    /* Existing-materie completion (GtkEntryCompletion is deprecated in
       GTK 4 but remains the simplest completion for a plain GtkEntry). */
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    {
        GtkEntryCompletion *completion = gtk_entry_completion_new();
        GtkListStore *store = gtk_list_store_new(1, G_TYPE_STRING);
        GPtrArray *materie = app->slots ? slots_existing_materie(app->slots)
                                        : g_ptr_array_new_with_free_func(g_free);
        for (guint i = 0; i < materie->len; i++) {
            GtkTreeIter iter;
            gtk_list_store_append(store, &iter);
            gtk_list_store_set(store, &iter, 0, g_ptr_array_index(materie, i), -1);
        }
        g_ptr_array_free(materie, TRUE);
        gtk_entry_completion_set_model(completion, GTK_TREE_MODEL(store));
        gtk_entry_completion_set_text_column(completion, 0);
        gtk_entry_completion_set_minimum_key_length(completion, 1);
        gtk_entry_set_completion(GTK_ENTRY(ed->materia), completion);
        g_signal_connect(completion, "match-selected",
                         G_CALLBACK(on_completion_match), ed);
        g_object_unref(store);
        g_object_unref(completion);
    }
    G_GNUC_END_IGNORE_DEPRECATIONS

    /* Argomento */
    gtk_box_append(GTK_BOX(box), field_label("Argomento"));
    ed->argomento = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ed->argomento),
                                   "Es. Equazioni di secondo grado, esercizi p. 42…");
    gtk_box_append(GTK_BOX(box), ed->argomento);

    /* Start / end */
    gtk_box_append(GTK_BOX(box), field_label("Data e ora di inizio *"));
    GtkWidget *start_row = build_datetime_row(ed, TRUE, &ed->fields[0]);
    ed->start_date = ed->fields[0]->date_entry;
    ed->start_time = ed->fields[0]->time_entry;
    gtk_box_append(GTK_BOX(box), start_row);
    gtk_box_append(GTK_BOX(box), hint_label("ISO 24 ore: AAAA-MM-GG HH:MM"));
    ed->start_error = error_label_new();
    gtk_box_append(GTK_BOX(box), ed->start_error);

    gtk_box_append(GTK_BOX(box), field_label("Data e ora di fine *"));
    GtkWidget *end_row = build_datetime_row(ed, FALSE, &ed->fields[1]);
    ed->end_date = ed->fields[1]->date_entry;
    ed->end_time = ed->fields[1]->time_entry;
    gtk_box_append(GTK_BOX(box), end_row);
    gtk_box_append(GTK_BOX(box), hint_label("ISO 24 ore: AAAA-MM-GG HH:MM"));
    ed->end_error = error_label_new();
    gtk_box_append(GTK_BOX(box), ed->end_error);

    g_signal_connect(ed->start_date, "changed", G_CALLBACK(on_start_changed), ed);
    g_signal_connect(ed->start_time, "changed", G_CALLBACK(on_start_changed), ed);
    g_signal_connect(ed->end_date, "changed", G_CALLBACK(on_end_changed), ed);
    g_signal_connect(ed->end_time, "changed", G_CALLBACK(on_end_changed), ed);

    /* Duration presets */
    gtk_box_append(GTK_BOX(box), field_label("Durata"));
    GtkWidget *presets = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    const struct { gint minutes; const gchar *label; } preset_defs[] = {
        {30, "30 min"}, {45, "45 min"}, {60, "1 ora"}, {90, "1 h 30"}, {120, "2 ore"}
    };
    for (guint i = 0; i < G_N_ELEMENTS(preset_defs); i++) {
        GtkWidget *button = gtk_button_new_with_label(preset_defs[i].label);
        g_object_set_data(G_OBJECT(button), "preset-minutes",
                          GINT_TO_POINTER(preset_defs[i].minutes));
        g_signal_connect(button, "clicked", G_CALLBACK(on_preset_clicked), ed);
        gtk_box_append(GTK_BOX(presets), button);
    }
    gtk_box_append(GTK_BOX(box), presets);
    ed->duration_label = hint_label("");
    gtk_box_append(GTK_BOX(box), ed->duration_label);

    /* Overlap warning */
    ed->warning = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(ed->warning), 0.0);
    gtk_label_set_wrap(GTK_LABEL(ed->warning), TRUE);
    gtk_widget_add_css_class(ed->warning, "warning-label");
    gtk_widget_set_visible(ed->warning, FALSE);
    gtk_box_append(GTK_BOX(box), ed->warning);

    /* Actions */
    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(actions, GTK_ALIGN_END);
    GtkWidget *cancel = gtk_button_new_with_label("Annulla");
    g_signal_connect(cancel, "clicked", G_CALLBACK(on_cancel_clicked), ed);
    gtk_box_append(GTK_BOX(actions), cancel);
    GtkWidget *save = gtk_button_new_with_label(editing ? "Salva modifiche" : "Aggiungi riga");
    gtk_widget_add_css_class(save, "suggested-action");
    g_signal_connect(save, "clicked", G_CALLBACK(on_save_clicked), ed);
    gtk_box_append(GTK_BOX(actions), save);
    gtk_box_append(GTK_BOX(box), actions);

    /* Prefill */
    GDateTime *start = NULL, *end = NULL;
    if (editing) {
        gtk_editable_set_text(GTK_EDITABLE(ed->materia), editing->materia ? editing->materia : "");
        gtk_editable_set_text(GTK_EDITABLE(ed->argomento),
                              editing->argomento ? editing->argomento : "");
        start = g_date_time_ref(editing->start);
        end = g_date_time_ref(editing->end);
        gint64 minutes = (gint64) (g_date_time_difference(end, start) / G_TIME_SPAN_MINUTE);
        ed->preset_minutes = 0;
        const gint presets_list[] = {30, 45, 60, 90, 120};
        for (guint i = 0; i < G_N_ELEMENTS(presets_list); i++)
            if (minutes == presets_list[i]) ed->preset_minutes = presets_list[i];
    } else {
        GDateTime *now = g_date_time_new_now_local();
        start = app->slots ? slots_default_start(app->slots, now) : g_date_time_ref(now);
        g_date_time_unref(now);
        ed->preset_minutes = 60;
        end = g_date_time_add_minutes(start, 60);
    }
    ed->applying = TRUE;
    set_datetime_entries(ed, ed->start_date, ed->start_time, start);
    set_datetime_entries(ed, ed->end_date, ed->end_time, end);
    ed->applying = FALSE;
    g_date_time_unref(start);
    g_date_time_unref(end);

    refresh_derived(ed);
    gtk_window_present(GTK_WINDOW(window));
}
