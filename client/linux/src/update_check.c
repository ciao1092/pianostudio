#include "update_check.h"

#include "build_config.h"

#include <ctype.h>
#include <string.h>

#include <curl/curl.h>
#include <json-glib/json-glib.h>

#ifndef PIANOSTUDIO_VERSION
#define PIANOSTUDIO_VERSION "0.0.0"
#endif

#define UPDATE_GITHUB_REPO "ciao1092/pianostudio"
#define UPDATE_RELEASES_LATEST_URL \
    "https://api.github.com/repos/" UPDATE_GITHUB_REPO "/releases/latest"
#define UPDATE_TAGS_URL \
    "https://api.github.com/repos/" UPDATE_GITHUB_REPO "/tags?per_page=100"
#define UPDATE_REPO_URL "https://github.com/" UPDATE_GITHUB_REPO

/* ------------------------------------------------------------ versions */

const gchar *
update_current_version(void)
{
    return PIANOSTUDIO_VERSION;
}

static const gchar *
skip_version_prefix(const gchar *version)
{
    if (!version) return "";
    const gchar *p = version;
    while (g_ascii_isspace(*p)) p++;
    if ((p[0] == 'v' || p[0] == 'V') && g_ascii_isdigit(p[1]))
        p++;
    return p;
}

static gchar *
version_core(const gchar *version)
{
    const gchar *p = skip_version_prefix(version);
    const gchar *end = p;
    while (*end && *end != '-' && *end != '+')
        end++;
    return g_strndup(p, (gsize) (end - p));
}

static gchar *
version_prerelease(const gchar *version)
{
    const gchar *p = skip_version_prefix(version);
    const gchar *dash = strchr(p, '-');
    if (!dash) return NULL;
    const gchar *end = dash + 1;
    while (*end && *end != '+')
        end++;
    if (end == dash + 1) return NULL;
    return g_strndup(dash + 1, (gsize) (end - (dash + 1)));
}

static gint
compare_numeric_component(const gchar *a, const gchar *b)
{
    gchar *end_a = NULL, *end_b = NULL;
    gint64 na = g_ascii_strtoll(a, &end_a, 10);
    gint64 nb = g_ascii_strtoll(b, &end_b, 10);
    if (na < nb) return -1;
    if (na > nb) return 1;
    return 0;
}

/* Semver-style prerelease comparison (numeric identifiers sort before
   alphanumeric ones, fewer identifiers sort first when prefixes match). */
static gint
compare_prerelease(const gchar *a, const gchar *b)
{
    if (!a && !b) return 0;
    if (!a) return 1;  /* 1.0.0 > 1.0.0-rc1 */
    if (!b) return -1;

    gchar **pa = g_strsplit(a, ".", -1);
    gchar **pb = g_strsplit(b, ".", -1);
    gint result = 0;
    guint n = MAX(g_strv_length(pa), g_strv_length(pb));
    for (guint i = 0; i < n; i++) {
        const gchar *ia = pa[i];
        const gchar *ib = pb[i];
        if (!ia) { result = -1; break; }
        if (!ib) { result = 1; break; }

        gboolean na = ia[0] != '\0';
        gboolean nb = ib[0] != '\0';
        for (const gchar *p = ia; *p; p++)
            if (!g_ascii_isdigit(*p)) { na = FALSE; break; }
        for (const gchar *p = ib; *p; p++)
            if (!g_ascii_isdigit(*p)) { nb = FALSE; break; }

        if (na && nb) {
            result = compare_numeric_component(ia, ib);
        } else if (na != nb) {
            result = na ? -1 : 1;
        } else {
            result = strcmp(ia, ib);
            result = result < 0 ? -1 : (result > 0 ? 1 : 0);
        }
        if (result != 0) break;
    }
    g_strfreev(pa);
    g_strfreev(pb);
    return result;
}

gint
update_check_compare_versions(const gchar *a, const gchar *b)
{
    gchar *core_a = version_core(a);
    gchar *core_b = version_core(b);
    gchar **pa = g_strsplit(core_a, ".", -1);
    gchar **pb = g_strsplit(core_b, ".", -1);
    gint result = 0;
    guint n = MAX(g_strv_length(pa), g_strv_length(pb));
    for (guint i = 0; i < n; i++) {
        const gchar *ia = pa[i] ? pa[i] : "0";
        const gchar *ib = pb[i] ? pb[i] : "0";
        result = compare_numeric_component(ia, ib);
        if (result != 0) break;
    }
    g_strfreev(pa);
    g_strfreev(pb);
    g_free(core_a);
    g_free(core_b);

    if (result != 0) return result;
    gchar *pre_a = version_prerelease(a);
    gchar *pre_b = version_prerelease(b);
    result = compare_prerelease(pre_a, pre_b);
    g_free(pre_a);
    g_free(pre_b);
    return result;
}

static gchar *
normalized_version(const gchar *tag)
{
    const gchar *p = skip_version_prefix(tag);
    return g_strdup(p);
}

void
update_info_free(UpdateInfo *info)
{
    if (!info) return;
    g_free(info->current_version);
    g_free(info->latest_version);
    g_free(info->tag_name);
    g_free(info->release_url);
    g_free(info);
}

/* ------------------------------------------------------------ http */

typedef struct {
    GString *body;
} HttpSink;

static size_t
http_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    HttpSink *sink = userdata;
    g_string_append_len(sink->body, ptr, (gssize) (size * nmemb));
    return size * nmemb;
}

static gchar *
github_get(const gchar *url, gint *status_out, gchar **error_out)
{
    *status_out = 0;
    *error_out = NULL;

    CURL *curl = curl_easy_init();
    if (!curl) {
        *error_out = g_strdup("Impossibile inizializzare la connessione di rete.");
        return NULL;
    }

    HttpSink sink = { .body = g_string_new(NULL) };
    struct curl_slist *headers = NULL;
    headers = curl_slist_append(headers, "Accept: application/vnd.github+json");
    headers = curl_slist_append(headers, "X-GitHub-Api-Version: 2022-11-28");

    gchar *user_agent = g_strdup_printf("pianostudio-client/%s", update_current_version());
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, user_agent);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, http_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 3L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);

    CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        *error_out = g_strdup_printf("Impossibile contattare GitHub (%s).",
                                     curl_easy_strerror(rc));
        g_string_free(sink.body, TRUE);
        sink.body = NULL;
    } else {
        long code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        *status_out = (gint) code;
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    g_free(user_agent);
    if (!sink.body) return NULL;
    return g_string_free(sink.body, FALSE);
}

/* ------------------------------------------------------------ parsing */

static UpdateInfo *
build_info(const gchar *tag_name, const gchar *url)
{
    if (!tag_name || tag_name[0] == '\0') return NULL;

    UpdateInfo *info = g_new0(UpdateInfo, 1);
    info->current_version = g_strdup(update_current_version());
    info->tag_name = g_strdup(tag_name);
    info->latest_version = normalized_version(tag_name);
    if (url && url[0] != '\0')
        info->release_url = g_strdup(url);
    else {
        gchar *escaped = g_uri_escape_string(tag_name, NULL, FALSE);
        info->release_url = g_strdup_printf(UPDATE_REPO_URL "/releases/tag/%s", escaped);
        g_free(escaped);
    }
    info->update_available =
        update_check_compare_versions(info->latest_version,
                                      info->current_version) > 0;
    return info;
}

static JsonNode *
parse_json(const gchar *body, gchar **error)
{
    JsonParser *parser = json_parser_new();
    GError *gerror = NULL;
    if (!json_parser_load_from_data(parser, body ? body : "", -1, &gerror)) {
        *error = g_strdup_printf("Risposta di GitHub non valida (%s).",
                                 gerror->message);
        g_clear_error(&gerror);
        g_object_unref(parser);
        return NULL;
    }
    JsonNode *root = json_node_copy(json_parser_get_root(parser));
    g_object_unref(parser);
    return root;
}

static UpdateInfo *
parse_latest_release(const gchar *body, gchar **error)
{
    JsonNode *root = parse_json(body, error);
    if (!root) return NULL;
    if (!JSON_NODE_HOLDS_OBJECT(root)) {
        *error = g_strdup("Risposta di GitHub non valida.");
        json_node_free(root);
        return NULL;
    }

    JsonObject *obj = json_node_get_object(root);
    const gchar *tag = json_object_has_member(obj, "tag_name")
        ? json_object_get_string_member(obj, "tag_name") : NULL;
    const gchar *url = json_object_has_member(obj, "html_url")
        ? json_object_get_string_member(obj, "html_url") : NULL;
    if (!tag || tag[0] == '\0') {
        *error = g_strdup("La release di GitHub non contiene un numero di versione.");
        json_node_free(root);
        return NULL;
    }

    UpdateInfo *info = build_info(tag, url);
    if (!info) *error = g_strdup("La release di GitHub non contiene un numero di versione.");
    json_node_free(root);
    return info;
}

static UpdateInfo *
parse_latest_tag(const gchar *body, gchar **error)
{
    JsonNode *root = parse_json(body, error);
    if (!root) return NULL;
    if (!JSON_NODE_HOLDS_ARRAY(root)) {
        *error = g_strdup("Risposta di GitHub non valida.");
        json_node_free(root);
        return NULL;
    }

    JsonArray *array = json_node_get_array(root);
    const gchar *best_tag = NULL;
    guint len = json_array_get_length(array);
    for (guint i = 0; i < len; i++) {
        JsonObject *obj = json_array_get_object_element(array, i);
        if (!obj || !json_object_has_member(obj, "name")) continue;
        const gchar *name = json_object_get_string_member(obj, "name");
        if (!name || name[0] == '\0') continue;
        if (!best_tag || update_check_compare_versions(name, best_tag) > 0)
            best_tag = name;
    }

    if (!best_tag) {
        *error = g_strdup("Nessuna release trovata su GitHub.");
        json_node_free(root);
        return NULL;
    }

    gchar *escaped = g_uri_escape_string(best_tag, NULL, FALSE);
    gchar *url = g_strdup_printf(UPDATE_REPO_URL "/tree/%s", escaped);
    g_free(escaped);
    UpdateInfo *info = build_info(best_tag, url);
    g_free(url);
    if (!info) *error = g_strdup("Nessuna release trovata su GitHub.");
    json_node_free(root);
    return info;
}

UpdateInfo *
update_check_fetch_sync(gchar **error)
{
    gchar *local_error = NULL;
    if (error) *error = NULL;

    const gchar *env_url = g_getenv("PIANOSTUDIO_UPDATE_URL");
    gboolean override = env_url && env_url[0] != '\0';
    const gchar *latest_url = override ? env_url : UPDATE_RELEASES_LATEST_URL;

    gint status = 0;
    gchar *body = github_get(latest_url, &status, &local_error);
    if (local_error) goto fail;

    if (status == 200) {
        UpdateInfo *info = parse_latest_release(body, &local_error);
        g_free(body);
        if (!info) goto fail;
        return info;
    }
    g_free(body);

    /* Some repositories publish only git tags (no GitHub Release). Fall
       back to the tags API when the override is not in use. */
    if (!override && status == 404) {
        body = github_get(UPDATE_TAGS_URL, &status, &local_error);
        if (local_error) goto fail;
        if (status != 200) {
            local_error = g_strdup_printf("GitHub ha restituito HTTP %d.", status);
            g_free(body);
            goto fail;
        }
        UpdateInfo *info = parse_latest_tag(body, &local_error);
        g_free(body);
        if (!info) goto fail;
        return info;
    }

    local_error = g_strdup_printf("GitHub ha restituito HTTP %d.", status);
    goto fail;

fail:
    if (error)
        *error = local_error;
    else
        g_free(local_error);
    return NULL;
}

/* ------------------------------------------------------------ async */

typedef struct {
    UpdateInfo *info;
    gchar *error;
} UpdateOutcome;

static void
update_outcome_free(UpdateOutcome *outcome)
{
    if (!outcome) return;
    update_info_free(outcome->info);
    g_free(outcome->error);
    g_free(outcome);
}

typedef struct {
    UpdateCheckCallback callback;
    gpointer user_data;
    GTask *task;
} UpdateCheckCtx;

static void
update_check_ctx_free(UpdateCheckCtx *ctx)
{
    g_free(ctx);
}

static void
update_check_thread(GTask *task, gpointer source_object, gpointer task_data,
                    GCancellable *cancellable)
{
    (void) source_object;
    (void) task_data;
    (void) cancellable;

    UpdateOutcome *outcome = g_new0(UpdateOutcome, 1);
    outcome->info = update_check_fetch_sync(&outcome->error);
    g_task_return_pointer(task, outcome, (GDestroyNotify) update_outcome_free);
}

static void
update_check_done(GObject *source_object, GAsyncResult *result, gpointer user_data)
{
    (void) source_object;
    (void) result;
    UpdateCheckCtx *ctx = user_data;
    UpdateOutcome *outcome = g_task_propagate_pointer(ctx->task, NULL);
    if (ctx->callback)
        ctx->callback(outcome ? outcome->info : NULL,
                      outcome ? outcome->error : "Controllo aggiornamenti non riuscito.",
                      ctx->user_data);
    update_outcome_free(outcome);
    /* Finalizing the task runs its task-data destroy notify, which frees
       ctx; do not touch ctx after this. */
    g_object_unref(ctx->task);
}

void
update_check_async(UpdateCheckCallback callback, gpointer user_data)
{
    UpdateCheckCtx *ctx = g_new0(UpdateCheckCtx, 1);
    ctx->callback = callback;
    ctx->user_data = user_data;

    GTask *task = g_task_new(NULL, NULL, update_check_done, ctx);
    ctx->task = g_object_ref(task);
    g_task_set_task_data(task, ctx, (GDestroyNotify) update_check_ctx_free);
    g_task_set_return_on_cancel(task, FALSE);
    g_task_run_in_thread(task, update_check_thread);
    g_object_unref(task);
}
