#include "chime.h"

#include <canberra.h>

typedef enum {
    CHIME_PHASE_BEFORE = 0,
    CHIME_PHASE_CURRENT,
    CHIME_PHASE_PAST,
} ChimeSlotPhase;

typedef struct {
    gint64 start_unix;
    gint64 end_unix;
    ChimeSlotPhase phase;
    gboolean seen;
} ChimeSlotRecord;

typedef struct {
    ca_context *ca;
    GHashTable *slots; /* slot id -> ChimeSlotRecord* */
} ChimeState;

static ChimeSlotPhase
chime_slot_phase(Slot *slot, GDateTime *now)
{
    if (g_date_time_compare(now, slot->end) >= 0)
        return CHIME_PHASE_PAST;
    if (g_date_time_compare(now, slot->start) >= 0)
        return CHIME_PHASE_CURRENT;
    return CHIME_PHASE_BEFORE;
}

static void
chime_play(App *app, gboolean beginning)
{
    ChimeState *st = app->chime_state;
    if (st && st->ca) {
        int rc = ca_context_play(
            st->ca, 0,
            CA_PROP_EVENT_ID, "complete",
            CA_PROP_EVENT_DESCRIPTION,
            beginning ? "Inizio blocco" : "Fine blocco",
            CA_PROP_MEDIA_ROLE, "event",
            NULL);
        if (rc == CA_SUCCESS)
            return;
    }

    GdkDisplay *display = gdk_display_get_default();
    if (display)
        gdk_display_beep(display);
}

void
app_chime_init(App *app)
{
    if (!app || app->chime_state) return;

    ChimeState *st = g_new0(ChimeState, 1);
    st->slots = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, g_free);

    if (ca_context_create(&st->ca) == CA_SUCCESS) {
        ca_context_change_props(
            st->ca,
            CA_PROP_APPLICATION_NAME, "Piano di studio",
            CA_PROP_APPLICATION_ID, "net.ccond.pianostudio",
            CA_PROP_APPLICATION_ICON_NAME, "net.ccond.pianostudio",
            NULL);
    } else {
        st->ca = NULL;
    }

    app->chime_state = st;
}

void
app_chime_reset(App *app)
{
    if (!app || !app->chime_state) return;
    ChimeState *st = app->chime_state;
    g_hash_table_remove_all(st->slots);
}

void
app_chime_check(App *app, GDateTime *now)
{
    if (!app || !now) return;
    app_chime_init(app);
    ChimeState *st = app->chime_state;
    if (!st) return;

    if (!app->logged_in || !app->slots) {
        g_hash_table_remove_all(st->slots);
        return;
    }

    GHashTableIter iter;
    gpointer key, value;
    g_hash_table_iter_init(&iter, st->slots);
    while (g_hash_table_iter_next(&iter, &key, &value))
        ((ChimeSlotRecord *) value)->seen = FALSE;

    gboolean should_chime = FALSE;
    gboolean beginning = FALSE;

    for (guint i = 0; i < app->slots->len; i++) {
        Slot *slot = g_array_index(app->slots, Slot *, i);
        if (!slot || !slot->start || !slot->end) continue;

        key = GUINT_TO_POINTER((guint) slot->id);
        gint64 start_unix = g_date_time_to_unix(slot->start);
        gint64 end_unix = g_date_time_to_unix(slot->end);
        ChimeSlotPhase phase = chime_slot_phase(slot, now);

        ChimeSlotRecord *rec = g_hash_table_lookup(st->slots, key);
        if (!rec) {
            /* First time we see this slot: record its phase without chiming so
               opening the client in the middle of a block stays silent. */
            rec = g_new0(ChimeSlotRecord, 1);
            rec->start_unix = start_unix;
            rec->end_unix = end_unix;
            rec->phase = phase;
            rec->seen = TRUE;
            g_hash_table_insert(st->slots, key, rec);
            continue;
        }

        if (rec->start_unix != start_unix || rec->end_unix != end_unix) {
            /* Slot was edited: treat its new timing as a fresh baseline. */
            rec->start_unix = start_unix;
            rec->end_unix = end_unix;
            rec->phase = phase;
            rec->seen = TRUE;
            continue;
        }

        if (rec->phase == CHIME_PHASE_BEFORE &&
            (phase == CHIME_PHASE_CURRENT || phase == CHIME_PHASE_PAST)) {
            should_chime = TRUE;
            beginning = phase == CHIME_PHASE_CURRENT;
        } else if (rec->phase == CHIME_PHASE_CURRENT &&
                   phase == CHIME_PHASE_PAST) {
            should_chime = TRUE;
            beginning = FALSE;
        }

        rec->phase = phase;
        rec->seen = TRUE;
    }

    g_hash_table_iter_init(&iter, st->slots);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
        ChimeSlotRecord *rec = value;
        if (!rec->seen)
            g_hash_table_iter_remove(&iter);
    }

    if (should_chime)
        chime_play(app, beginning);
}

void
app_chime_cleanup(App *app)
{
    if (!app || !app->chime_state) return;
    ChimeState *st = app->chime_state;
    if (st->ca)
        ca_context_destroy(st->ca);
    g_hash_table_destroy(st->slots);
    g_free(st);
    app->chime_state = NULL;
}
