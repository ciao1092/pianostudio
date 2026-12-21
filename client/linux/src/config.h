#pragma once

#include <glib.h>

G_BEGIN_DECLS

/**
 * Persisted settings in $XDG_CONFIG_HOME/pianostudio-client/config.ini
 * (fallback ~/.config/pianostudio-client/config.ini).
 *
 * The file is written with 0600 permissions because it can contain the
 * session cookie and, only when the user ticks "Ricorda accesso", the PIN.
 */
typedef struct {
    gchar *base_url;       /* default https://ccond.net/pianostudio/ */
    gchar *username;       /* default "admin" (web login hides this field) */
    gchar *auth_cookie;    /* "pianostudio-auth=<value>" or NULL */
    gchar *password;       /* PIN, only when remember_credentials */
    gboolean remember_credentials;
    gboolean show_past;
} Config;

void config_init_defaults(Config *cfg);
void config_clear(Config *cfg);

/** Loads settings if present; missing/corrupt values fall back to defaults. */
void config_load(Config *cfg);
void config_save(const Config *cfg);

/** Absolute path of the config file (for diagnostics). */
gchar *config_file_path(void);

G_END_DECLS
