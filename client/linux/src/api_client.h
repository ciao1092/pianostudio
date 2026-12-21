#pragma once

#include <glib.h>

G_BEGIN_DECLS

#define API_DEFAULT_BASE_URL "https://ccond.net/pianostudio/"
#define API_COOKIE_NAME "pianostudio-auth"

typedef enum {
    API_GET,
    API_POST,
} ApiMethod;

typedef struct {
    gchar *base_url;    /* normalized, with trailing '/' */
    gchar *cookie;      /* "pianostudio-auth=<value>" or NULL */
} ApiClient;

/**
 * One HTTP round-trip result. `body` is the response text (may be empty),
 * `set_cookie` is the raw pianostudio-auth cookie value when the server
 * issued one, `error` is a human readable message on transport failure.
 */
typedef struct {
    gint status;          /* HTTP status, 0 on transport error */
    gchar *body;
    gchar *set_cookie;    /* assembled "name=value[; name=value...]" auth
                             cookie(s) incl. ASP.NET chunks, or NULL */
    gchar *error;
} ApiResult;

typedef void (*ApiCallback)(ApiResult *result, gpointer user_data);

void api_client_init(ApiClient *api, const gchar *base_url);
void api_client_clear(ApiClient *api);
void api_client_set_base_url(ApiClient *api, const gchar *base_url);
gchar *api_normalize_base_url(const gchar *base_url);
gchar *api_url(const ApiClient *api, const gchar *relative_path);

/**
 * Extracts a usable "pianostudio-auth=<value>" cookie string from pasted
 * text: a bare cookie value, a "pianostudio-auth=…" pair, or a full
 * Cookie header. Returns NULL when no plausible value is found.
 */
gchar *api_extract_auth_cookie(const gchar *text);

/** Synchronous request (call from a worker thread or --probe mode). */
ApiResult *api_perform(ApiClient *api, ApiMethod method, const gchar *path, const gchar *json_body);

/** Asynchronous request: runs on a worker thread, callback fires on the main context. */
void api_perform_async(ApiClient *api, ApiMethod method, const gchar *path,
                       const gchar *json_body, ApiCallback callback, gpointer user_data);

void api_result_free(ApiResult *result);

/* ---- payload builders (JSON strings owned by the caller) ---- */
gchar *api_build_login_json(const gchar *username, const gchar *password);
gchar *api_build_update_json(gint id, const gchar *start_iso, const gchar *end_iso,
                             const gchar *materia, const gchar *argomento, gboolean deleted);

G_END_DECLS
