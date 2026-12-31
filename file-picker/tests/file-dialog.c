/* The ways applications show GTK's file dialog, one per name; the results go to
 * standard output. For GTK 2 and GTK 3:
 *   file-dialog CASE [FOLDER] */
#include <gtk/gtk.h>
#include <string.h>

static const char *folder;
static GtkWidget *window;

static void show_results(const char *what, GtkFileChooser *chooser, int response)
{
    g_print("%s response=%d", what, response);
    GSList *files = gtk_file_chooser_get_filenames(chooser);
    for (GSList *l = files; l; l = l->next)
        g_print(" file=%s", (char *)l->data);
    g_slist_free_full(files, g_free);
    char *current = gtk_file_chooser_get_current_folder(chooser);
    g_print(" folder=%s", current ? current : "-");
    g_free(current);
    GtkFileFilter *filter = gtk_file_chooser_get_filter(chooser);
    g_print(" filter=%s visible=%d grab=%d\n", filter ? gtk_file_filter_get_name(filter) : "-",
            GTK_IS_WIDGET(chooser) ? gtk_widget_get_visible(GTK_WIDGET(chooser)) : -1, gtk_grab_get_current() != NULL);
}

static void add_filters(GtkFileChooser *chooser)
{
    GtkFileFilter *text = gtk_file_filter_new(), *images = gtk_file_filter_new(), *all = gtk_file_filter_new();
    gtk_file_filter_set_name(text, "Text files (*.txt)");
    gtk_file_filter_add_pattern(text, "*.[tT][xX][tT]");
    gtk_file_filter_set_name(images, "Images");
    gtk_file_filter_add_mime_type(images, "image/png");
    gtk_file_filter_add_pattern(images, "*.xyz");
    gtk_file_filter_set_name(all, "All files");
    gtk_file_filter_add_pattern(all, "*");
    gtk_file_chooser_add_filter(chooser, text);
    gtk_file_chooser_add_filter(chooser, images);
    gtk_file_chooser_add_filter(chooser, all);
    gtk_file_chooser_set_filter(chooser, images);
}

static GtkWidget *make(GtkFileChooserAction action)
{
    const gboolean save = action == GTK_FILE_CHOOSER_ACTION_SAVE;
    GtkWidget *d = gtk_file_chooser_dialog_new(save ? "Save it" : "Open it", GTK_WINDOW(window), action, "_Cancel", GTK_RESPONSE_CANCEL,
                                               save ? "_Save" : "_Open", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(d), folder);
    return d;
}

static void on_response(GtkDialog *dialog, int response, gpointer data)
{
    (void)data;
    show_results("signal", GTK_FILE_CHOOSER(dialog), response);
    gtk_widget_destroy(GTK_WIDGET(dialog));
    gtk_main_quit();
}

static gboolean on_time(gpointer data)
{
    ((void (*)(void))data)();
    return FALSE;
}

static GtkWidget *shown;
static void hide_it(void) { gtk_widget_hide(shown); }
static void present_it(void) { gtk_window_present(GTK_WINDOW(shown)); }
static void destroy_it(void) { gtk_widget_destroy(shown); }

static GtkFileChooserConfirmation on_confirm(GtkFileChooser *chooser, gpointer data)
{
    int *asked = data;
    char *name = gtk_file_chooser_get_filename(chooser);
    g_print("confirm %s\n", name);
    g_free(name);
    return (*asked)++ ? GTK_FILE_CHOOSER_CONFIRMATION_ACCEPT_FILENAME : GTK_FILE_CHOOSER_CONFIRMATION_SELECT_AGAIN;
}

static void on_format(GtkToggleButton *toggle, gpointer chooser)
{
    (void)toggle;
    gtk_file_chooser_set_current_name(chooser, "renamed.png");
}

static GtkWidget *check;
static gboolean accept_options(gpointer data)
{
    GtkWidget *top = gtk_widget_get_toplevel(check);
    (void)data;
    if (!GTK_IS_DIALOG(top) || top == shown || !gtk_widget_get_mapped(top))
        return TRUE;
    g_print("options \"%s\"\n", gtk_window_get_title(GTK_WINDOW(top)));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(check), TRUE);
    gtk_dialog_response(GTK_DIALOG(top), GTK_RESPONSE_ACCEPT);
    return FALSE;
}

static gboolean is_gtk(gpointer data)
{
    (void)data;
    if (gtk_widget_get_mapped(shown)) {
        g_print("GTK's dialog\n");
        gtk_dialog_response(GTK_DIALOG(shown), GTK_RESPONSE_CANCEL);
        return FALSE;
    }
    return TRUE;
}

static void file_set(GtkFileChooserButton *button, gpointer data)
{
    (void)data;
    show_results("button", GTK_FILE_CHOOSER(button), 0);
    gtk_main_quit();
}

static void press(GtkWidget *widget, gpointer data)
{
    if (GTK_IS_BUTTON(widget) && gtk_widget_get_visible(widget))
        gtk_button_clicked(GTK_BUTTON(widget));
    else if (GTK_IS_CONTAINER(widget))
        gtk_container_forall(GTK_CONTAINER(widget), press, data);
}

#if GTK_MAJOR_VERSION >= 3
static void check_all(GtkWidget *widget, gpointer data)
{
    if (GTK_IS_CHECK_BUTTON(widget))
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(widget), TRUE);
    else if (GTK_IS_CONTAINER(widget))
        gtk_container_forall(GTK_CONTAINER(widget), check_all, data);
}

static gboolean accept_choices(gpointer data)
{
    (void)data;
    GList *windows = gtk_window_list_toplevels();
    for (GList *l = windows; l; l = l->next)
        if (GTK_IS_DIALOG(l->data) && !GTK_IS_FILE_CHOOSER(l->data) && gtk_widget_get_mapped(l->data)) {
            g_print("options \"%s\"\n", gtk_window_get_title(l->data));
            check_all(l->data, NULL);
            gtk_dialog_response(l->data, GTK_RESPONSE_ACCEPT);
            g_list_free(windows);
            return FALSE;
        }
    g_list_free(windows);
    return TRUE;
}

static void native_response(GtkNativeDialog *dialog, int response, gpointer data)
{
    show_results("native", GTK_FILE_CHOOSER(dialog), response);
    if (data)
        g_print("choice %s\n", gtk_file_chooser_get_choice(GTK_FILE_CHOOSER(dialog), "all"));
    gtk_main_quit();
}
#endif

int main(int argc, char **argv)
{
    gtk_init(&argc, &argv);
    const char *test = argc > 1 ? argv[1] : "open";
    folder = argc > 2 ? argv[2] : g_get_home_dir();
    window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), "The application");
    gtk_window_set_default_size(GTK_WINDOW(window), 500, 300);
    gtk_widget_show(window);
    while (gtk_events_pending())
        gtk_main_iteration();

    if (!strcmp(test, "open") || !strcmp(test, "many") || !strcmp(test, "remote")) {
        shown = make(GTK_FILE_CHOOSER_ACTION_OPEN);
        add_filters(GTK_FILE_CHOOSER(shown));
        gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(shown), !strcmp(test, "many"));
        gtk_file_chooser_set_local_only(GTK_FILE_CHOOSER(shown), !!strcmp(test, "remote"));
        gtk_file_chooser_add_shortcut_folder(GTK_FILE_CHOOSER(shown), "/usr/share", NULL);
        int response = gtk_dialog_run(GTK_DIALOG(shown));
        show_results("run", GTK_FILE_CHOOSER(shown), response);
        gtk_widget_destroy(shown);
    } else if (!strcmp(test, "save")) {
        shown = make(GTK_FILE_CHOOSER_ACTION_SAVE);
        add_filters(GTK_FILE_CHOOSER(shown));
        gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(shown), TRUE);
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(shown), "Größe 100%.txt");
        int response = gtk_dialog_run(GTK_DIALOG(shown));
        show_results("run", GTK_FILE_CHOOSER(shown), response);
        /* As applications do that add an ending */
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(shown), "other.txt");
        show_results("renamed", GTK_FILE_CHOOSER(shown), response);
        gtk_widget_destroy(shown);
    } else if (!strcmp(test, "save-as")) {
        shown = make(GTK_FILE_CHOOSER_ACTION_SAVE);
        char *file = g_build_filename(folder, "a.txt", NULL);
        gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(shown), file);
        g_free(file);
        show_results("run", GTK_FILE_CHOOSER(shown), gtk_dialog_run(GTK_DIALOG(shown)));
    } else if (!strcmp(test, "folder") || !strcmp(test, "create-folder")) {
        shown = make(!strcmp(test, "folder") ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER : GTK_FILE_CHOOSER_ACTION_CREATE_FOLDER);
        int response = gtk_dialog_run(GTK_DIALOG(shown));
        show_results("run", GTK_FILE_CHOOSER(shown), response);
        char *name = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(shown));
        g_print("exists=%d\n", name && g_file_test(name, G_FILE_TEST_IS_DIR));
        g_free(name);
    } else if (!strcmp(test, "signal")) {
        shown = make(GTK_FILE_CHOOSER_ACTION_OPEN);
        g_signal_connect(shown, "response", G_CALLBACK(on_response), NULL);
        gtk_widget_show(shown);
        g_print("shown visible=%d mapped=%d grab=%d\n", gtk_widget_get_visible(shown), gtk_widget_get_mapped(shown), gtk_grab_get_current() != NULL);
        gtk_main();
    } else if (!strcmp(test, "present")) { /* twice: it must not become a GTK window */
        shown = make(GTK_FILE_CHOOSER_ACTION_OPEN);
        g_signal_connect(shown, "response", G_CALLBACK(on_response), NULL);
        gtk_window_present(GTK_WINDOW(shown));
        g_timeout_add(300, on_time, present_it);
        gtk_main();
    } else if (!strcmp(test, "again")) { /* without hiding it in between */
        shown = make(GTK_FILE_CHOOSER_ACTION_OPEN);
        for (int i = 0; i < 2; i++)
            show_results("run", GTK_FILE_CHOOSER(shown), gtk_dialog_run(GTK_DIALOG(shown)));
        gtk_widget_destroy(shown);
    } else if (!strcmp(test, "hide") || !strcmp(test, "destroy")) { /* by the application, while it is open */
        shown = make(GTK_FILE_CHOOSER_ACTION_OPEN);
        g_timeout_add(500, on_time, !strcmp(test, "hide") ? hide_it : destroy_it);
        int response = gtk_dialog_run(GTK_DIALOG(shown));
        g_print("run response=%d grab=%d\n", response, gtk_grab_get_current() != NULL);
        g_usleep(300000);
    } else if (!strcmp(test, "confirm")) {
        int asked = 0;
        shown = make(GTK_FILE_CHOOSER_ACTION_SAVE);
        gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(shown), TRUE);
        g_signal_connect(shown, "confirm-overwrite", G_CALLBACK(on_confirm), &asked);
        show_results("run", GTK_FILE_CHOOSER(shown), gtk_dialog_run(GTK_DIALOG(shown)));
    } else if (!strcmp(test, "extra")) {
        shown = make(GTK_FILE_CHOOSER_ACTION_SAVE);
        check = gtk_check_button_new_with_label("As a picture");
        g_signal_connect(check, "toggled", G_CALLBACK(on_format), shown);
        gtk_widget_show(check);
        gtk_file_chooser_set_extra_widget(GTK_FILE_CHOOSER(shown), check);
        if (!g_getenv("BY_HAND"))
            g_timeout_add(100, accept_options, NULL);
        show_results("run", GTK_FILE_CHOOSER(shown), gtk_dialog_run(GTK_DIALOG(shown)));
        g_print("back=%d active=%d\n", gtk_widget_is_ancestor(check, shown), gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(check)));
        gtk_widget_destroy(shown);
    } else if (!strcmp(test, "custom-button") || !strcmp(test, "packed") || !strcmp(test, "gtk")) {
        shown = make(GTK_FILE_CHOOSER_ACTION_OPEN);
        if (!strcmp(test, "custom-button")) {
            gtk_dialog_add_button(GTK_DIALOG(shown), "_Preview", 7);
        } else if (!strcmp(test, "packed")) {
            GtkWidget *label = gtk_label_new("More");
            gtk_widget_show(label);
            gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(shown))), label, FALSE, FALSE, 0);
        }
        g_timeout_add(200, is_gtk, NULL);
        g_print("run response=%d\n", gtk_dialog_run(GTK_DIALOG(shown)));
    } else if (!strcmp(test, "button")) {
        GtkWidget *button = gtk_file_chooser_button_new("Pick one", GTK_FILE_CHOOSER_ACTION_OPEN);
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(button), folder);
        gtk_container_add(GTK_CONTAINER(window), button);
        g_signal_connect(button, "file-set", G_CALLBACK(file_set), NULL);
        gtk_widget_show(button);
        while (gtk_events_pending())
            gtk_main_iteration();
        gtk_container_forall(GTK_CONTAINER(button), press, NULL);
        gtk_main();
#if GTK_MAJOR_VERSION >= 3
    } else if (!strcmp(test, "native") || !strcmp(test, "choices")) {
        GtkFileChooserNative *native = gtk_file_chooser_native_new("Native", GTK_WINDOW(window), GTK_FILE_CHOOSER_ACTION_OPEN, "_Take it", NULL);
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(native), folder);
        gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(native), TRUE);
        g_signal_connect(native, "response", G_CALLBACK(native_response), GINT_TO_POINTER(!strcmp(test, "choices")));
        if (!strcmp(test, "choices")) {
            gtk_file_chooser_add_choice(GTK_FILE_CHOOSER(native), "all", "Open them all", NULL, NULL);
            g_timeout_add(100, accept_choices, NULL);
        }
        gtk_native_dialog_show(GTK_NATIVE_DIALOG(native));
        gtk_main();
        g_object_unref(native);
#endif
    } else {
        g_printerr("No such case\n");
        return 2;
    }
    while (gtk_events_pending())
        gtk_main_iteration();
    return 0;
}
