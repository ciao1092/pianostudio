#include "config.h"
#include "api_client.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

static gchar *
config_dir(void)
{
    const gchar *xdg = g_getenv("XDG_CONFIG_HOME");
    gchar *root = (xdg && xdg[0] != '\0')
        ? g_strdup(xdg)
        : g_build_filename(g_get_home_dir(), ".config", NULL);
    gchar *dir = g_build_filename(root, "pianostudio-client", NULL);
    g_free(root);
    return dir;
}

gchar *
config_file_path(void)
{
    gchar *dir = config_dir();
    gchar *path = g_build_filename(dir, "config.ini", NULL);
    g_free(dir);
    return path;
}

void
config_init_defaults(Config *cfg)
{
    memset(cfg, 0, sizeof *cfg);
    cfg->base_url = g_strdup(API_DEFAULT_BASE_URL);
    cfg->username = g_strdup("admin");
    cfg->show_past = FALSE;
}

void
config_clear(Config *cfg)
{
    if (!cfg) return;
    g_free(cfg->base_url);
    g_free(cfg->username);
    g_free(cfg->auth_cookie);
    g_free(cfg->password);
    memset(cfg, 0, sizeof *cfg);
}

static gchar *
key_string(GKeyFile *kf, const gchar *group, const gchar *key, const gchar *fallback)
{
    GError *error = NULL;
    gchar *value = g_key_file_get_string(kf, group, key, &error);
    if (error || !value || value[0] == '\0') {
        g_clear_error(&error);
        g_free(value);
        return g_strdup(fallback);
    }
    return value;
}

void
config_load(Config *cfg)
{
    config_init_defaults(cfg);

    gchar *path = config_file_path();
    GKeyFile *kf = g_key_file_new();
    GError *error = NULL;
    if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, &error)) {
        g_free(cfg->base_url);
        cfg->base_url = key_string(kf, "server", "base_url", API_DEFAULT_BASE_URL);
        g_free(cfg->username);
        cfg->username = key_string(kf, "server", "username", "admin");
        g_free(cfg->auth_cookie);
        cfg->auth_cookie = key_string(kf, "session", "cookie", NULL);
        g_free(cfg->password);
        cfg->password = key_string(kf, "session", "password", NULL);
        cfg->remember_credentials =
            g_key_file_get_boolean(kf, "session", "remember", &error);
        g_clear_error(&error);
        cfg->show_past = g_key_file_get_boolean(kf, "view", "show_past", &error);
        g_clear_error(&error);
        if (!cfg->remember_credentials) {
            g_clear_pointer(&cfg->password, g_free);
        }
    }
    g_clear_error(&error);
    g_key_file_free(kf);
    g_free(path);
}

void
config_save(const Config *cfg)
{
    if (!cfg) return;
    gchar *dir = config_dir();
    g_mkdir_with_parents(dir, 0700);

    GKeyFile *kf = g_key_file_new();
    g_key_file_set_string(kf, "server", "base_url", cfg->base_url ? cfg->base_url : API_DEFAULT_BASE_URL);
    g_key_file_set_string(kf, "server", "username", cfg->username ? cfg->username : "admin");
    if (cfg->auth_cookie && cfg->auth_cookie[0] != '\0')
        g_key_file_set_string(kf, "session", "cookie", cfg->auth_cookie);
    if (cfg->remember_credentials && cfg->password)
        g_key_file_set_string(kf, "session", "password", cfg->password);
    g_key_file_set_boolean(kf, "session", "remember", cfg->remember_credentials);
    g_key_file_set_boolean(kf, "view", "show_past", cfg->show_past);

    gsize length = 0;
    gchar *data = g_key_file_to_data(kf, &length, NULL);
    g_key_file_free(kf);

    gchar *path = g_build_filename(dir, "config.ini", NULL);
    /* Write with 0600 from the start: the file may hold cookie/password. */
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        const gchar *p = data;
        gsize remaining = length;
        while (remaining > 0) {
            ssize_t written = write(fd, p, remaining);
            if (written <= 0) break;
            p += written;
            remaining -= (gsize) written;
        }
        close(fd);
        chmod(path, 0600);
    }
    g_free(data);
    g_free(path);
    g_free(dir);
}
