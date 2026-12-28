#include "app.h"

#include <string.h>

static void
on_login_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    app_start_login(user_data);
}

static void
on_code_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    app_start_login_with_code(user_data);
}

static void
on_nextcloud_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    App *app = user_data;
    gchar *url = api_url(&app->api, "login/nextcloud?client=1");
    app_open_in_browser(app, url);
    g_free(url);
}

static void
on_open_web_clicked(GtkButton *button, gpointer user_data)
{
    (void) button;
    App *app = user_data;
    app_open_in_browser(app, app->api.base_url);
}

static GtkWidget *
label_row(const gchar *text)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    gtk_widget_add_css_class(label, "dim-label");
    return label;
}

GtkWidget *
login_view_build(App *app)
{
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(page, TRUE);
    gtk_widget_set_vexpand(page, TRUE);

    GtkWidget *center = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_halign(center, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(center, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request(center, 380, -1);
    gtk_widget_add_css_class(center, "slot-card");
    gtk_widget_set_margin_top(center, 16);
    gtk_widget_set_margin_bottom(center, 16);
    gtk_widget_set_margin_start(center, 16);
    gtk_widget_set_margin_end(center, 16);
    gtk_box_append(GTK_BOX(page), center);

    GtkWidget *title = gtk_label_new("Piano di studio");
    gtk_widget_add_css_class(title, "login-title");
    gtk_label_set_xalign(GTK_LABEL(title), 0.0);
    gtk_box_append(GTK_BOX(center), title);

    GtkWidget *subtitle = gtk_label_new("Piano di studio personale");
    gtk_label_set_xalign(GTK_LABEL(subtitle), 0.0);
    gtk_widget_add_css_class(subtitle, "dim-label");
    gtk_box_append(GTK_BOX(center), subtitle);

    gtk_box_append(GTK_BOX(center), label_row("Server"));
    app->login_base_url = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->login_base_url), "https://ccond.net/pianostudio/");
    gtk_editable_set_text(GTK_EDITABLE(app->login_base_url),
                          app->cfg.base_url ? app->cfg.base_url : API_DEFAULT_BASE_URL);
    gtk_box_append(GTK_BOX(center), app->login_base_url);

    /* Default flow: Nextcloud login in the browser, then paste the
       one-time code shown by the server. */
    GtkWidget *nextcloud = gtk_button_new_with_label("Accedi con Nextcloud nel browser");
    gtk_widget_add_css_class(nextcloud, "suggested-action");
    g_signal_connect(nextcloud, "clicked", G_CALLBACK(on_nextcloud_clicked), app);
    gtk_box_append(GTK_BOX(center), nextcloud);

    gtk_box_append(GTK_BOX(center), label_row("Codice di accesso Nextcloud"));

    GtkWidget *note = gtk_label_new(
        "Dopo l’accesso con Nextcloud nel browser, la pagina mostra un codice "
        "temporaneo. Copialo, incollalo qui e premi «Accedi con codice».");
    gtk_label_set_xalign(GTK_LABEL(note), 0.0);
    gtk_label_set_wrap(GTK_LABEL(note), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(note), 52);
    gtk_widget_add_css_class(note, "dim-label");
    gtk_box_append(GTK_BOX(center), note);

    app->login_code_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->login_code_entry), "ABCD-EFGH");
    gtk_entry_set_max_length(GTK_ENTRY(app->login_code_entry), 16);
    gtk_entry_set_input_purpose(GTK_ENTRY(app->login_code_entry),
                                GTK_INPUT_PURPOSE_FREE_FORM);
    gtk_widget_add_css_class(app->login_code_entry, "monospace");
    g_signal_connect_swapped(app->login_code_entry, "activate",
                             G_CALLBACK(app_start_login_with_code), app);
    gtk_box_append(GTK_BOX(center), app->login_code_entry);

    app->login_error = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(app->login_error), 0.0);
    gtk_label_set_wrap(GTK_LABEL(app->login_error), TRUE);
    gtk_widget_add_css_class(app->login_error, "error-label");
    gtk_widget_set_visible(app->login_error, FALSE);
    gtk_box_append(GTK_BOX(center), app->login_error);

    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    app->login_spinner = gtk_spinner_new();
    /* Hidden while idle so the Accedi con codice button stays flush left. */
    gtk_widget_set_visible(app->login_spinner, FALSE);
    gtk_box_append(GTK_BOX(actions), app->login_spinner);
    app->login_code_button = gtk_button_new_with_label("Accedi con codice");
    gtk_widget_set_hexpand(app->login_code_button, TRUE);
    g_signal_connect(app->login_code_button, "clicked", G_CALLBACK(on_code_clicked), app);
    gtk_box_append(GTK_BOX(actions), app->login_code_button);
    gtk_box_append(GTK_BOX(center), actions);

    /* Local PIN fallback, collapsed by default. */
    app->login_expander = gtk_expander_new("Accesso locale (PIN)");
    gtk_expander_set_expanded(GTK_EXPANDER(app->login_expander), FALSE);
    gtk_box_append(GTK_BOX(center), app->login_expander);

    GtkWidget *local = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(local, 6);
    gtk_expander_set_child(GTK_EXPANDER(app->login_expander), local);

    gtk_box_append(GTK_BOX(local), label_row("Nome utente"));
    app->login_username = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->login_username), "admin");
    gtk_editable_set_text(GTK_EDITABLE(app->login_username),
                          app->cfg.username ? app->cfg.username : "admin");
    gtk_box_append(GTK_BOX(local), app->login_username);

    gtk_box_append(GTK_BOX(local), label_row("PIN"));
    app->login_password = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(app->login_password), FALSE);
    gtk_entry_set_input_purpose(GTK_ENTRY(app->login_password), GTK_INPUT_PURPOSE_PASSWORD);
    gtk_entry_set_placeholder_text(GTK_ENTRY(app->login_password), "PIN a 6 cifre");
    if (app->cfg.remember_credentials && app->cfg.password)
        gtk_editable_set_text(GTK_EDITABLE(app->login_password), app->cfg.password);
    g_signal_connect_swapped(app->login_password, "activate", G_CALLBACK(app_start_login), app);
    gtk_box_append(GTK_BOX(local), app->login_password);

    app->login_remember = gtk_check_button_new_with_label(
        "Ricorda accesso su questo computer");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(app->login_remember),
                                app->cfg.remember_credentials);
    gtk_box_append(GTK_BOX(local), app->login_remember);

    app->login_button = gtk_button_new_with_label("Accedi con PIN");
    gtk_widget_set_hexpand(app->login_button, TRUE);
    g_signal_connect(app->login_button, "clicked", G_CALLBACK(on_login_clicked), app);
    gtk_box_append(GTK_BOX(local), app->login_button);

    gtk_box_append(GTK_BOX(center), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

    GtkWidget *open_web = gtk_button_new_with_label("Apri la versione web");
    g_signal_connect(open_web, "clicked", G_CALLBACK(on_open_web_clicked), app);
    gtk_box_append(GTK_BOX(center), open_web);

    return page;
}
