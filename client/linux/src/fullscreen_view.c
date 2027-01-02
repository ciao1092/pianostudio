#include "app.h"

#include <math.h>
#include <string.h>

/* ------------------------------------------------------------ CSS */

static gint
fs_px(gdouble base, gdouble scale)
{
    gint v = (gint) (base * scale + 0.5);
    return v < 1 ? 1 : v;
}

static gchar *
fs_build_css(gdouble s)
{
    GString *c = g_string_new(NULL);

    g_string_append_printf(c,
        ".fs-root { background-color: #0a101b;"
        " background-image: linear-gradient(140deg, #0f1a2e, #0a101b 55%%, #0c1626);"
        " color: #e8eef7; }\n"

        /* ---- header ---- */
        ".fs-header { padding: %dpx %dpx %dpx %dpx;"
        " border-bottom: 1px solid rgba(255,255,255,0.07); }\n"
        ".fs-app-title { font-size: %dpx; font-weight: 800; color: #f3f8ff;"
        " letter-spacing: -0.5px; }\n"
        ".fs-date { font-size: %dpx; color: #93a7c4; margin-top: 2px; }\n"
        ".fs-clock { font-family: monospace; font-size: %dpx; font-weight: 800;"
        " color: #7cc4ff; letter-spacing: 1px; }\n"
        ".fs-user { font-size: %dpx; color: #8ea3bf; margin-top: 1px; }\n"

        /* ---- banner ---- */
        ".fs-banner { background-color: rgba(224,27,36,0.18);"
        " border: 1px solid rgba(255,125,125,0.45); color: #ffc4bf;"
        " border-radius: %dpx; padding: %dpx %dpx; margin: %dpx %dpx 0 %dpx; }\n"
        ".fs-banner-label { font-size: %dpx; color: #ffc4bf; }\n"

        /* ---- content / cards ---- */
        ".fs-content { padding-top: %dpx; padding-bottom: %dpx; }\n"
        ".fs-card { border-radius: %dpx; border: 1px solid rgba(255,255,255,0.10);"
        " background-color: rgba(255,255,255,0.045); padding: %dpx %dpx;"
        " box-shadow: 0 10px 28px rgba(0,0,0,0.22); }\n"
        ".fs-card.fs-current { background-color: rgba(40,116,214,0.18);"
        " border: 1px solid rgba(108,182,255,0.42);"
        " border-left: %dpx solid #4da3ff; padding: %dpx %dpx; margin-bottom: %dpx; }\n"
        ".fs-card.fs-next { padding: %dpx %dpx; margin-bottom: %dpx; }\n"
        ".fs-card.fs-after { padding: %dpx %dpx; background-color: rgba(255,255,255,0.03);"
        " border-color: rgba(255,255,255,0.07); }\n"
        ".fs-card.fs-current.fs-pausa { background-color: rgba(13,74,53,0.72);"
        " border-color: rgba(77,220,154,0.55); border-left-color: #2bd690; }\n"
        ".fs-card.fs-pausa-dim { opacity: 0.55; }\n"
        ".fs-label { font-size: %dpx; font-weight: 800; letter-spacing: 2.2px;"
        " color: #9db3cf; margin-bottom: %dpx; }\n"
        ".fs-card.fs-current .fs-label { color: #a9d6ff; }\n"
        ".fs-card.fs-current.fs-pausa .fs-label { color: #9fe9c7; }\n"

        /* ---- current slot ---- */
        ".fs-cur-subject { font-size: %dpx; font-weight: 800; color: #7cc4ff;"
        " letter-spacing: -1px; }\n"
        ".fs-cur-subject.fs-empty { font-size: %dpx; font-weight: 600;"
        " font-style: italic; color: #8fa5c2; letter-spacing: 0; }\n"
        ".fs-cur-topic { font-size: %dpx; font-weight: 500; color: #d8e3f2;"
        " margin-top: 2px; }\n"
        ".fs-cur-range { font-size: %dpx; color: #9db3cf; margin-top: %dpx; }\n"
        ".fs-remaining-row { margin-top: %dpx; }\n"
        ".fs-remaining-caption { font-size: %dpx; font-weight: 600; color: #b3c6df; }\n"
        ".fs-remaining-value { font-size: %dpx; font-weight: 800; color: #7cc4ff; }\n"
        ".fs-card.fs-current.fs-pausa .fs-cur-subject,"
        " .fs-card.fs-current.fs-pausa .fs-remaining-value { color: #4ddc9a; }\n"
        ".fs-card.fs-current.fs-pausa .fs-cur-topic { color: #d2f1e2; }\n"
        ".fs-card.fs-current.fs-pausa .fs-cur-range,"
        " .fs-card.fs-current.fs-pausa .fs-remaining-caption { color: #a3cdb9; }\n"
        ".fs-progress { margin-top: %dpx; }\n"

        /* ---- next slot ---- */
        ".fs-next-subject { font-size: %dpx; font-weight: 700; color: #f2f7ff; }\n"
        ".fs-next-subject.fs-empty { font-size: %dpx; font-weight: 600;"
        " font-style: italic; color: #8fa5c2; }\n"
        ".fs-next-topic { font-size: %dpx; color: #bccce1; margin-top: 2px; }\n"
        ".fs-next-range { font-size: %dpx; color: #93a8c3; margin-top: %dpx; }\n"

        /* ---- after slot ---- */
        ".fs-after-subject { font-size: %dpx; font-weight: 600; color: #d8e3f2; }\n"
        ".fs-after-topic { font-size: %dpx; color: #a3b6cf; margin-top: 1px; }\n"
        ".fs-after-range { font-size: %dpx; color: #849ab6; margin-top: %dpx; }\n"

        /* ---- footer ---- */
        ".fs-footer { padding: %dpx %dpx %dpx %dpx; }\n"
        ".fs-status { font-size: %dpx; color: #7f94b0; }\n"
        ".fs-hint { font-size: %dpx; color: #6f84a0; }\n"
        ".fs-footer spinner { color: #7cc4ff; }\n",

        fs_px(24, s), fs_px(48, s), fs_px(18, s), fs_px(48, s), /* header */
        fs_px(44, s),                                           /* app-title */
        fs_px(23, s),                                           /* date */
        fs_px(62, s),                                           /* clock */
        fs_px(18, s),                                           /* user */

        fs_px(12, s), fs_px(12, s), fs_px(20, s), fs_px(12, s), /* banner */
        fs_px(48, s), fs_px(48, s),
        fs_px(18, s),                                           /* banner-label */

        fs_px(18, s), fs_px(8, s),                              /* content */
        fs_px(20, s), fs_px(26, s), fs_px(32, s),               /* card */
        fs_px(10, s), fs_px(24, s), fs_px(34, s), fs_px(16, s), /* current */
        fs_px(18, s), fs_px(28, s), fs_px(14, s),               /* next */
        fs_px(14, s), fs_px(24, s),                             /* after */
        fs_px(16, s), fs_px(6, s),                              /* label */

        fs_px(84, s),                                           /* cur-subject */
        fs_px(38, s),                                           /* cur-subject empty */
        fs_px(33, s),                                           /* cur-topic */
        fs_px(23, s), fs_px(12, s),                             /* cur-range */
        fs_px(12, s),                                           /* remaining-row */
        fs_px(24, s),                                           /* remaining-caption */
        fs_px(56, s),                                           /* remaining-value */
        fs_px(12, s),                                           /* progress */

        fs_px(44, s),                                           /* next-subject */
        fs_px(30, s),                                           /* next-subject empty */
        fs_px(24, s),                                           /* next-topic */
        fs_px(20, s), fs_px(8, s),                              /* next-range */

        fs_px(31, s),                                           /* after-subject */
        fs_px(20, s),                                           /* after-topic */
        fs_px(17, s), fs_px(6, s),                              /* after-range */

        fs_px(8, s), fs_px(48, s), fs_px(14, s), fs_px(48, s),  /* footer */
        fs_px(16, s),                                           /* status */
        fs_px(16, s));                                          /* hint */

    return g_string_free(c, FALSE);
}

void
app_fullscreen_init_css(App *app)
{
    app->fs_css_provider = gtk_css_provider_new();
    gchar *css = fs_build_css(1.0);
    gtk_css_provider_load_from_string(app->fs_css_provider, css);
    g_free(css);
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(app->fs_css_provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}

void
app_fullscreen_scale_update(App *app, gboolean force)
{
    if (!app || !app->window || !app->fs_css_provider || !app->fs_root) return;
    if (!gtk_window_is_fullscreen(GTK_WINDOW(app->window))) return;
    gint w = gtk_widget_get_width(app->window);
    gint h = gtk_widget_get_height(app->window);
    if (w <= 0 || h <= 0) return;

    gdouble s = MIN((gdouble) w / 1600.0, (gdouble) h / 1080.0);
    s = CLAMP(s, 0.6, 2.4);
    if (!force && app->fs_ui_scale > 0.0 && fabs(s - app->fs_ui_scale) < 0.025)
        return;

    app->fs_ui_scale = s;
    gchar *css = fs_build_css(s);
    gtk_css_provider_load_from_string(app->fs_css_provider, css);
    g_free(css);

    if (app->fs_content) {
        gint max_w = fs_px(1450.0, s);
        gint side = MAX(fs_px(32.0, s), (w - max_w) / 2);
        gtk_widget_set_margin_start(app->fs_content, side);
        gtk_widget_set_margin_end(app->fs_content, side);
    }
    if (app->fs_cur_progress) {
        gint progress_h = MAX(4, fs_px(10.0, s));
        gtk_widget_set_size_request(app->fs_cur_progress, -1, progress_h);
        gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(app->fs_cur_progress), progress_h);
    }
    if (app->fs_cur_remaining_row)
        gtk_box_set_spacing(GTK_BOX(app->fs_cur_remaining_row), MAX(8, fs_px(14.0, s)));
}

/* ------------------------------------------------------------ building blocks */

static GtkWidget *
fs_label(const gchar *text, const gchar *css_class)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
    if (css_class)
        gtk_widget_add_css_class(label, css_class);
    return label;
}

static GtkWidget *
fs_slot_label(const gchar *css_class)
{
    GtkWidget *label = fs_label("", css_class);
    gtk_label_set_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_LEFT);
    gtk_widget_set_hexpand(label, TRUE);
    gtk_widget_set_halign(label, GTK_ALIGN_FILL);
    return label;
}

static GtkWidget *
fs_make_card(const gchar *extra_class)
{
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(card, "fs-card");
    if (extra_class)
        gtk_widget_add_css_class(card, extra_class);
    gtk_widget_set_hexpand(card, TRUE);
    return card;
}

static GtkWidget *
fs_make_card_label(const gchar *text)
{
    return fs_label(text, "fs-label");
}

static void
fs_rounded_rect(cairo_t *cr, gdouble x, gdouble y, gdouble w, gdouble h, gdouble r)
{
    if (r > w / 2.0) r = w / 2.0;
    if (r > h / 2.0) r = h / 2.0;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2.0, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2.0);
    cairo_arc(cr, x + r, y + h - r, r, G_PI / 2.0, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3.0 * G_PI / 2.0);
    cairo_close_path(cr);
}

static void
fs_draw_progress(GtkDrawingArea *area, cairo_t *cr, int width, int height,
                 gpointer user_data)
{
    (void) area;
    App *app = user_data;
    if (width <= 0 || height <= 0) return;

    gdouble radius = height / 2.0;
    fs_rounded_rect(cr, 0, 0, width, height, radius);
    cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.10);
    cairo_fill(cr);

    gdouble fraction = CLAMP(app->fs_progress_fraction, 0.0, 1.0);
    if (fraction <= 0.0) return;
    gdouble fill_width = width * fraction;
    if (fill_width < height) fill_width = height;
    if (fill_width > width) fill_width = width;

    fs_rounded_rect(cr, 0, 0, fill_width, height, radius);
    if (app->fs_current_is_pausa)
        cairo_set_source_rgba(cr, 0.30, 0.86, 0.60, 0.95);
    else
        cairo_set_source_rgba(cr, 0.42, 0.72, 1.0, 0.95);
    cairo_fill(cr);
}

GtkWidget *
fullscreen_view_build(App *app)
{
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(root, "fs-root");
    gtk_widget_set_hexpand(root, TRUE);
    gtk_widget_set_vexpand(root, TRUE);
    app->fs_root = root;

    /* ---- header ---- */
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_widget_add_css_class(header, "fs-header");
    GtkWidget *title_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(title_box, TRUE);
    gtk_widget_set_valign(title_box, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(title_box), fs_label("Studio in corso", "fs-app-title"));
    app->fs_date_label = fs_label("", "fs-date");
    gtk_box_append(GTK_BOX(title_box), app->fs_date_label);
    gtk_box_append(GTK_BOX(header), title_box);

    GtkWidget *clock_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_halign(clock_box, GTK_ALIGN_END);
    gtk_widget_set_valign(clock_box, GTK_ALIGN_CENTER);
    app->fs_clock_label = gtk_label_new("--:--:--");
    gtk_label_set_xalign(GTK_LABEL(app->fs_clock_label), 1.0f);
    gtk_widget_add_css_class(app->fs_clock_label, "fs-clock");
    gtk_box_append(GTK_BOX(clock_box), app->fs_clock_label);
    app->fs_user_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->fs_user_label), 1.0f);
    gtk_widget_add_css_class(app->fs_user_label, "fs-user");
    gtk_box_append(GTK_BOX(clock_box), app->fs_user_label);
    gtk_box_append(GTK_BOX(header), clock_box);
    gtk_box_append(GTK_BOX(root), header);

    /* ---- error banner ---- */
    app->fs_banner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_add_css_class(app->fs_banner, "fs-banner");
    app->fs_banner_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->fs_banner_label), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(app->fs_banner_label), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(app->fs_banner_label), PANGO_WRAP_WORD_CHAR);
    gtk_widget_set_hexpand(app->fs_banner_label, TRUE);
    gtk_widget_add_css_class(app->fs_banner_label, "fs-banner-label");
    gtk_box_append(GTK_BOX(app->fs_banner), app->fs_banner_label);
    gtk_widget_set_visible(app->fs_banner, FALSE);
    gtk_box_append(GTK_BOX(root), app->fs_banner);

    /* ---- vertically centred cards ---- */
    GtkWidget *content_area = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(content_area, TRUE);
    GtkWidget *top_spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(top_spacer, TRUE);
    gtk_box_append(GTK_BOX(content_area), top_spacer);

    app->fs_content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(app->fs_content, "fs-content");
    gtk_widget_set_hexpand(app->fs_content, TRUE);
    gtk_widget_set_halign(app->fs_content, GTK_ALIGN_FILL);
    gtk_box_append(GTK_BOX(content_area), app->fs_content);

    GtkWidget *bottom_spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(bottom_spacer, TRUE);
    gtk_box_append(GTK_BOX(content_area), bottom_spacer);
    gtk_box_append(GTK_BOX(root), content_area);

    /* Current slot */
    app->fs_cur_card = fs_make_card("fs-current");
    gtk_box_append(GTK_BOX(app->fs_cur_card), fs_make_card_label("SLOT ATTUALE"));
    app->fs_cur_subject = fs_slot_label("fs-cur-subject");
    gtk_label_set_text(GTK_LABEL(app->fs_cur_subject), "—");
    gtk_box_append(GTK_BOX(app->fs_cur_card), app->fs_cur_subject);
    app->fs_cur_topic = fs_slot_label("fs-cur-topic");
    gtk_widget_set_visible(app->fs_cur_topic, FALSE);
    gtk_box_append(GTK_BOX(app->fs_cur_card), app->fs_cur_topic);
    app->fs_cur_range = fs_label("", "fs-cur-range");
    gtk_widget_set_visible(app->fs_cur_range, FALSE);
    gtk_box_append(GTK_BOX(app->fs_cur_card), app->fs_cur_range);

    app->fs_cur_remaining_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_widget_add_css_class(app->fs_cur_remaining_row, "fs-remaining-row");
    GtkWidget *caption = fs_label("Tempo rimanente:", "fs-remaining-caption");
    gtk_widget_set_valign(caption, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(app->fs_cur_remaining_row), caption);
    app->fs_cur_remaining_value = fs_label("", "fs-remaining-value");
    gtk_widget_set_valign(app->fs_cur_remaining_value, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(app->fs_cur_remaining_row), app->fs_cur_remaining_value);
    gtk_widget_set_visible(app->fs_cur_remaining_row, FALSE);
    gtk_box_append(GTK_BOX(app->fs_cur_card), app->fs_cur_remaining_row);

    app->fs_cur_progress = gtk_drawing_area_new();
    gtk_widget_add_css_class(app->fs_cur_progress, "fs-progress");
    gtk_widget_set_hexpand(app->fs_cur_progress, TRUE);
    gtk_widget_set_size_request(app->fs_cur_progress, -1, 10);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(app->fs_cur_progress), 10);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(app->fs_cur_progress),
                                   fs_draw_progress, app, NULL);
    gtk_widget_set_visible(app->fs_cur_progress, FALSE);
    gtk_box_append(GTK_BOX(app->fs_cur_card), app->fs_cur_progress);

    gtk_box_append(GTK_BOX(app->fs_content), app->fs_cur_card);

    /* Next slot */
    app->fs_next_card = fs_make_card("fs-next");
    gtk_box_append(GTK_BOX(app->fs_next_card), fs_make_card_label("SLOT SUCCESSIVO"));
    app->fs_next_subject = fs_slot_label("fs-next-subject");
    gtk_label_set_text(GTK_LABEL(app->fs_next_subject), "—");
    gtk_box_append(GTK_BOX(app->fs_next_card), app->fs_next_subject);
    app->fs_next_topic = fs_slot_label("fs-next-topic");
    gtk_widget_set_visible(app->fs_next_topic, FALSE);
    gtk_box_append(GTK_BOX(app->fs_next_card), app->fs_next_topic);
    app->fs_next_range = fs_label("", "fs-next-range");
    gtk_widget_set_visible(app->fs_next_range, FALSE);
    gtk_box_append(GTK_BOX(app->fs_next_card), app->fs_next_range);
    gtk_box_append(GTK_BOX(app->fs_content), app->fs_next_card);

    /* Slot after next (hidden when there is none) */
    app->fs_after_card = fs_make_card("fs-after");
    gtk_box_append(GTK_BOX(app->fs_after_card), fs_make_card_label("DOPO…"));
    app->fs_after_subject = fs_slot_label("fs-after-subject");
    gtk_box_append(GTK_BOX(app->fs_after_card), app->fs_after_subject);
    app->fs_after_topic = fs_slot_label("fs-after-topic");
    gtk_widget_set_visible(app->fs_after_topic, FALSE);
    gtk_box_append(GTK_BOX(app->fs_after_card), app->fs_after_topic);
    app->fs_after_range = fs_label("", "fs-after-range");
    gtk_widget_set_visible(app->fs_after_range, FALSE);
    gtk_box_append(GTK_BOX(app->fs_after_card), app->fs_after_range);
    gtk_widget_set_visible(app->fs_after_card, FALSE);
    gtk_box_append(GTK_BOX(app->fs_content), app->fs_after_card);

    /* ---- footer ---- */
    GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(footer, "fs-footer");
    GtkWidget *status_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_valign(status_box, GTK_ALIGN_CENTER);
    app->fs_spinner = gtk_spinner_new();
    gtk_widget_set_visible(app->fs_spinner, FALSE);
    gtk_box_append(GTK_BOX(status_box), app->fs_spinner);
    app->fs_status_label = fs_label("", "fs-status");
    gtk_box_append(GTK_BOX(status_box), app->fs_status_label);
    gtk_box_append(GTK_BOX(footer), status_box);

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(footer), spacer);

    app->fs_hint_label = fs_label("F11 o Esc per uscire · R aggiorna", "fs-hint");
    gtk_label_set_xalign(GTK_LABEL(app->fs_hint_label), 1.0f);
    gtk_widget_set_valign(app->fs_hint_label, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(footer), app->fs_hint_label);
    gtk_box_append(GTK_BOX(root), footer);

    return root;
}

/* ------------------------------------------------------------ refresh */

static void
fs_set_pausa_classes(GtkWidget *card, gboolean is_current, gboolean pausa)
{
    if (!card) return;
    if (pausa) {
        gtk_widget_add_css_class(card, "fs-pausa");
        if (is_current)
            gtk_widget_remove_css_class(card, "fs-pausa-dim");
        else
            gtk_widget_add_css_class(card, "fs-pausa-dim");
    } else {
        gtk_widget_remove_css_class(card, "fs-pausa");
        gtk_widget_remove_css_class(card, "fs-pausa-dim");
    }
}

static void
fs_fill_secondary(Slot *slot, gboolean loaded, GtkWidget *subject, GtkWidget *topic,
                  GtkWidget *range, const gchar *empty_text)
{
    if (!slot) {
        gtk_label_set_text(GTK_LABEL(subject), loaded ? empty_text : "Caricamento…");
        gtk_widget_add_css_class(subject, "fs-empty");
        gtk_widget_set_visible(topic, FALSE);
        gtk_widget_set_visible(range, FALSE);
        return;
    }
    gtk_widget_remove_css_class(subject, "fs-empty");
    gtk_label_set_text(GTK_LABEL(subject), slot->materia ? slot->materia : "");

    gboolean has_topic = slot->argomento && slot->argomento[0] != '\0';
    gtk_label_set_text(GTK_LABEL(topic), has_topic ? slot->argomento : "");
    gtk_widget_set_visible(topic, has_topic);

    gchar *range_text = slot_format_time_range(slot);
    gtk_label_set_text(GTK_LABEL(range), range_text);
    g_free(range_text);
    gtk_widget_set_visible(range, TRUE);
}

void
app_fullscreen_clock_refresh(App *app)
{
    if (!app || !app->fs_date_label || !app->fs_clock_label) return;
    GDateTime *now = g_date_time_new_now_local();
    gchar *date_text = slot_format_long_date(now);
    gchar *time_text = g_date_time_format(now, "%H:%M:%S");
    gtk_label_set_text(GTK_LABEL(app->fs_date_label), date_text);
    gtk_label_set_text(GTK_LABEL(app->fs_clock_label), time_text);
    g_free(date_text);
    g_free(time_text);
    g_date_time_unref(now);
}

static gboolean
fs_slot_is_on_day(const Slot *slot, GDateTime *day)
{
    if (!slot || !slot->start || !day) return FALSE;
    return g_date_time_get_year(slot->start) == g_date_time_get_year(day) &&
           g_date_time_get_month(slot->start) == g_date_time_get_month(day) &&
           g_date_time_get_day_of_month(slot->start) ==
               g_date_time_get_day_of_month(day);
}

void
app_fullscreen_refresh(App *app)
{
    if (!app || !app->fs_cur_subject) return;
    GDateTime *now = g_date_time_new_now_local();

    gboolean loaded = app->slots != NULL;
    Slot *current = loaded ? slots_current(app->slots, now) : NULL;
    Slot *next = loaded ? slots_next(app->slots, now) : NULL;
    if (next && !fs_slot_is_on_day(next, now)) next = NULL;
    Slot *after = (loaded && next) ? slots_next_after(app->slots, next) : NULL;
    if (after && !fs_slot_is_on_day(after, now)) after = NULL;

    /* ---- current slot ---- */
    if (!current) {
        gtk_label_set_text(GTK_LABEL(app->fs_cur_subject),
                           loaded ? "Nessuno slot in corso" : "Caricamento…");
        gtk_widget_add_css_class(app->fs_cur_subject, "fs-empty");
        gtk_widget_set_visible(app->fs_cur_topic, FALSE);
        gtk_widget_set_visible(app->fs_cur_range, FALSE);
        gtk_widget_set_visible(app->fs_cur_remaining_row, FALSE);
        gtk_widget_set_visible(app->fs_cur_progress, FALSE);
        fs_set_pausa_classes(app->fs_cur_card, TRUE, FALSE);
        app->fs_progress_fraction = 0.0;
        app->fs_current_is_pausa = FALSE;
    } else {
        gtk_widget_remove_css_class(app->fs_cur_subject, "fs-empty");
        gtk_label_set_text(GTK_LABEL(app->fs_cur_subject),
                           current->materia ? current->materia : "");

        gboolean has_topic = current->argomento && current->argomento[0] != '\0';
        gtk_label_set_text(GTK_LABEL(app->fs_cur_topic), has_topic ? current->argomento : "");
        gtk_widget_set_visible(app->fs_cur_topic, has_topic);

        gchar *range_text = slot_format_time_range(current);
        gtk_label_set_text(GTK_LABEL(app->fs_cur_range), range_text);
        g_free(range_text);
        gtk_widget_set_visible(app->fs_cur_range, TRUE);

        gint64 seconds = (gint64) (g_date_time_difference(current->end, now) / 1000000);
        gchar *left = slot_format_countdown(seconds);
        gtk_label_set_text(GTK_LABEL(app->fs_cur_remaining_value), left);
        g_free(left);
        gtk_widget_set_visible(app->fs_cur_remaining_row, TRUE);
        gtk_widget_set_visible(app->fs_cur_progress, TRUE);

        gboolean pausa = slot_is_pausa(current);
        fs_set_pausa_classes(app->fs_cur_card, TRUE, pausa);
        app->fs_current_is_pausa = pausa;

        gint64 total = g_date_time_difference(current->end, current->start);
        gint64 elapsed = g_date_time_difference(now, current->start);
        app->fs_progress_fraction = total > 0
            ? CLAMP((gdouble) elapsed / (gdouble) total, 0.0, 1.0)
            : 0.0;
    }

    /* ---- next slot ---- */
    fs_fill_secondary(next, loaded, app->fs_next_subject, app->fs_next_topic,
                      app->fs_next_range, "Nessuno slot successivo");
    fs_set_pausa_classes(app->fs_next_card, FALSE, next && slot_is_pausa(next));

    /* ---- slot after next ---- */
    gtk_widget_set_visible(app->fs_after_card, after != NULL);
    if (after) {
        fs_fill_secondary(after, TRUE, app->fs_after_subject, app->fs_after_topic,
                          app->fs_after_range, "");
        fs_set_pausa_classes(app->fs_after_card, FALSE, slot_is_pausa(after));
    } else {
        fs_set_pausa_classes(app->fs_after_card, FALSE, FALSE);
    }

    if (app->fs_cur_progress && gtk_widget_get_visible(app->fs_cur_progress))
        gtk_widget_queue_draw(app->fs_cur_progress);

    g_date_time_unref(now);
}

void
app_fullscreen_set_refreshing(App *app, gboolean refreshing)
{
    if (!app || !app->fs_spinner) return;
    if (refreshing) {
        gtk_widget_set_visible(app->fs_spinner, TRUE);
        gtk_spinner_start(GTK_SPINNER(app->fs_spinner));
    } else {
        gtk_spinner_stop(GTK_SPINNER(app->fs_spinner));
        gtk_widget_set_visible(app->fs_spinner, FALSE);
    }
}

void
app_fullscreen_set_updated(App *app)
{
    if (!app || !app->fs_status_label) return;
    GDateTime *now = g_date_time_new_now_local();
    gchar *stamp = g_date_time_format(now, "%H:%M:%S");
    gchar *status = g_strdup_printf("Aggiornato alle %s", stamp);
    gtk_label_set_text(GTK_LABEL(app->fs_status_label), status);
    g_free(status);
    g_free(stamp);
    g_date_time_unref(now);
}
