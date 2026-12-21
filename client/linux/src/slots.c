#include "slots.h"

#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------ lifecycle */

Slot *
slot_new(gint id, GDateTime *start, GDateTime *end,
         const gchar *materia, const gchar *argomento)
{
    Slot *s = g_new0(Slot, 1);
    s->id = id;
    s->start = start ? g_date_time_ref(start) : NULL;
    s->end = end ? g_date_time_ref(end) : NULL;
    s->materia = g_strdup(materia ? materia : "");
    s->argomento = g_strdup(argomento ? argomento : "");
    return s;
}

Slot *
slot_copy(Slot *slot)
{
    if (!slot) return NULL;
    return slot_new(slot->id, slot->start, slot->end, slot->materia, slot->argomento);
}

void
slot_free(Slot *slot)
{
    if (!slot) return;
    if (slot->start) g_date_time_unref(slot->start);
    if (slot->end) g_date_time_unref(slot->end);
    g_free(slot->materia);
    g_free(slot->argomento);
    g_free(slot);
}

static gint
slot_compare(gconstpointer a, gconstpointer b)
{
    const Slot *sa = *(Slot *const *) a;
    const Slot *sb = *(Slot *const *) b;
    gint c = g_date_time_compare(sa->start, sb->start);
    if (c != 0) return c;
    return sa->id < sb->id ? -1 : (sa->id > sb->id ? 1 : 0);
}

void
slots_sort(GArray *slots)
{
    if (slots && slots->len > 1)
        g_array_sort(slots, slot_compare);
}

void
slots_free(GArray *slots)
{
    if (!slots) return;
    for (guint i = 0; i < slots->len; i++)
        slot_free(g_array_index(slots, Slot *, i));
    g_array_free(slots, TRUE);
}

/* ------------------------------------------------------------ parsing */

gboolean
slot_parse_datetime(const gchar *text, GDateTime **out)
{
    if (!text || !out) return FALSE;
    /* Wire format: "2026-12-21T16:00:00" (naive). A trailing fractional
       part or 'Z'/offset, if ever sent, is tolerated and dropped: the
       value is wall-clock time either way. */
    gint v[6] = {0};
    gint n = 0;
    if (sscanf(text, "%d-%d-%dT%d:%d:%d%n", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &n) != 6)
        return FALSE;
    (void) n;
    if (v[0] < 1 || v[1] < 1 || v[1] > 12 || v[2] < 1 || v[2] > 31 ||
        v[3] < 0 || v[3] > 23 || v[4] < 0 || v[4] > 59 || v[5] < 0 || v[5] > 60)
        return FALSE;
    GDateTime *dt = g_date_time_new_local(v[0], v[1], v[2], v[3], v[4], v[5]);
    if (!dt) return FALSE;
    /* Reject normalised overflow such as Feb 31 (GLib rolls it over). */
    if (g_date_time_get_year(dt) != v[0] || g_date_time_get_month(dt) != v[1] ||
        g_date_time_get_day_of_month(dt) != v[2]) {
        g_date_time_unref(dt);
        return FALSE;
    }
    *out = dt;
    return TRUE;
}

gchar *
slot_format_datetime(GDateTime *dt)
{
    if (!dt) return g_strdup("");
    return g_date_time_format(dt, "%Y-%m-%dT%H:%M:%S");
}

static gboolean
all_digits(const gchar *s, guint n)
{
    for (guint i = 0; i < n; i++)
        if (!g_ascii_isdigit(s[i])) return FALSE;
    return TRUE;
}

gboolean
slot_parse_date(const gchar *text, GDateTime **out_date_only)
{
    if (!text || !out_date_only) return FALSE;
    gchar *t = g_strstrip(g_strdup(text));
    gboolean ok = FALSE;
    if (strlen(t) == 10 && t[4] == '-' && t[7] == '-' &&
        all_digits(t, 4) && all_digits(t + 5, 2) && all_digits(t + 8, 2)) {
        gint y = atoi(t), m = atoi(t + 5), d = atoi(t + 8);
        if (m >= 1 && m <= 12 && d >= 1 && d <= 31) {
            GDateTime *dt = g_date_time_new_local(y, m, d, 0, 0, 0);
            if (dt && g_date_time_get_year(dt) == y &&
                g_date_time_get_month(dt) == m && g_date_time_get_day_of_month(dt) == d) {
                *out_date_only = dt;
                ok = TRUE;
            } else if (dt) {
                g_date_time_unref(dt);
            }
        }
    }
    g_free(t);
    return ok;
}

gboolean
slot_parse_time(const gchar *text, gint *hour, gint *minute)
{
    if (!text || !hour || !minute) return FALSE;
    gchar *t = g_strstrip(g_strdup(text));
    gboolean ok = FALSE;
    if (strlen(t) == 5 && t[2] == ':' && all_digits(t, 2) && all_digits(t + 3, 2)) {
        gint h = atoi(t), m = atoi(t + 3);
        if (h >= 0 && h <= 23 && m >= 0 && m <= 59) {
            *hour = h;
            *minute = m;
            ok = TRUE;
        }
    }
    g_free(t);
    return ok;
}

gboolean
slot_parse_fields(const gchar *date_text, const gchar *time_text, GDateTime **out)
{
    if (!out) return FALSE;
    GDateTime *date = NULL;
    gint h = 0, m = 0;
    if (!slot_parse_date(date_text, &date)) return FALSE;
    if (!slot_parse_time(time_text, &h, &m)) {
        g_date_time_unref(date);
        return FALSE;
    }
    *out = g_date_time_new_local(g_date_time_get_year(date),
                                 g_date_time_get_month(date),
                                 g_date_time_get_day_of_month(date),
                                 h, m, 0);
    g_date_time_unref(date);
    return *out != NULL;
}

/* ------------------------------------------------------------ predicates */

gboolean
slot_is_current(const Slot *slot, GDateTime *now)
{
    if (!slot || !slot->start || !slot->end || !now) return FALSE;
    return g_date_time_compare(now, slot->start) >= 0 &&
           g_date_time_compare(now, slot->end) < 0;
}

gboolean
slot_is_past(const Slot *slot, GDateTime *now)
{
    if (!slot || !slot->end || !now) return FALSE;
    return g_date_time_compare(now, slot->end) >= 0;
}

gboolean
slot_is_pausa(const Slot *slot)
{
    if (!slot || !slot->materia) return FALSE;
    gchar *folded = g_utf8_casefold(slot->materia, -1);
    gboolean found = strstr(folded, "pausa") != NULL;
    g_free(folded);
    return found;
}

/* ------------------------------------------------------------ queries */

static GPtrArray *
sorted_copy_refs(GArray *slots)
{
    GPtrArray *arr = g_ptr_array_new();
    if (!slots) return arr;
    for (guint i = 0; i < slots->len; i++)
        g_ptr_array_add(arr, g_array_index(slots, Slot *, i));
    g_ptr_array_sort(arr, slot_compare);
    return arr;
}

Slot *
slots_current(GArray *slots, GDateTime *now)
{
    if (!slots || !now) return NULL;
    GPtrArray *sorted = sorted_copy_refs(slots);
    Slot *result = NULL;
    for (guint i = 0; i < sorted->len; i++) {
        Slot *s = g_ptr_array_index(sorted, i);
        if (slot_is_current(s, now)) { result = s; break; }
    }
    g_ptr_array_free(sorted, TRUE);
    return result;
}

Slot *
slots_next_after(GArray *slots, Slot *previous)
{
    if (!slots || !previous || !previous->end) return NULL;
    GPtrArray *sorted = sorted_copy_refs(slots);
    Slot *result = NULL;
    for (guint i = 0; i < sorted->len; i++) {
        Slot *s = g_ptr_array_index(sorted, i);
        if (g_date_time_compare(s->start, previous->end) >= 0) { result = s; break; }
    }
    g_ptr_array_free(sorted, TRUE);
    return result;
}

Slot *
slots_next(GArray *slots, GDateTime *now)
{
    if (!slots || !now) return NULL;
    Slot *current = slots_current(slots, now);
    if (current) return slots_next_after(slots, current);
    GPtrArray *sorted = sorted_copy_refs(slots);
    Slot *result = NULL;
    for (guint i = 0; i < sorted->len; i++) {
        Slot *s = g_ptr_array_index(sorted, i);
        if (g_date_time_compare(s->start, now) >= 0) { result = s; break; }
    }
    g_ptr_array_free(sorted, TRUE);
    return result;
}

GPtrArray *
slots_for_day(GArray *slots, GDateTime *day, gboolean show_past, GDateTime *now)
{
    GPtrArray *result = g_ptr_array_new();
    if (!slots || !day || !now) return result;
    gboolean is_today = g_date_time_get_year(day) == g_date_time_get_year(now) &&
                        g_date_time_get_month(day) == g_date_time_get_month(now) &&
                        g_date_time_get_day_of_month(day) == g_date_time_get_day_of_month(now);
    GPtrArray *sorted = sorted_copy_refs(slots);
    for (guint i = 0; i < sorted->len; i++) {
        Slot *s = g_ptr_array_index(sorted, i);
        if (g_date_time_get_year(s->start) != g_date_time_get_year(day) ||
            g_date_time_get_month(s->start) != g_date_time_get_month(day) ||
            g_date_time_get_day_of_month(s->start) != g_date_time_get_day_of_month(day))
            continue;
        if (is_today && !show_past && g_date_time_compare(s->end, now) <= 0)
            continue;
        g_ptr_array_add(result, s);
    }
    g_ptr_array_free(sorted, TRUE);
    return result;
}

GPtrArray *
slots_for_edit(GArray *slots, gboolean show_past, const gchar *search, GDateTime *now)
{
    GPtrArray *result = g_ptr_array_new();
    if (!slots || !now) return result;
    gchar *query = search ? g_utf8_casefold(search, -1) : g_strdup("");
    gchar *trimmed = g_strstrip(query);
    GPtrArray *sorted = sorted_copy_refs(slots);
    for (guint i = 0; i < sorted->len; i++) {
        Slot *s = g_ptr_array_index(sorted, i);
        if (!show_past && slot_is_past(s, now)) continue;
        if (trimmed[0] != '\0') {
            gchar *m = g_utf8_casefold(s->materia ? s->materia : "", -1);
            gchar *a = g_utf8_casefold(s->argomento ? s->argomento : "", -1);
            gboolean match = strstr(m, trimmed) != NULL || strstr(a, trimmed) != NULL;
            g_free(m);
            g_free(a);
            if (!match) continue;
        }
        g_ptr_array_add(result, s);
    }
    g_ptr_array_free(sorted, TRUE);
    g_free(query);
    return result;
}

Slot *
slots_find_overlap(GArray *slots, GDateTime *start, GDateTime *end, gint exclude_id)
{
    if (!slots || !start || !end) return NULL;
    if (g_date_time_compare(end, start) <= 0) return NULL;
    GPtrArray *sorted = sorted_copy_refs(slots);
    Slot *result = NULL;
    for (guint i = 0; i < sorted->len; i++) {
        Slot *s = g_ptr_array_index(sorted, i);
        if (s->id == exclude_id) continue;
        if (g_date_time_compare(start, s->end) < 0 &&
            g_date_time_compare(s->start, end) < 0) {
            result = s;
            break;
        }
    }
    g_ptr_array_free(sorted, TRUE);
    return result;
}

GDateTime *
slots_default_start(GArray *slots, GDateTime *now)
{
    if (!now) now = g_date_time_new_now_local();
    GDateTime *last_end = NULL;
    if (slots) {
        for (guint i = 0; i < slots->len; i++) {
            Slot *s = g_array_index(slots, Slot *, i);
            if (!last_end || g_date_time_compare(s->end, last_end) > 0)
                last_end = s->end;
        }
    }
    if (last_end && g_date_time_compare(last_end, now) > 0)
        return g_date_time_ref(last_end);
    GDateTime *truncated = g_date_time_new_local(g_date_time_get_year(now),
                                                 g_date_time_get_month(now),
                                                 g_date_time_get_day_of_month(now),
                                                 g_date_time_get_hour(now), 0, 0);
    GDateTime *next_hour = g_date_time_add_hours(truncated, 1);
    g_date_time_unref(truncated);
    return next_hour;
}

GPtrArray *
slots_existing_materie(GArray *slots)
{
    GPtrArray *result = g_ptr_array_new_with_free_func(g_free);
    if (!slots) return result;
    for (guint i = 0; i < slots->len; i++) {
        Slot *s = g_array_index(slots, Slot *, i);
        gchar *m = g_strstrip(g_strdup(s->materia ? s->materia : ""));
        if (m[0] == '\0') { g_free(m); continue; }
        gboolean seen = FALSE;
        for (guint j = 0; j < result->len && !seen; j++)
            seen = g_ascii_strcasecmp(g_ptr_array_index(result, j), m) == 0;
        if (seen) g_free(m); else g_ptr_array_add(result, m);
    }
    g_ptr_array_sort(result, (GCompareFunc) g_strcmp0);
    return result;
}

/* ------------------------------------------------------------ formatting */

static const gchar *const WEEKDAYS_IT[] = {
    "lunedì", "martedì", "mercoledì", "giovedì", "venerdì", "sabato", "domenica"
};
static const gchar *const MONTHS_IT[] = {
    "gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno",
    "luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre"
};
static const gchar *const WEEKDAYS_SHORT_IT[] = {
    "lun", "mar", "mer", "gio", "ven", "sab", "dom"
};
static const gchar *const MONTHS_SHORT_IT[] = {
    "gen", "feb", "mar", "apr", "mag", "giu", "lug", "ago", "set", "ott", "nov", "dic"
};

static const gchar *
weekday_it(GDateTime *dt, gboolean short_form)
{
    gint wd = g_date_time_get_day_of_week(dt); /* Mon=1..Sun=7 */
    if (wd < 1 || wd > 7) wd = 1;
    return short_form ? WEEKDAYS_SHORT_IT[wd - 1] : WEEKDAYS_IT[wd - 1];
}

static const gchar *
month_it(GDateTime *dt, gboolean short_form)
{
    gint m = g_date_time_get_month(dt);
    if (m < 1 || m > 12) m = 1;
    return short_form ? MONTHS_SHORT_IT[m - 1] : MONTHS_IT[m - 1];
}

static gchar *
capitalize_first(const gchar *s)
{
    if (!s || !*s) return g_strdup(s ? s : "");
    gunichar ch = g_utf8_get_char(s);
    gchar buf[8] = {0};
    g_unichar_to_utf8(g_unichar_toupper(ch), buf);
    return g_strdup_printf("%s%s", buf, g_utf8_next_char(s));
}

gchar *
slot_format_long_date(GDateTime *dt)
{
    if (!dt) return g_strdup("");
    return g_strdup_printf("%s %d %s %d",
                           weekday_it(dt, FALSE),
                           g_date_time_get_day_of_month(dt),
                           month_it(dt, FALSE),
                           g_date_time_get_year(dt));
}

gchar *
slot_format_day_heading(GDateTime *dt)
{
    gchar *long_date = slot_format_long_date(dt);
    gchar *result = capitalize_first(long_date);
    g_free(long_date);
    return result;
}

gchar *
slot_format_time_range(const Slot *slot)
{
    if (!slot || !slot->start || !slot->end) return g_strdup("");
    gchar *s = g_date_time_format(slot->start, "%H:%M");
    gchar *e = g_date_time_format(slot->end, "%H:%M");
    gchar *result = g_strdup_printf("%s - %s", s, e);
    g_free(s);
    g_free(e);
    return result;
}

gchar *
slot_format_datetime_it(GDateTime *dt)
{
    if (!dt) return g_strdup("");
    return g_strdup_printf("%s %d %s %02d:%02d",
                           weekday_it(dt, TRUE),
                           g_date_time_get_day_of_month(dt),
                           month_it(dt, TRUE),
                           g_date_time_get_hour(dt),
                           g_date_time_get_minute(dt));
}

gchar *
slot_format_duration_label(const Slot *slot)
{
    if (!slot || !slot->start || !slot->end) return g_strdup("");
    gint64 minutes = (gint64) (g_date_time_difference(slot->end, slot->start) / G_TIME_SPAN_MINUTE);
    if (minutes < 0) minutes = 0;
    if (minutes < 60) return g_strdup_printf("%" G_GINT64_FORMAT " min", minutes);
    gint64 h = minutes / 60, rest = minutes % 60;
    if (rest == 0) return g_strdup_printf("%" G_GINT64_FORMAT " h", h);
    return g_strdup_printf("%" G_GINT64_FORMAT " h %" G_GINT64_FORMAT " min", h, rest);
}

gchar *
slot_format_countdown(gint64 seconds)
{
    if (seconds < 0) seconds = 0;
    gint64 h = seconds / 3600;
    gint64 m = (seconds % 3600) / 60;
    gint64 s = seconds % 60;
    if (h > 0) return g_strdup_printf("%02" G_GINT64_FORMAT "h %02" G_GINT64_FORMAT "m %02" G_GINT64_FORMAT "s", h, m, s);
    if (m > 0) return g_strdup_printf("%02" G_GINT64_FORMAT "m %02" G_GINT64_FORMAT "s", m, s);
    return g_strdup_printf("%02" G_GINT64_FORMAT "s", s);
}
