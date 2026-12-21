#include "api_client.h"

#include <ctype.h>
#include <string.h>

#include <curl/curl.h>
#include <json-glib/json-glib.h>

/* ------------------------------------------------------------ urls */

gchar *
api_normalize_base_url(const gchar *base_url)
{
    gchar *url = g_strstrip(g_strdup(base_url && base_url[0] ? base_url : API_DEFAULT_BASE_URL));
    gsize len = strlen(url);
    if (len == 0 || url[len - 1] != '/') {
        gchar *with_slash = g_strconcat(url, "/", NULL);
        g_free(url);
        url = with_slash;
    }
    return url;
}

void
api_client_init(ApiClient *api, const gchar *base_url)
{
    memset(api, 0, sizeof *api);
    api->base_url = api_normalize_base_url(base_url);
    api->cookie = NULL;
}

void
api_client_clear(ApiClient *api)
{
    if (!api) return;
    g_free(api->base_url);
    g_free(api->cookie);
    memset(api, 0, sizeof *api);
}

void
api_client_set_base_url(ApiClient *api, const gchar *base_url)
{
    g_free(api->base_url);
    api->base_url = api_normalize_base_url(base_url);
}

gchar *
api_url(const ApiClient *api, const gchar *relative_path)
{
    const gchar *path = relative_path ? relative_path : "";
    while (*path == '/') path++;
    return g_strconcat(api->base_url ? api->base_url : API_DEFAULT_BASE_URL, path, NULL);
}

/* Extracts the token after `marker` up to the usual Cookie separators. */
static gchar *
extract_cookie_token(const gchar *text, const gchar *marker)
{
    const gchar *start = strstr(text, marker);
    if (!start) return NULL;
    start += strlen(marker);
    if (*start == '"') start++; /* quoted value: skip opening quote */
    const gchar *end = start;
    while (*end && *end != ';' && *end != ',' && *end != '"' &&
           *end != ' ' && *end != '\t' && *end != '\r' && *end != '\n')
        end++;
    return g_strndup(start, end - start);
}

gchar *
api_extract_auth_cookie(const gchar *text)
{
    if (!text) return NULL;

    gchar *value = extract_cookie_token(text, API_COOKIE_NAME "=");

    if (value && g_str_has_prefix(value, "chunks-")) {
        /* ASP.NET chunked cookie: the main value is just "chunks-<n>";
           the ticket continues in <name>C1 .. <name>Cn, which must all
           be present in the pasted text (e.g. copied from DevTools). */
        gint chunks = atoi(value + strlen("chunks-"));
        if (chunks <= 0 || chunks > 20) {
            g_free(value);
            return NULL;
        }
        GString *joined = g_string_new(NULL);
        g_string_printf(joined, "%s=%s", API_COOKIE_NAME, value);
        g_free(value);
        for (gint i = 1; i <= chunks; i++) {
            gchar *chunk_marker = g_strdup_printf("%sC%d=", API_COOKIE_NAME, i);
            gchar *chunk_value = extract_cookie_token(text, chunk_marker);
            g_free(chunk_marker);
            if (!chunk_value || chunk_value[0] == '\0' || strlen(chunk_value) < 4) {
                g_free(chunk_value);
                g_string_free(joined, TRUE);
                return NULL;
            }
            g_string_append_printf(joined, "; %sC%d=%s", API_COOKIE_NAME, i, chunk_value);
            g_free(chunk_value);
        }
        return g_string_free(joined, FALSE);
    }

    if (!value) {
        /* Bare value pasted from DevTools: a single token without
           '=', ';' or whitespace (otherwise it is some other cookie). */
        gchar *trimmed = g_strstrip(g_strdup(text));
        if (trimmed[0] != '\0' && !strchr(trimmed, '=') && !strchr(trimmed, ';') &&
            !strchr(trimmed, ' ') && !strchr(trimmed, '\t') &&
            !strchr(trimmed, '\r') && !strchr(trimmed, '\n'))
            value = g_strdup(trimmed);
        g_free(trimmed);
        if (!value) return NULL;
    }

    gchar *cleaned = g_strstrip(value);
    if (strlen(cleaned) < 10) {
        g_free(value);
        return NULL;
    }
    gchar *result = g_strconcat(API_COOKIE_NAME "=", cleaned, NULL);
    g_free(value);
    return result;
}

/* ------------------------------------------------------------ transport */

typedef struct {
    GString *buffer;
    /* Captured "name=value" pairs for pianostudio-auth and its ASP.NET
       chunks (pianostudio-authC1, C2, ...), in arrival order. */
    GPtrArray *auth_cookies;
} CurlSink;

static size_t
write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    CurlSink *sink = userdata;
    g_string_append_len(sink->buffer, ptr, size * nmemb);
    return size * nmemb;
}

static gboolean
starts_with_ci(const gchar *str, const gchar *prefix)
{
    gsize n = strlen(prefix);
    for (gsize i = 0; i < n; i++) {
        if (tolower((unsigned char) str[i]) != tolower((unsigned char) prefix[i]))
            return FALSE;
    }
    return TRUE;
}

static gboolean
is_auth_cookie_name(const gchar *name)
{
    if (strcmp(name, API_COOKIE_NAME) == 0) return TRUE;
    /* Chunked cookies: <name>C1, <name>C2, ... (ASP.NET Core splits
       tickets larger than ~4K into chunks; the main cookie then holds
       only "chunks-<n>" and the ticket is the concatenation of C1..Cn). */
    gsize base_len = strlen(API_COOKIE_NAME);
    if (strncmp(name, API_COOKIE_NAME, base_len) != 0) return FALSE;
    if (name[base_len] != 'C' || name[base_len + 1] == '\0') return FALSE;
    for (const gchar *p = name + base_len + 1; *p; p++)
        if (!g_ascii_isdigit(*p)) return FALSE;
    return TRUE;
}

static gint
auth_cookie_chunk_index(const gchar *pair)
{
    const gchar *eq = strchr(pair, '=');
    gsize name_len = eq ? (gsize) (eq - pair) : strlen(pair);
    gsize base_len = strlen(API_COOKIE_NAME);
    if (name_len == base_len) return 0; /* main cookie first */
    return atoi(pair + base_len + 1);
}

static gint
auth_cookie_compare(gconstpointer a, gconstpointer b)
{
    gint ia = auth_cookie_chunk_index(*(gchar *const *) a);
    gint ib = auth_cookie_chunk_index(*(gchar *const *) b);
    return ia < ib ? -1 : (ia > ib ? 1 : 0);
}

static size_t
header_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    CurlSink *sink = userdata;
    gsize total = size * nmemb;
    gchar *line = g_strndup(ptr, total);
    gchar *trimmed = g_strstrip(line);

    if (starts_with_ci(trimmed, "set-cookie:")) {
        gchar *rest = trimmed + strlen("set-cookie:");
        while (*rest == ' ' || *rest == '\t') rest++;
        gchar *eq = strchr(rest, '=');
        if (eq) {
            gchar *semi = strchr(eq + 1, ';');
            if (semi) *semi = '\0';
            gchar *name = g_strstrip(g_strndup(rest, (gsize) (eq - rest)));
            gchar *value = g_strstrip(g_strdup(eq + 1));
            if (is_auth_cookie_name(name)) {
                gchar *pair = g_strconcat(name, "=", value, NULL);
                g_ptr_array_add(sink->auth_cookies, pair);
            }
            g_free(name);
            g_free(value);
        }
    }
    g_free(line);
    return total;
}

/* Joins captured pairs as a Cookie header value: main cookie first,
   then C1, C2, ... in chunk order. Caller owns the result. */
static gchar *
assemble_auth_cookie(GPtrArray *pairs)
{
    if (!pairs || pairs->len == 0) return NULL;
    g_ptr_array_sort(pairs, auth_cookie_compare);
    GString *joined = g_string_new(NULL);
    for (guint i = 0; i < pairs->len; i++) {
        if (i > 0) g_string_append(joined, "; ");
        g_string_append(joined, g_ptr_array_index(pairs, i));
    }
    return g_string_free(joined, FALSE);
}

typedef struct {
    gchar *base_url;
    gchar *cookie;
    ApiMethod method;
    gchar *url;
    gchar *json_body;
} ApiJob;

typedef struct {
    ApiJob *job;
    ApiCallback callback;
    gpointer user_data;
    GTask *task; /* owned reference, released in api_task_done */
} ApiTaskCtx;

static void
api_job_free(ApiJob *job)
{
    if (!job) return;
    g_free(job->base_url);
    g_free(job->cookie);
    g_free(job->url);
    g_free(job->json_body);
    g_free(job);
}

static void
api_task_ctx_free(ApiTaskCtx *ctx)
{
    if (!ctx) return;
    api_job_free(ctx->job);
    g_free(ctx);
}

static ApiResult *
api_perform_snapshot(const gchar *url, const gchar *cookie, ApiMethod method, const gchar *json_body)
{
    ApiResult *result = g_new0(ApiResult, 1);
    result->body = g_strdup("");

    CURL *curl = curl_easy_init();
    if (!curl) {
        result->error = g_strdup("Impossibile inizializzare la connessione di rete.");
        return result;
    }

    CurlSink sink = {0};
    sink.buffer = g_string_new(NULL);
    sink.auth_cookies = g_ptr_array_new_with_free_func(g_free);

    struct curl_slist *headers = NULL;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &sink);
    /* Never follow redirects: an auth redirect (302/401 to /login) must be
       visible as "not logged in", not followed into an HTML login page. */
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    if (cookie && cookie[0] != '\0')
        curl_easy_setopt(curl, CURLOPT_COOKIE, cookie);

    if (method == API_POST) {
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        if (json_body) {
            headers = curl_slist_append(headers, "Content-Type: application/json");
            curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_body);
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long) strlen(json_body));
        } else {
            curl_easy_setopt(curl, CURLOPT_POSTFIELDS, "");
            curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, 0L);
        }
    }

    CURLcode rc = curl_easy_perform(curl);
    if (rc != CURLE_OK) {
        result->error = g_strdup_printf("Impossibile contattare il server (%s).",
                                        curl_easy_strerror(rc));
    } else {
        long code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        result->status = (gint) code;
        g_free(result->body);
        result->body = g_string_free(sink.buffer, FALSE);
        sink.buffer = NULL;
        result->set_cookie = assemble_auth_cookie(sink.auth_cookies);
    }

    if (headers) curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    if (sink.buffer) g_string_free(sink.buffer, TRUE);
    g_ptr_array_free(sink.auth_cookies, TRUE);
    return result;
}

ApiResult *
api_perform(ApiClient *api, ApiMethod method, const gchar *path, const gchar *json_body)
{
    gchar *url = api_url(api, path);
    ApiResult *result = api_perform_snapshot(url, api->cookie, method, json_body);
    g_free(url);
    return result;
}

/* ------------------------------------------------------------ async */

static void
api_task_thread(GTask *task, gpointer source_object, gpointer task_data, GCancellable *cancellable)
{
    (void) source_object;
    (void) cancellable;
    ApiTaskCtx *ctx = task_data;
    ApiJob *job = ctx->job;
    ApiResult *result = api_perform_snapshot(job->url, job->cookie, job->method, job->json_body);
    g_task_return_pointer(task, result, (GDestroyNotify) api_result_free);
}

static void
api_task_done(GObject *source, GAsyncResult *result, gpointer user_data)
{
    (void) source;
    (void) result;
    /* The ready callback's source object is whatever was passed as the
       source object to g_task_new (NULL here), NOT the task itself, so the
       task is reached through our context struct instead. */
    ApiTaskCtx *ctx = user_data;
    ApiResult *api_result = g_task_propagate_pointer(ctx->task, NULL);
    if (ctx->callback)
        ctx->callback(api_result, ctx->user_data);
    /* g_task_propagate_pointer transfers ownership to us. */
    api_result_free(api_result);
    /* Releasing our reference finalizes the task, which frees ctx via its
       task-data destroy notify: do not touch ctx after this. */
    g_object_unref(ctx->task);
}

void
api_perform_async(ApiClient *api, ApiMethod method, const gchar *path,
                  const gchar *json_body, ApiCallback callback, gpointer user_data)
{
    ApiJob *job = g_new0(ApiJob, 1);
    job->base_url = g_strdup(api->base_url);
    job->cookie = g_strdup(api->cookie);
    job->method = method;
    job->url = api_url(api, path);
    job->json_body = g_strdup(json_body);

    ApiTaskCtx *ctx = g_new0(ApiTaskCtx, 1);
    ctx->job = job;
    ctx->callback = callback;
    ctx->user_data = user_data;

    GTask *task = g_task_new(NULL, NULL, api_task_done, ctx);
    ctx->task = g_object_ref(task);
    g_task_set_task_data(task, ctx, (GDestroyNotify) api_task_ctx_free);
    g_task_set_return_on_cancel(task, FALSE);
    g_task_run_in_thread(task, api_task_thread);
    g_object_unref(task);
}

void
api_result_free(ApiResult *result)
{
    if (!result) return;
    g_free(result->body);
    g_free(result->set_cookie);
    g_free(result->error);
    g_free(result);
}

/* ------------------------------------------------------------ payloads */

gchar *
api_build_login_json(const gchar *username, const gchar *password)
{
    JsonBuilder *builder = json_builder_new();
    json_builder_begin_object(builder);
    json_builder_set_member_name(builder, "username");
    json_builder_add_string_value(builder, username ? username : "");
    json_builder_set_member_name(builder, "password");
    json_builder_add_string_value(builder, password ? password : "");
    json_builder_end_object(builder);

    JsonGenerator *generator = json_generator_new();
    json_generator_set_root(generator, json_builder_get_root(builder));
    gchar *text = json_generator_to_data(generator, NULL);
    g_object_unref(generator);
    g_object_unref(builder);
    return text;
}

gchar *
api_build_update_json(gint id, const gchar *start_iso, const gchar *end_iso,
                      const gchar *materia, const gchar *argomento, gboolean deleted)
{
    JsonBuilder *builder = json_builder_new();
    json_builder_begin_array(builder);
    json_builder_begin_object(builder);
    json_builder_set_member_name(builder, "id");
    json_builder_add_int_value(builder, id);
    json_builder_set_member_name(builder, "startDateTime");
    json_builder_add_string_value(builder, start_iso ? start_iso : "");
    json_builder_set_member_name(builder, "endDateTime");
    json_builder_add_string_value(builder, end_iso ? end_iso : "");
    json_builder_set_member_name(builder, "materia");
    json_builder_add_string_value(builder, materia ? materia : "");
    json_builder_set_member_name(builder, "argomento");
    json_builder_add_string_value(builder, argomento ? argomento : "");
    json_builder_set_member_name(builder, "deleted");
    json_builder_add_boolean_value(builder, deleted);
    json_builder_end_object(builder);
    json_builder_end_array(builder);

    JsonGenerator *generator = json_generator_new();
    json_generator_set_root(generator, json_builder_get_root(builder));
    gchar *text = json_generator_to_data(generator, NULL);
    g_object_unref(generator);
    g_object_unref(builder);
    return text;
}
