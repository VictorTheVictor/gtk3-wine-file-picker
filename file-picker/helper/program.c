/* gtk-wine-file-dialog: Windows' file dialogs, as Wine shows them, for GTK.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * GTK (gtk/gtkqtfiledialog.c) starts it with a socket as its standard input. The protocol is that
 * of gtk-qt-file-dialog: lines "KEY=VALUE" with values escaped as in URIs, then "show"; answers go
 * back the same way, or to standard output if the input is a pipe. This program changes the URIs,
 * MIME types and labels into what file-dialog.exe (dialog.c) takes, which shows the dialog in the
 * user's Wine prefix, and changes its answers back.
 *
 * It ends without an answer if there is no dialog; the application shows its own then. */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <errno.h>
#include <gio/gio.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct { int fd; GString *data; } Lines;

static int answers = STDOUT_FILENO, to_wine = -1;
static unsigned long parent; /* the application's X window */

static void write_all(int fd, const char *text)
{
    size_t left = strlen(text);
    while (left) {
        const ssize_t count = write(fd, text, left);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return;
        text += count;
        left -= (size_t)count;
    }
}

static void put(int fd, const char *key, const char *value)
{
    char *text = value ? g_uri_escape_string(value, "/:", TRUE) : NULL;
    char *line = text ? g_strdup_printf("%s=%s\n", key, text) : g_strdup_printf("%s\n", key);
    write_all(fd, line);
    g_free(line);
    g_free(text);
}

/* FALSE at the end */
static gboolean read_more(Lines *lines)
{
    char buffer[4096];
    ssize_t count;
    do
        count = read(lines->fd, buffer, sizeof buffer);
    while (count < 0 && errno == EINTR);
    if (count <= 0)
        return FALSE;
    g_string_append_len(lines->data, buffer, count);
    return TRUE;
}

static char *take_line(Lines *lines)
{
    char *end = memchr(lines->data->str, '\n', lines->data->len);
    if (!end)
        return NULL;
    char *line = g_strndup(lines->data->str, end - lines->data->str);
    g_string_erase(lines->data, 0, end - lines->data->str + 1);
    return line;
}

/* ---- What the application wants ---- */

/* The value of "KEY=VALUE", whose = becomes the key's end */
static char *split(char *line)
{
    char *value = strchr(line, '=');
    if (!value)
        return g_strdup("");
    *value++ = 0;
    char *text = g_uri_unescape_string(value, NULL);
    return text ? text : g_strdup(value);
}

static void put_path(const char *key, const char *uri)
{
    GFile *file = g_file_new_for_commandline_arg(uri);
    char *path = g_file_get_path(file);
    if (path)
        put(to_wine, key, path);
    g_free(path);
    g_object_unref(file);
}

/* "*.[jJ][pP][gG]", as applications write for GTK, is "*.jpg" for Windows, which ignores case. */
static void put_glob(const char *glob)
{
    GString *plain = g_string_new(NULL);
    for (const char *c = glob; *c; c++)
        if (c[0] == '[' && c[1] && c[2] && c[3] == ']' && g_ascii_tolower(c[1]) == g_ascii_tolower(c[2])) {
            g_string_append_c(plain, g_ascii_tolower(c[1]));
            c += 3;
        } else if (*c == ';') {
            g_string_append_c(plain, '?');
        } else {
            g_string_append_c(plain, *c);
        }
    put(to_wine, "glob", strcmp(plain->str, "*") ? plain->str : "*.*");
    g_string_free(plain, TRUE);
}

/* The lines of the shared MIME database's FILE in all its folders */
static GPtrArray *mime_lines(const char *file)
{
    GPtrArray *all = g_ptr_array_new_with_free_func(g_free);
    const char *const *system = g_get_system_data_dirs();
    for (int i = -1; i < 0 || system[i]; i++) {
        char *path = g_build_filename(i < 0 ? g_get_user_data_dir() : system[i], "mime", file, NULL), *text = NULL;
        if (g_file_get_contents(path, &text, NULL, NULL)) {
            char **lines = g_strsplit(text, "\n", -1);
            for (char **line = lines; *line; line++)
                if (**line && **line != '#')
                    g_ptr_array_add(all, g_strdup(*line));
            g_strfreev(lines);
        }
        g_free(text);
        g_free(path);
    }
    return all;
}

/* The patterns of a MIME type, with the types that are kinds of it: text/plain means the
 * source files too. */
static void put_mime(const char *wanted)
{
    if (!strcmp(wanted, "*") || !strcmp(wanted, "*/*") || !strcmp(wanted, "application/octet-stream")) {
        put(to_wine, "glob", "*.*");
        return;
    }
    static GPtrArray *globs, *parents, *aliases;
    if (!globs) {
        globs = mime_lines("globs2");
        parents = mime_lines("subclasses");
        aliases = mime_lines("aliases");
    }
    GHashTable *types = g_hash_table_new(g_str_hash, g_str_equal), *said = g_hash_table_new(g_str_hash, g_str_equal);
    const gboolean family = g_str_has_suffix(wanted, "/*");
    const size_t length = strlen(wanted) - 1;
    char type[256], other[256];
    for (guint i = 0; i < aliases->len; i++)
        if (sscanf(aliases->pdata[i], "%255s %255s", type, other) == 2 && !strcmp(type, wanted))
            wanted = g_intern_string(other);
    g_hash_table_add(types, (gpointer)g_intern_string(wanted));
    for (gboolean more = !family; more;) {
        more = FALSE;
        for (guint i = 0; i < parents->len; i++)
            if (sscanf(parents->pdata[i], "%255s %255s", type, other) == 2 && g_hash_table_contains(types, other) &&
                !g_hash_table_contains(types, type))
                more = g_hash_table_add(types, (gpointer)g_intern_string(type));
    }
    for (guint i = 0; i < globs->len; i++) { /* WEIGHT:TYPE:GLOB[:FLAGS] */
        char **parts = g_strsplit(globs->pdata[i], ":", 4);
        if (parts[0] && parts[1] && parts[2] && strcmp(parts[2], "__NOGLOBS__") &&
            (family ? !strncmp(parts[1], wanted, length) : g_hash_table_contains(types, parts[1])) &&
            g_hash_table_add(said, (gpointer)g_intern_string(parts[2])))
            put_glob(parts[2]);
        g_strfreev(parts);
    }
    g_hash_table_unref(types);
    g_hash_table_unref(said);
}

/* "_" before the mnemonic there, "&" here */
static void put_label(const char *label)
{
    GString *text = g_string_new(NULL);
    for (const char *c = label; *c; c++)
        if (*c == '&')
            g_string_append(text, "&&");
        else if (*c == '_' && c[1] == '_')
            g_string_append_c(text, *c++);
        else
            g_string_append_c(text, *c == '_' ? '&' : *c);
    put(to_wine, "accept", text->str);
    g_string_free(text, TRUE);
}

static void pass_on(char *line)
{
    static const char *const same[] = { "mode", "title", "file-name", "suffix", "filter", "selected-filter",
                                        "multiple", "hidden", "confirm", "no-new-folders", NULL };
    char *value = split(line);
    if (g_strv_contains(same, line))
        put(to_wine, line, value);
    else if (!strcmp(line, "name"))
        put(to_wine, "app", value);
    else if (!strcmp(line, "parent") && g_str_has_prefix(value, "x11:")) {
        parent = strtoul(value + 4, NULL, 16);
        put(to_wine, "parent", value + 4);
    }
    else if (!strcmp(line, "accept"))
        put_label(value);
    else if (!strcmp(line, "folder") || !strcmp(line, "select"))
        put_path(line, value);
    else if (!strcmp(line, "shortcut"))
        put_path("place", value);
    else if (!strcmp(line, "glob"))
        put_glob(value);
    else if (!strcmp(line, "mime"))
        put_mime(value);
    g_free(value);
}

/* ---- What the user chose ---- */

/* The file's folder without the prefix's links (dosdevices/z:, the shell folders) */
static char *real_name(const char *path)
{
    char *folder = g_path_get_dirname(path), *name = g_path_get_basename(path), *real = realpath(folder, NULL);
    char *result = real && strcmp(name, "/") ? g_build_filename(real, name, NULL) : g_strdup(real ? real : path);
    free(real);
    g_free(name);
    g_free(folder);
    return result;
}

static int ignore_error(Display *display, XErrorEvent *error)
{
    (void)display;
    (void)error; /* one of the windows is gone */
    return 0;
}

/* Keep the dialog above the application's window. */
static void tie(unsigned long dialog)
{
    Display *display = dialog && parent ? XOpenDisplay(NULL) : NULL;
    if (!display)
        return;
    XSetErrorHandler(ignore_error);
    XSetTransientForHint(display, dialog, parent);
    XCloseDisplay(display);
}

static void answer(char *line)
{
    static gboolean folder_said;
    char *value = split(line);
    if (!strcmp(line, "file")) {
        char *path = real_name(value), *uri = g_filename_to_uri(path, NULL, NULL);
        if (uri)
            put(answers, "file", uri);
        if (!folder_said) {
            char *folder = g_path_get_dirname(path), *folder_uri = g_filename_to_uri(folder, NULL, NULL);
            put(answers, "folder", folder_uri);
            folder_said = TRUE;
            g_free(folder_uri);
            g_free(folder);
        }
        g_free(uri);
        g_free(path);
    } else if (!strcmp(line, "window")) {
        tie(strtoul(value, NULL, 16));
    } else if (!strcmp(line, "filter")) {
        put(answers, line, value);
    } else if (!strcmp(line, "accept") || !strcmp(line, "cancel")) {
        put(answers, line, NULL);
    }
    g_free(value);
}

/* ---- */

/* file-dialog.exe for BITS: beside this program, or where "make install" puts it */
static char *find_dialog(const char *folder, int bits)
{
    static const char *const places[] = { "", "../lib/gtk-wine-file-dialog" };
    for (guint i = 0; i < G_N_ELEMENTS(places); i++) {
        char *file = g_build_filename(folder, places[i], bits == 32 ? "file-dialog32.exe" : "file-dialog.exe", NULL);
        if (access(file, R_OK) == 0)
            return file;
        g_free(file);
    }
    return NULL;
}

/* Whether the prefix is one for 32-bit programs only; -1 if there is no prefix. Wine would
 * create it, which is not for a file dialog to do. */
static int prefix_is_32_bit(void)
{
    const char *prefix = g_getenv("WINEPREFIX");
    char *file = prefix && *prefix ? g_build_filename(prefix, "system.reg", NULL)
                                   : g_build_filename(g_get_home_dir(), ".wine", "system.reg", NULL);
    char start[512] = "";
    FILE *registry = fopen(file, "r");
    g_free(file);
    if (!registry)
        return -1;
    start[fread(start, 1, sizeof start - 1, registry)] = 0;
    fclose(registry);
    return strstr(start, "#arch=win32") != NULL;
}

static GPid start_wine(int *from_wine)
{
    const int only_32 = prefix_is_32_bit();
    const char *wanted = g_getenv("GTK_WINE_FILE_DIALOG_BITS"), *wine = g_getenv("WINE");
    const int bits = only_32 == 1 || !g_strcmp0(wanted, "32") ? 32 : 64;
    char *self = g_file_read_link("/proc/self/exe", NULL), *folder = self ? g_path_get_dirname(self) : NULL;
    char *program = folder && only_32 >= 0 ? find_dialog(folder, bits) : NULL;
    if (!program && folder && only_32 == 0)
        program = find_dialog(folder, 96 - bits);
    char *arguments[] = { (char *)(wine && *wine ? wine : "wine"), program, NULL };
    GPid pid = 0;
    g_setenv("WINEDEBUG", "-all", FALSE);
    if (!program || !g_spawn_async_with_pipes(NULL, arguments, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_DO_NOT_REAP_CHILD, NULL,
                                              NULL, &pid, &to_wine, from_wine, NULL, NULL))
        pid = 0;
    g_free(program);
    g_free(folder);
    g_free(self);
    return pid;
}

int main(void)
{
    Lines input = { STDIN_FILENO, g_string_new(NULL) }, output = { -1, g_string_new(NULL) };
    int type;
    socklen_t size = sizeof type;
    char *line;

    signal(SIGPIPE, SIG_IGN);
    if (getsockopt(STDIN_FILENO, SOL_SOCKET, SO_TYPE, &type, &size) == 0)
        answers = STDIN_FILENO;
    if (!start_wine(&output.fd))
        return 1;
    for (gboolean shown = FALSE; !shown;) {
        while (!(line = take_line(&input)))
            if (!read_more(&input))
                return 1;
        if (!strcmp(line, "show")) {
            put(to_wine, "show", NULL);
            shown = TRUE;
        } else {
            pass_on(line);
        }
        g_free(line);
    }
    struct pollfd fds[2] = { { output.fd, POLLIN, 0 }, { STDIN_FILENO, POLLIN, 0 } };
    for (;;) {
        while ((line = take_line(&input))) {
            if (!strcmp(line, "raise"))
                put(to_wine, "raise", NULL);
            g_free(line);
        }
        if (poll(fds, 2, -1) < 0 && errno != EINTR)
            return 1;
        if (fds[1].revents && !read_more(&input)) { /* The application no longer wants it. */
            close(to_wine);
            return 0;
        }
        if (fds[0].revents) {
            const gboolean more = read_more(&output);
            while ((line = take_line(&output))) {
                answer(line);
                g_free(line);
            }
            if (!more)
                return 0;
        }
    }
}
