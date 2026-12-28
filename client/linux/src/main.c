#include "app.h"
#include "chime.h"
#include "update_check.h"

#include "pianostudio-client-resources.h"

#include <curl/curl.h>
#include <json-glib/json-glib.h>
#include <string.h>

static void
print_usage(const gchar *program)
{
    g_print("Piano di studio — client desktop per https://ccond.net/pianostudio/\n");
    g_print("\n");
    g_print("Uso:\n");
    g_print("  %s                 avvia l’interfaccia grafica\n", program);
    g_print("  %s --probe         verifica senza GUI: accesso, utente e slot\n", program);
    g_print("  %s --check-updates controlla aggiornamenti su GitHub senza GUI\n", program);
    g_print("  %s --help          mostra questo messaggio\n", program);
    g_print("\n");
    g_print("All’interno della GUI:\n");
    g_print("  F11            attiva/disattiva lo schermo intero (dashboard Adesso)\n");
    g_print("  Esc            esce dallo schermo intero\n");
    g_print("  F5 / R         aggiorna gli slot nella dashboard a schermo intero\n");
    g_print("\n");
    g_print("Variabili d’ambiente (solo per --probe, sovrascrivono la configurazione):\n");
    g_print("  PIANOSTUDIO_BASE_URL   es. https://ccond.net/pianostudio/\n");
    g_print("  PIANOSTUDIO_USERNAME   es. admin\n");
    g_print("  PIANOSTUDIO_PASSWORD   PIN di accesso\n");
    g_print("Per --check-updates:\n");
    g_print("  PIANOSTUDIO_UPDATE_URL URL alternativo per il controllo aggiornamenti\n");
}

/* ------------------------------------------------------------ --probe mode */

static gint
count_slots(const gchar *body, gchar **first_subject, gchar **first_start)
{
    JsonParser *parser = json_parser_new();
    GError *error = NULL;
    gint count = -1;
    if (!json_parser_load_from_data(parser, body, -1, &error)) {
        g_clear_error(&error);
        g_object_unref(parser);
        return -1;
    }
    JsonNode *root = json_parser_get_root(parser);
    if (root && JSON_NODE_HOLDS_ARRAY(root)) {
        JsonArray *array = json_node_get_array(root);
        count = (gint) json_array_get_length(array);
        if (count > 0) {
            JsonObject *obj = json_array_get_object_element(array, 0);
            if (obj) {
                *first_subject = g_strdup(json_object_get_string_member_with_default(obj, "materia", ""));
                *first_start = g_strdup(json_object_get_string_member_with_default(obj, "startDateTime", ""));
            }
        }
    }
    g_object_unref(parser);
    return count;
}

static gint
run_probe(void)
{
    Config cfg;
    config_load(&cfg);

    const gchar *env_base = g_getenv("PIANOSTUDIO_BASE_URL");
    const gchar *env_user = g_getenv("PIANOSTUDIO_USERNAME");
    const gchar *env_pass = g_getenv("PIANOSTUDIO_PASSWORD");
    if (env_base) { g_free(cfg.base_url); cfg.base_url = g_strdup(env_base); }
    if (env_user) { g_free(cfg.username); cfg.username = g_strdup(env_user); }
    const gchar *password = env_pass ? env_pass : cfg.password;

    gchar *path = config_file_path();
    g_print("Configurazione: %s\n", path);
    g_free(path);

    ApiClient api;
    api_client_init(&api, cfg.base_url);
    g_print("Server: %s\n", api.base_url);

    int exit_code = 1;
    if (cfg.auth_cookie && cfg.auth_cookie[0] != '\0')
        api.cookie = g_strdup(cfg.auth_cookie);

    /* Is the restored session still valid? */
    gboolean authed = FALSE;
    if (api.cookie) {
        ApiResult *r = api_perform(&api, API_GET, "auth-status", NULL);
        if (r->error) {
            g_printerr("Errore di rete: %s\n", r->error);
            api_result_free(r);
            goto done;
        }
        authed = r->status == 200;
        api_result_free(r);
        g_print("Sessione salvata: %s\n", authed ? "valida" : "non valida/scaduta");
    }

    if (!authed) {
        if (!password || password[0] == '\0') {
            g_printerr("Nessuna sessione valida e nessuna password nota.\n");
            g_printerr("Usare PIANOSTUDIO_PASSWORD=… %s --probe oppure accedere dalla GUI.\n",
                       "pianostudio-client");
            goto done;
        }
        gchar *payload = api_build_login_json(cfg.username, password);
        ApiResult *r = api_perform(&api, API_POST, "login", payload);
        g_free(payload);
        if (r->error) {
            g_printerr("Login non riuscito: %s\n", r->error);
            api_result_free(r);
            goto done;
        }
        if (r->status != 200) {
            g_printerr("Login rifiutato (HTTP %d). Verificare utente e PIN.\n", r->status);
            api_result_free(r);
            goto done;
        }
        g_print("Login: OK\n");
        if (r->set_cookie) {
            g_free(api.cookie);
            api.cookie = g_strdup(r->set_cookie);
        }
        api_result_free(r);
        /* Persist the fresh session cookie for the GUI. */
        g_free(cfg.auth_cookie);
        cfg.auth_cookie = g_strdup(api.cookie);
        g_free(cfg.base_url);
        cfg.base_url = g_strdup(api.base_url);
        config_save(&cfg);
    }

    {
        ApiResult *r = api_perform(&api, API_GET, "user", NULL);
        if (!r->error && r->status == 200)
            g_print("Utente: %s\n", r->body);
        else
            g_printerr("GET /user: HTTP %d%s%s\n", r->status,
                       r->error ? " " : "", r->error ? r->error : "");
        api_result_free(r);
    }
    {
        ApiResult *r = api_perform(&api, API_GET, "pianostudio.json", NULL);
        if (!r->error && r->status == 200) {
            gchar *subject = NULL, *start = NULL;
            gint n = count_slots(r->body ? r->body : "", &subject, &start);
            g_print("Slot caricati: %d\n", n);
            if (subject)
                g_print("Primo slot: %s — %s\n", subject, start ? start : "");
            g_free(subject);
            g_free(start);
            exit_code = n >= 0 ? 0 : 1;
        } else {
            g_printerr("GET /pianostudio.json: HTTP %d%s%s\n", r->status,
                       r->error ? " " : "", r->error ? r->error : "");
        }
        api_result_free(r);
    }

done:
    api_client_clear(&api);
    config_clear(&cfg);
    return exit_code;
}

static gint
run_check_updates(void)
{
    gchar *error = NULL;
    UpdateInfo *info = update_check_fetch_sync(&error);
    if (!info) {
        g_printerr("Controllo aggiornamenti non riuscito: %s\n",
                   error ? error : "errore sconosciuto");
        g_free(error);
        return 1;
    }

    g_print("Versione installata: %s\n", info->current_version);
    if (info->update_available) {
        g_print("Aggiornamento disponibile: %s\n", info->latest_version);
        g_print("Release: %s\n", info->release_url);
    } else {
        g_print("Nessun aggiornamento disponibile (ultima versione: %s).\n",
                info->latest_version);
    }
    update_info_free(info);
    return 0;
}

/* ------------------------------------------------------------ GUI entry */

static void
on_activate(GtkApplication *application, gpointer user_data)
{
    App *app = user_data;
    app->app = application;
    app_build_ui(app);
    gtk_window_present(GTK_WINDOW(app->window));
    app_try_restore(app);
}

int
main(int argc, char **argv)
{
    /* GTK's Vulkan renderer leaves stale glyph fragments behind when the
       day list is rebuilt on some Wayland compositors (niri/WLroots swapchain
       warnings), and the GL renderer leaves ghost glyph fragments above
       labels when a layout shift follows (e.g. validation errors appearing
       in the editor). The Cairo renderer exhibits neither; respect an
       explicit user choice via GSK_RENDERER. */
    if (!g_getenv("GSK_RENDERER"))
        g_setenv("GSK_RENDERER", "cairo", FALSE);

    g_resources_register(pianostudio_get_resource());

    curl_global_init(CURL_GLOBAL_DEFAULT);

    if (argc > 1) {
        if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        if (strcmp(argv[1], "--probe") == 0)
            return run_probe();
        if (strcmp(argv[1], "--check-updates") == 0)
            return run_check_updates();
        g_printerr("Opzione non riconosciuta: %s\n\n", argv[1]);
        print_usage(argv[0]);
        return 2;
    }

    App *app = g_new0(App, 1);
    config_load(&app->cfg);
    api_client_init(&app->api, app->cfg.base_url);

    GtkApplication *gtk_app = gtk_application_new("net.ccond.pianostudio",
                                                  G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(gtk_app, "activate", G_CALLBACK(on_activate), app);
    int status = g_application_run(G_APPLICATION(gtk_app), argc, argv);
    g_object_unref(gtk_app);

    api_client_clear(&app->api);
    app_chime_cleanup(app);
    config_clear(&app->cfg);
    g_free(app);
    curl_global_cleanup();
    return status;
}
