#pragma once

#include <glib.h>

G_BEGIN_DECLS

/**
 * A study slot. start/end are naive local wall-clock times, matching the
 * server (which stores DateTime values from pianostudio.json such as
 * "2026-12-21T16:00:00" with no timezone) and the web client, which parses
 * those values as local time in the browser.
 */
typedef struct {
    gint id;
    GDateTime *start; /* local, naive wall clock */
    GDateTime *end;   /* local, naive wall clock */
    gchar *materia;
    gchar *argomento;
} Slot;

Slot *slot_new(gint id, GDateTime *start, GDateTime *end,
               const gchar *materia, const gchar *argomento);
void slot_free(Slot *slot);
Slot *slot_copy(Slot *slot);

/** GArray of Slot* owned by the caller. The slots are sorted by start, then id. */
void slots_sort(GArray *slots);
void slots_free(GArray *slots);

/* Parsing / formatting of the wire format "YYYY-MM-DDTHH:MM:SS" (naive). */
gboolean slot_parse_datetime(const gchar *text, GDateTime **out);
gchar *slot_format_datetime(GDateTime *dt);

/* Strict editor field parsing: "YYYY-MM-DD" and "HH:MM" (24h). */
gboolean slot_parse_date(const gchar *text, GDateTime **out_date_only);
gboolean slot_parse_time(const gchar *text, gint *hour, gint *minute);
gboolean slot_parse_fields(const gchar *date_text, const gchar *time_text, GDateTime **out);

gboolean slot_is_current(const Slot *slot, GDateTime *now);
gboolean slot_is_past(const Slot *slot, GDateTime *now);
gboolean slot_is_pausa(const Slot *slot);

/** Borrowed results (no ownership transfer), sorted by start then id. */
Slot *slots_current(GArray *slots, GDateTime *now);
Slot *slots_next(GArray *slots, GDateTime *now);
Slot *slots_next_after(GArray *slots, Slot *previous);
GPtrArray *slots_for_day(GArray *slots, GDateTime *day, gboolean show_past, GDateTime *now);
GPtrArray *slots_for_edit(GArray *slots, gboolean show_past, const gchar *search, GDateTime *now);
Slot *slots_find_overlap(GArray *slots, GDateTime *start, GDateTime *end, gint exclude_id);

/** Default start for a new slot: after the last future slot, else next round hour. */
GDateTime *slots_default_start(GArray *slots, GDateTime *now);

/** Distinct, non-empty materie, sorted (it-IT-ish, case-insensitive). */
GPtrArray *slots_existing_materie(GArray *slots);

/* Italian formatting helpers (deterministic, independent of system locale). */
gchar *slot_format_long_date(GDateTime *dt);    /* "domenica 21 dicembre 2026" */
gchar *slot_format_day_heading(GDateTime *dt);  /* "Domenica 21 dicembre 2026" */
gchar *slot_format_time_range(const Slot *slot);      /* "16:00 - 17:00" */
gchar *slot_format_datetime_it(GDateTime *dt);  /* "dom 21 dic 16:00" */
gchar *slot_format_duration_label(const Slot *slot);  /* "45 min", "1 h 30 min" */
gchar *slot_format_countdown(gint64 seconds);         /* "01h 05m 00s" */

G_END_DECLS
