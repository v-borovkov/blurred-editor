#ifndef EDITOR_H
#define EDITOR_H

#include <gtk/gtk.h>
#include "blurred_theme.h"

typedef struct {
    GtkWidget *tab_btn;
    GtkWidget *tab_label;
    GtkWidget *page_box;
    GtkWidget *gutter;
    GtkWidget *text_view;
    GtkTextBuffer *buffer;
    char *file_path;
    char *lang_name;
    gboolean modified;
} EditorTab;

typedef struct {
    GtkApplication *app;
    GtkWidget *window;
    GtkWidget *tab_bar;
    GtkWidget *doc_stack;
    GtkWidget *find_revealer;
    GtkWidget *find_entry;
    GtkWidget *replace_entry;
    GtkWidget *status_label;
    GtkWidget *title_label;

    GPtrArray *tabs;
    EditorTab *active_tab;
    int untitled_counter;
} EditorState;

/* editor_squircle.c */
void on_draw_editor_chrome(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data);

/* editor_doc.c */
const char *editor_detect_language(const char *path);
void editor_apply_syntax_highlighting(EditorTab *tab);
gboolean editor_load_tab_from_path(EditorTab *tab, const char *path, GError **error);
gboolean editor_save_tab_to_path(EditorTab *tab, const char *path, GError **error);

/* editor_ui.c */
void activate_editor(GtkApplication *app, gpointer user_data);
void editor_open_path_from_cli(GtkApplication *app, const char *path);

#endif
