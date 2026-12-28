#pragma once

#include <glib.h>

G_BEGIN_DECLS

/**
 * Result of checking GitHub for the latest published version of the client.
 * All strings are owned by the UpdateInfo and released by update_info_free().
 */
typedef struct {
    gchar *current_version;
    gchar *latest_version;   /* tag without a leading "v" */
    gchar *tag_name;         /* tag exactly as reported by GitHub */
    gchar *release_url;      /* page to open in the browser */
    gboolean update_available;
} UpdateInfo;

/** Returns the version this binary was compiled as. */
const gchar *update_current_version(void);

/**
 * Compares two version strings (semver-like, optional leading "v").
 * Returns <0, 0 or >0 like strcmp().
 */
gint update_check_compare_versions(const gchar *a, const gchar *b);

void update_info_free(UpdateInfo *info);

/**
 * Synchronous GitHub check (safe from a worker thread or a CLI mode).
 * Returns NULL and sets *error on failure. Free the result with
 * update_info_free().
 */
UpdateInfo *update_check_fetch_sync(gchar **error);

/** Callback invoked on the main context; info is borrowed and may be NULL. */
typedef void (*UpdateCheckCallback)(const UpdateInfo *info, const gchar *error,
                                    gpointer user_data);

/** Runs the GitHub check on a worker thread. */
void update_check_async(UpdateCheckCallback callback, gpointer user_data);

G_END_DECLS
