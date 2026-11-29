#include "editor.h"

static void update_tab_and_status(EditorState *state)
{
    if (!state)
        return;

    if (state->tab_bar)
    {
        GtkWidget *row = gtk_widget_get_parent(state->tab_bar);
        if (row)
            gtk_widget_set_visible(row, state->tabs && state->tabs->len > 1);
    }

    for (guint i = 0; state->tabs && i < state->tabs->len; i++)
    {
        EditorTab *t = g_ptr_array_index(state->tabs, i);
        char *base = t->file_path ? g_path_get_basename(t->file_path) : g_strdup("Untitled");
        char *lbl = t->modified ? g_strdup_printf("• %s", base) : g_strdup(base);
        gtk_label_set_text(GTK_LABEL(t->tab_label), lbl);
        g_free(base);
        g_free(lbl);

        if (t == state->active_tab)
            gtk_widget_add_css_class(t->tab_btn, "active");
        else
            gtk_widget_remove_css_class(t->tab_btn, "active");
    }

    EditorTab *cur = state->active_tab;
    if (!cur)
        return;

    if (state->title_label)
    {
        char *base = cur->file_path ? g_path_get_basename(cur->file_path) : g_strdup("Untitled");
        char *ttl = cur->modified ? g_strdup_printf("• %s — Blurred Editor", base)
                                  : g_strdup_printf("%s — Blurred Editor", base);
        gtk_label_set_text(GTK_LABEL(state->title_label), ttl);
        g_free(base);
        g_free(ttl);
    }

    if (state->status_label && cur->buffer)
    {
        GtkTextMark *ins = gtk_text_buffer_get_insert(cur->buffer);
        GtkTextIter iter;
        gtk_text_buffer_get_iter_at_mark(cur->buffer, &iter, ins);
        int line = gtk_text_iter_get_line(&iter) + 1;
        int col = gtk_text_iter_get_line_offset(&iter) + 1;
        int total_lines = gtk_text_buffer_get_line_count(cur->buffer);

        char *st = g_strdup_printf("Ln %d, Col %d   •   %d lines   •   %s   •   UTF-8",
                                   line, col, total_lines, cur->lang_name ? cur->lang_name : "Plain Text");
        gtk_label_set_text(GTK_LABEL(state->status_label), st);
        g_free(st);
    }

    if (cur->gutter)
        gtk_widget_queue_draw(cur->gutter);
}

static void on_draw_line_gutter(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user_data)
{
    (void)area;
    EditorTab *tab = (EditorTab *)user_data;
    if (!tab || !tab->text_view || !tab->buffer || width <= 4 || height <= 4)
        return;

    const BlurredSharedTheme *bt = blurred_theme_get();
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_BEST);

    /* Subtle separator line on right edge of gutter */
    if (bt->is_light)
        cairo_set_source_rgba(cr, 0.12, 0.15, 0.22, 0.12);
    else
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.10);
    cairo_move_to(cr, width - 0.5, 0);
    cairo_line_to(cr, width - 0.5, height);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    GtkTextMark *ins = gtk_text_buffer_get_insert(tab->buffer);
    GtkTextIter cur_it;
    gtk_text_buffer_get_iter_at_mark(tab->buffer, &cur_it, ins);
    int active_line = gtk_text_iter_get_line(&cur_it);

    GdkRectangle vis;
    gtk_text_view_get_visible_rect(GTK_TEXT_VIEW(tab->text_view), &vis);

    GtkTextIter iter;
    gtk_text_view_get_line_at_y(GTK_TEXT_VIEW(tab->text_view), &iter, vis.y, NULL);

    cairo_select_font_face(cr, "Monospace", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 12.0);

    while (!gtk_text_iter_is_end(&iter))
    {
        int line_y = 0, line_h = 0;
        gtk_text_view_get_line_yrange(GTK_TEXT_VIEW(tab->text_view), &iter, &line_y, &line_h);
        if (line_y > vis.y + vis.height)
            break;

        int win_x = 0, win_y = 0;
        gtk_text_view_buffer_to_window_coords(GTK_TEXT_VIEW(tab->text_view),
                                              GTK_TEXT_WINDOW_WIDGET, 0, line_y, &win_x, &win_y);

        int line_num = gtk_text_iter_get_line(&iter);
        if (line_num == active_line)
            cairo_set_source_rgba(cr, bt->accent_mid.red, bt->accent_mid.green, bt->accent_mid.blue, 0.98);
        else if (bt->is_light)
            cairo_set_source_rgba(cr, 0.16, 0.20, 0.28, 0.48);
        else
            cairo_set_source_rgba(cr, 0.92, 0.95, 1.0, 0.42);

        char num_buf[24];
        g_snprintf(num_buf, sizeof(num_buf), "%d", line_num + 1);
        cairo_text_extents_t ext;
        cairo_text_extents(cr, num_buf, &ext);
        cairo_move_to(cr, width - ext.width - 10.0, win_y + line_h * 0.76);
        cairo_show_text(cr, num_buf);

        if (!gtk_text_iter_forward_line(&iter))
            break;
    }
}

static void on_buffer_changed(GtkTextBuffer *buf, gpointer user_data)
{
    (void)buf;
    EditorState *state = (EditorState *)user_data;
    if (state && state->active_tab)
    {
        state->active_tab->modified = TRUE;
        editor_apply_syntax_highlighting(state->active_tab);
        update_tab_and_status(state);
    }
}

static void on_cursor_moved(GObject *obj, GParamSpec *pspec, gpointer user_data)
{
    (void)obj;
    (void)pspec;
    update_tab_and_status((EditorState *)user_data);
}

static void on_text_vscroll(GtkAdjustment *adj, gpointer user_data)
{
    (void)adj;
    EditorTab *tab = (EditorTab *)user_data;
    if (tab && tab->gutter)
        gtk_widget_queue_draw(tab->gutter);
}

static void switch_to_tab(EditorState *state, EditorTab *tab)
{
    if (!state || !tab)
        return;
    state->active_tab = tab;
    gtk_stack_set_visible_child(GTK_STACK(state->doc_stack), tab->page_box);
    update_tab_and_status(state);
    gtk_widget_grab_focus(tab->text_view);
}

static void on_tab_btn_clicked(GtkButton *btn, gpointer user_data)
{
    EditorState *state = (EditorState *)user_data;
    EditorTab *tab = g_object_get_data(G_OBJECT(btn), "editor-tab");
    switch_to_tab(state, tab);
}

static EditorTab *editor_add_new_tab(EditorState *state, const char *path_or_null)
{
    EditorTab *tab = g_new0(EditorTab, 1);
    tab->lang_name = (char *)editor_detect_language(path_or_null);

    /* Tab Button in Tab Bar */
    GtkWidget *tbtn = gtk_button_new();
    gtk_widget_add_css_class(tbtn, "editor-tab-btn");
    GtkWidget *tlbl = gtk_label_new("Untitled");
    gtk_button_set_child(GTK_BUTTON(tbtn), tlbl);
    g_object_set_data(G_OBJECT(tbtn), "editor-tab", tab);
    g_signal_connect(tbtn, "clicked", G_CALLBACK(on_tab_btn_clicked), state);
    gtk_box_append(GTK_BOX(state->tab_bar), tbtn);

    tab->tab_btn = tbtn;
    tab->tab_label = tlbl;

    /* Page Box: Cairo Line Number Gutter + GtkTextView */
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(page, TRUE);
    gtk_widget_set_vexpand(page, TRUE);

    GtkWidget *gutter = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(gutter), 48);
    gtk_widget_set_vexpand(gutter, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(gutter), on_draw_line_gutter, tab, NULL);
    blurred_theme_register_canvas(gutter);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(scroll, TRUE);
    gtk_widget_set_vexpand(scroll, TRUE);

    GtkWidget *tv = gtk_text_view_new();
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(tv), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(tv), 12);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(tv), 16);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(tv), 10);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(tv), 16);
    gtk_widget_add_css_class(tv, "editor-text-view");

    GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
    tab->page_box = page;
    tab->gutter = gutter;
    tab->text_view = tv;
    tab->buffer = buf;

    if (path_or_null)
        editor_load_tab_from_path(tab, path_or_null, NULL);

    g_signal_connect(buf, "changed", G_CALLBACK(on_buffer_changed), state);
    g_signal_connect(buf, "notify::cursor-position", G_CALLBACK(on_cursor_moved), state);

    GtkAdjustment *vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll));
    if (vadj)
        g_signal_connect(vadj, "value-changed", G_CALLBACK(on_text_vscroll), tab);

    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), tv);
    gtk_box_append(GTK_BOX(page), gutter);
    gtk_box_append(GTK_BOX(page), scroll);

    gtk_stack_add_child(GTK_STACK(state->doc_stack), page);
    g_ptr_array_add(state->tabs, tab);
    switch_to_tab(state, tab);
    return tab;
}

static void on_new_tab_clicked(GtkButton *b, gpointer u)
{
    (void)b;
    editor_add_new_tab((EditorState *)u, NULL);
}

static void on_close_tab_clicked(GtkButton *b, gpointer u)
{
    (void)b;
    EditorState *state = (EditorState *)u;
    if (!state || !state->active_tab || state->tabs->len == 0)
        return;

    EditorTab *victim = state->active_tab;
    guint idx = 0;
    if (!g_ptr_array_find(state->tabs, victim, &idx))
        return;

    gtk_box_remove(GTK_BOX(state->tab_bar), victim->tab_btn);
    gtk_stack_remove(GTK_STACK(state->doc_stack), victim->page_box);
    g_free(victim->file_path);
    g_ptr_array_remove_index(state->tabs, idx);
    g_free(victim);

    if (state->tabs->len == 0)
    {
        state->active_tab = NULL;
        editor_add_new_tab(state, NULL);
    }
    else
    {
        guint next_idx = (idx > 0) ? idx - 1 : 0;
        switch_to_tab(state, g_ptr_array_index(state->tabs, next_idx));
    }
}

static void on_open_file_finish(GObject *src, GAsyncResult *res, gpointer u)
{
    EditorState *state = (EditorState *)u;
    g_autoptr(GFile) file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!file)
        return;
    char *path = g_file_get_path(file);
    if (path)
    {
        if (state->active_tab && !state->active_tab->file_path && !state->active_tab->modified &&
            gtk_text_buffer_get_char_count(state->active_tab->buffer) == 0)
        {
            editor_load_tab_from_path(state->active_tab, path, NULL);
            update_tab_and_status(state);
        }
        else
        {
            editor_add_new_tab(state, path);
        }
        g_free(path);
    }
}

static void on_open_clicked(GtkButton *b, gpointer u)
{
    (void)b;
    EditorState *state = (EditorState *)u;
    GtkFileDialog *dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, "Open Text File");
    gtk_file_dialog_open(dlg, GTK_WINDOW(state->window), NULL, on_open_file_finish, state);
    g_object_unref(dlg);
}

static void on_save_as_finish(GObject *src, GAsyncResult *res, gpointer u)
{
    EditorState *state = (EditorState *)u;
    g_autoptr(GFile) file = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (!file || !state->active_tab)
        return;
    char *path = g_file_get_path(file);
    if (path)
    {
        editor_save_tab_to_path(state->active_tab, path, NULL);
        update_tab_and_status(state);
        g_free(path);
    }
}

static void on_save_as_clicked(GtkButton *b, gpointer u)
{
    (void)b;
    EditorState *state = (EditorState *)u;
    if (!state->active_tab)
        return;
    GtkFileDialog *dlg = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dlg, "Save File As");
    gtk_file_dialog_save(dlg, GTK_WINDOW(state->window), NULL, on_save_as_finish, state);
    g_object_unref(dlg);
}

static void on_save_clicked(GtkButton *b, gpointer u)
{
    EditorState *state = (EditorState *)u;
    if (!state->active_tab)
        return;
    if (state->active_tab->file_path)
    {
        editor_save_tab_to_path(state->active_tab, state->active_tab->file_path, NULL);
        update_tab_and_status(state);
    }
    else
    {
        on_save_as_clicked(b, u);
    }
}

static void on_find_toggle_clicked(GtkButton *b, gpointer u)
{
    (void)b;
    EditorState *state = (EditorState *)u;
    gboolean vis = gtk_revealer_get_reveal_child(GTK_REVEALER(state->find_revealer));
    gtk_revealer_set_reveal_child(GTK_REVEALER(state->find_revealer), !vis);
    if (!vis)
        gtk_widget_grab_focus(state->find_entry);
}

static void on_find_next_clicked(GtkButton *b, gpointer u)
{
    (void)b;
    EditorState *state = (EditorState *)u;
    if (!state->active_tab || !state->find_entry)
        return;

    const char *needle = gtk_editable_get_text(GTK_EDITABLE(state->find_entry));
    if (!needle || !*needle)
        return;

    GtkTextBuffer *buf = state->active_tab->buffer;
    GtkTextIter cur, m_start, m_end, start;
    gtk_text_buffer_get_iter_at_mark(buf, &cur, gtk_text_buffer_get_insert(buf));

    if (gtk_text_iter_forward_search(&cur, needle, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &m_start, &m_end, NULL) ||
        (gtk_text_buffer_get_start_iter(buf, &start),
         gtk_text_iter_forward_search(&start, needle, GTK_TEXT_SEARCH_CASE_INSENSITIVE, &m_start, &m_end, NULL)))
    {
        gtk_text_buffer_select_range(buf, &m_end, &m_start);
        gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(state->active_tab->text_view), &m_start, 0.15, FALSE, 0.0, 0.0);
    }
}

static void on_replace_clicked(GtkButton *b, gpointer u)
{
    (void)b;
    EditorState *state = (EditorState *)u;
    if (!state->active_tab || !state->find_entry || !state->replace_entry)
        return;

    GtkTextBuffer *buf = state->active_tab->buffer;
    GtkTextIter s, e;
    if (gtk_text_buffer_get_selection_bounds(buf, &s, &e))
    {
        const char *rep = gtk_editable_get_text(GTK_EDITABLE(state->replace_entry));
        gtk_text_buffer_delete(buf, &s, &e);
        gtk_text_buffer_insert(buf, &s, rep ? rep : "", -1);
    }
    on_find_next_clicked(NULL, state);
}

static gboolean on_window_key_pressed(GtkEventControllerKey *ctrl, guint keyval, guint keycode,
                                      GdkModifierType mods, gpointer user_data)
{
    (void)ctrl;
    (void)keycode;
    EditorState *state = (EditorState *)user_data;
    if (!(mods & GDK_CONTROL_MASK))
        return FALSE;

    if (keyval == GDK_KEY_n || keyval == GDK_KEY_N) { on_new_tab_clicked(NULL, state); return TRUE; }
    if (keyval == GDK_KEY_o || keyval == GDK_KEY_O) { on_open_clicked(NULL, state); return TRUE; }
    if (keyval == GDK_KEY_s || keyval == GDK_KEY_S)
    {
        if (mods & GDK_SHIFT_MASK) on_save_as_clicked(NULL, state);
        else on_save_clicked(NULL, state);
        return TRUE;
    }
    if (keyval == GDK_KEY_w || keyval == GDK_KEY_W) { on_close_tab_clicked(NULL, state); return TRUE; }
    if (keyval == GDK_KEY_f || keyval == GDK_KEY_F || keyval == GDK_KEY_h || keyval == GDK_KEY_H)
    {
        on_find_toggle_clicked(NULL, state);
        return TRUE;
    }
    return FALSE;
}

/* 8-Way Borderless Window Edge Resize */
static gboolean detect_resize_edge(GtkWidget *window, double x, double y, GdkSurfaceEdge *out_edge)
{
    int w = gtk_widget_get_width(window);
    int h = gtk_widget_get_height(window);
    const double margin = 10.0;
    if (gtk_window_is_maximized(GTK_WINDOW(window)))
        return FALSE;

    gboolean left = (x >= 0 && x <= margin);
    gboolean right = (x >= w - margin && x <= w);
    gboolean top = (y >= 0 && y <= margin);
    gboolean bottom = (y >= h - margin && y <= h);

    if (top && left)     { *out_edge = GDK_SURFACE_EDGE_NORTH_WEST; return TRUE; }
    if (top && right)    { *out_edge = GDK_SURFACE_EDGE_NORTH_EAST; return TRUE; }
    if (bottom && left)  { *out_edge = GDK_SURFACE_EDGE_SOUTH_WEST; return TRUE; }
    if (bottom && right) { *out_edge = GDK_SURFACE_EDGE_SOUTH_EAST; return TRUE; }
    if (left)            { *out_edge = GDK_SURFACE_EDGE_WEST;       return TRUE; }
    if (right)           { *out_edge = GDK_SURFACE_EDGE_EAST;       return TRUE; }
    if (top)             { *out_edge = GDK_SURFACE_EDGE_NORTH;      return TRUE; }
    if (bottom)          { *out_edge = GDK_SURFACE_EDGE_SOUTH;      return TRUE; }
    return FALSE;
}

static const char *cursor_name_for_edge(GdkSurfaceEdge edge)
{
    switch (edge)
    {
    case GDK_SURFACE_EDGE_NORTH_WEST: return "nw-resize";
    case GDK_SURFACE_EDGE_SOUTH_EAST: return "se-resize";
    case GDK_SURFACE_EDGE_NORTH_EAST: return "ne-resize";
    case GDK_SURFACE_EDGE_SOUTH_WEST: return "sw-resize";
    case GDK_SURFACE_EDGE_WEST:       return "w-resize";
    case GDK_SURFACE_EDGE_EAST:       return "e-resize";
    case GDK_SURFACE_EDGE_NORTH:      return "n-resize";
    case GDK_SURFACE_EDGE_SOUTH:      return "s-resize";
    default:                          return "default";
    }
}

static const char *active_resize_cursor = NULL;

static void apply_resize_cursor_at(GtkWidget *overlay, double x, double y)
{
    GtkWidget *window = gtk_widget_get_ancestor(overlay, GTK_TYPE_WINDOW);
    if (!window)
        return;

    GtkNative *native = gtk_widget_get_native(window);
    GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;

    graphene_point_t pt_in = GRAPHENE_POINT_INIT((float)x, (float)y);
    graphene_point_t pt_win;
    if (!gtk_widget_compute_point(overlay, window, &pt_in, &pt_win))
        pt_win = pt_in;

    GdkSurfaceEdge edge;
    if (detect_resize_edge(window, pt_win.x, pt_win.y, &edge))
    {
        const char *cname = cursor_name_for_edge(edge);
        gtk_widget_set_cursor_from_name(window, cname);
        gtk_widget_set_cursor_from_name(overlay, cname);
        if (surface && g_strcmp0(active_resize_cursor, cname) != 0)
        {
            GdkCursor *cursor = gdk_cursor_new_from_name(cname, NULL);
            if (cursor)
            {
                gdk_surface_set_cursor(surface, cursor);
                g_object_unref(cursor);
            }
            active_resize_cursor = cname;
        }
    }
    else if (active_resize_cursor != NULL)
    {
        gtk_widget_set_cursor_from_name(window, NULL);
        gtk_widget_set_cursor_from_name(overlay, NULL);
        if (surface)
            gdk_surface_set_cursor(surface, NULL);
        active_resize_cursor = NULL;
    }
}

static void on_ed_pointer_motion(GtkEventControllerMotion *c, double x, double y, gpointer u)
{
    (void)c;
    apply_resize_cursor_at(GTK_WIDGET(u), x, y);
}

static void on_ed_pointer_leave(GtkEventControllerMotion *c, gpointer u)
{
    (void)c;
    GtkWidget *overlay = GTK_WIDGET(u);
    GtkWidget *window = gtk_widget_get_ancestor(overlay, GTK_TYPE_WINDOW);
    if (window)
    {
        gtk_widget_set_cursor_from_name(window, NULL);
        GtkNative *native = gtk_widget_get_native(window);

GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;
if (surface)
gdk_surface_set_cursor(surface, NULL);
}
gtk_widget_set_cursor_from_name(overlay, NULL);
active_resize_cursor = NULL;
}
static void on_ed_border_pressed(GtkGestureClick *gesture, int n_press, double x, double y, gpointer user_data)
{
(void)n_press;
GtkWidget *window = GTK_WIDGET(user_data);
GdkSurfaceEdge edge;
if (detect_resize_edge(window, x, y, &edge))
{
GtkNative *native = gtk_widget_get_native(window);
GdkSurface *surface = gtk_native_get_surface(native);
GdkEvent *event = gtk_gesture_get_last_event(GTK_GESTURE(gesture), NULL);
if (GDK_IS_TOPLEVEL(surface) && event != NULL)
{
GdkDevice *device = gdk_event_get_device(event);
guint32 timestamp = gdk_event_get_time(event);
gdk_toplevel_begin_resize(GDK_TOPLEVEL(surface), edge, device, GDK_BUTTON_PRIMARY, x, y, timestamp);
gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
}
}
}
static void on_min_clicked(GtkButton *b, GtkWindow *w) { (void)b; gtk_window_minimize(w); }
static void on_max_clicked(GtkButton *b, GtkWindow *w)
{
(void)b;
if (gtk_window_is_maximized(w)) gtk_window_unmaximize(w);
else gtk_window_maximize(w);
}
static void on_close_clicked(GtkButton *b, GtkWindow *w) { (void)b; gtk_window_close(w); }
static void on_editor_destroy(GtkWidget *w, gpointer user_data)
{
(void)w;
EditorState *state = (EditorState *)user_data;
if (state && state->tabs)
{
for (guint i = 0; i < state->tabs->len; i++)
{
EditorTab *t = g_ptr_array_index(state->tabs, i);
g_free(t->file_path);
g_free(t);
}
g_ptr_array_free(state->tabs, TRUE);
state->tabs = NULL;
}
}
static void load_editor_css(void)
{
GtkCssProvider *provider = gtk_css_provider_new();
if (g_file_test("src/editor.css", G_FILE_TEST_EXISTS))
gtk_css_provider_load_from_path(provider, "src/editor.css");
else if (g_file_test(DATADIR "/editor.css", G_FILE_TEST_EXISTS))
gtk_css_provider_load_from_path(provider, DATADIR "/editor.css");
gtk_style_context_add_provider_for_display(
gdk_display_get_default(),
GTK_STYLE_PROVIDER(provider),
GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
g_object_unref(provider);
}
void activate_editor(GtkApplication *app, gpointer user_data)
{
(void)user_data;
load_editor_css();
active_resize_cursor = NULL;
EditorState *state = g_new0(EditorState, 1);
state->app = app;
state->tabs = g_ptr_array_new();
g_object_set_data_full(G_OBJECT(app), "editor-state", state, g_free);
GtkWidget *win = gtk_application_window_new(app);
gtk_window_set_title(GTK_WINDOW(win), "Blurred Editor");
gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
gtk_window_set_default_size(GTK_WINDOW(win), 980, 700);
gtk_widget_set_size_request(win, 780, 520);
gtk_widget_add_css_class(win, "blurred-editor-window");
state->window = win;
g_signal_connect(win, "destroy", G_CALLBACK(on_editor_destroy), state);
GtkEventController *kctrl = gtk_event_controller_key_new();
gtk_event_controller_set_propagation_phase(kctrl, GTK_PHASE_CAPTURE);
g_signal_connect(kctrl, "key-pressed", G_CALLBACK(on_window_key_pressed), state);
gtk_widget_add_controller(win, kctrl);
GtkWidget *overlay = gtk_overlay_new();
GtkEventController *mctrl = gtk_event_controller_motion_new();
gtk_event_controller_set_propagation_phase(mctrl, GTK_PHASE_CAPTURE);
g_signal_connect(mctrl, "motion", G_CALLBACK(on_ed_pointer_motion), overlay);
g_signal_connect(mctrl, "leave", G_CALLBACK(on_ed_pointer_leave), overlay);
gtk_widget_add_controller(overlay, mctrl);
GtkGesture *rclick = gtk_gesture_click_new();
gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(rclick), GDK_BUTTON_PRIMARY);
gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(rclick), GTK_PHASE_CAPTURE);
g_signal_connect(rclick, "pressed", G_CALLBACK(on_ed_border_pressed), win);
gtk_widget_add_controller(overlay, GTK_EVENT_CONTROLLER(rclick));
GtkWidget *bg = gtk_drawing_area_new();
gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(bg), on_draw_editor_chrome, NULL, NULL);
blurred_theme_register_canvas(bg);
gtk_overlay_set_child(GTK_OVERLAY(overlay), bg);
GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
gtk_widget_add_css_class(root, "editor-root-box");
/* Full-Height Sculpted Concave Header */
GtkWidget *wh = gtk_window_handle_new();
GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
gtk_widget_set_margin_top(header, 27);
gtk_widget_set_margin_start(header, 16);
gtk_widget_set_margin_end(header, 16);
GtkWidget *new_btn = gtk_button_new_with_label("+ New");
GtkWidget *open_btn = gtk_button_new_with_label("Open");
GtkWidget *save_btn = gtk_button_new_with_label("Save");
GtkWidget *find_btn = gtk_button_new_with_label("Find");
gtk_widget_add_css_class(new_btn, "editor-pill-btn");
gtk_widget_add_css_class(open_btn, "editor-pill-btn");
gtk_widget_add_css_class(save_btn, "editor-primary-btn");
gtk_widget_add_css_class(find_btn, "editor-pill-btn");
g_signal_connect(new_btn, "clicked", G_CALLBACK(on_new_tab_clicked), state);
g_signal_connect(open_btn, "clicked", G_CALLBACK(on_open_clicked), state);
g_signal_connect(save_btn, "clicked", G_CALLBACK(on_save_clicked), state);
g_signal_connect(find_btn, "clicked", G_CALLBACK(on_find_toggle_clicked), state);
GtkWidget *ttl = gtk_label_new("Untitled — Blurred Editor");
gtk_widget_set_hexpand(ttl, TRUE);
gtk_widget_set_halign(ttl, GTK_ALIGN_CENTER);
gtk_label_set_ellipsize(GTK_LABEL(ttl), PANGO_ELLIPSIZE_MIDDLE);
gtk_widget_add_css_class(ttl, "editor-title");
state->title_label = ttl;
GtkWidget *win_ctrl = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
gtk_widget_set_valign(win_ctrl, GTK_ALIGN_CENTER);
gtk_widget_add_css_class(win_ctrl, "editor-win-ctrl");
GtkWidget *min_b = gtk_button_new_from_icon_name("window-minimize-symbolic");
GtkWidget *max_b = gtk_button_new_from_icon_name("window-maximize-symbolic");
GtkWidget *cls_b = gtk_button_new_from_icon_name("window-close-symbolic");
gtk_widget_add_css_class(min_b, "editor-win-btn");
gtk_widget_add_css_class(max_b, "editor-win-btn");
gtk_widget_add_css_class(cls_b, "editor-win-btn");
gtk_widget_set_size_request(min_b, 30, 30);
gtk_widget_set_size_request(max_b, 30, 30);
gtk_widget_set_size_request(cls_b, 30, 30);
g_signal_connect(min_b, "clicked", G_CALLBACK(on_min_clicked), win);
g_signal_connect(max_b, "clicked", G_CALLBACK(on_max_clicked), win);
g_signal_connect(cls_b, "clicked", G_CALLBACK(on_close_clicked), win);
gtk_box_append(GTK_BOX(win_ctrl), min_b);
gtk_box_append(GTK_BOX(win_ctrl), max_b);
gtk_box_append(GTK_BOX(win_ctrl), cls_b);
gtk_box_append(GTK_BOX(header), new_btn);
gtk_box_append(GTK_BOX(header), open_btn);
gtk_box_append(GTK_BOX(header), save_btn);
gtk_box_append(GTK_BOX(header), find_btn);
gtk_box_append(GTK_BOX(header), ttl);
gtk_box_append(GTK_BOX(header), win_ctrl);
gtk_window_handle_set_child(GTK_WINDOW_HANDLE(wh), header);
gtk_box_append(GTK_BOX(root), wh);
/* Tab Bar */
GtkWidget *tab_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
gtk_widget_set_margin_start(tab_row, 18);
gtk_widget_set_margin_end(tab_row, 18);
gtk_widget_set_margin_top(tab_row, 10);
GtkWidget *tbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
gtk_widget_set_hexpand(tbar, TRUE);
state->tab_bar = tbar;
GtkWidget *close_tab_btn = gtk_button_new_with_label("Close Tab");
gtk_widget_add_css_class(close_tab_btn, "editor-tab-btn");
g_signal_connect(close_tab_btn, "clicked", G_CALLBACK(on_close_tab_clicked), state);
gtk_box_append(GTK_BOX(tab_row), tbar);
gtk_box_append(GTK_BOX(tab_row), close_tab_btn);
gtk_box_append(GTK_BOX(root), tab_row);
/* Collapsible Find & Replace Bar */
GtkWidget *frev = gtk_revealer_new();
gtk_revealer_set_transition_type(GTK_REVEALER(frev), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
GtkWidget *fbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
gtk_widget_set_margin_start(fbox, 16);
gtk_widget_set_margin_end(fbox, 16);
GtkWidget *fe = gtk_entry_new();
gtk_entry_set_placeholder_text(GTK_ENTRY(fe), "Find text...");
gtk_widget_set_hexpand(fe, TRUE);
g_signal_connect(fe, "activate", G_CALLBACK(on_find_next_clicked), state);
state->find_entry = fe;
GtkWidget *re = gtk_entry_new();
gtk_entry_set_placeholder_text(GTK_ENTRY(re), "Replace with...");
gtk_widget_set_hexpand(re, TRUE);
state->replace_entry = re;
GtkWidget *fnext = gtk_button_new_with_label("Find Next");
GtkWidget *rep_b = gtk_button_new_with_label("Replace");
gtk_widget_add_css_class(fnext, "editor-pill-btn");
gtk_widget_add_css_class(rep_b, "editor-pill-btn");
g_signal_connect(fnext, "clicked", G_CALLBACK(on_find_next_clicked), state);
g_signal_connect(rep_b, "clicked", G_CALLBACK(on_replace_clicked), state);
gtk_box_append(GTK_BOX(fbox), fe);
gtk_box_append(GTK_BOX(fbox), re);
gtk_box_append(GTK_BOX(fbox), fnext);
gtk_box_append(GTK_BOX(fbox), rep_b);
gtk_revealer_set_child(GTK_REVEALER(frev), fbox);
state->find_revealer = frev;
gtk_box_append(GTK_BOX(root), frev);
/* Document Stack */
GtkWidget *dstack = gtk_stack_new();
gtk_widget_set_vexpand(dstack, TRUE);
gtk_widget_set_hexpand(dstack, TRUE);
state->doc_stack = dstack;
gtk_box_append(GTK_BOX(root), dstack);
/* Bottom Status Bar */
GtkWidget *st_lbl = gtk_label_new("Ln 1, Col 1   •   Plain Text   •   UTF-8");
gtk_widget_set_halign(st_lbl, GTK_ALIGN_CENTER);
gtk_widget_add_css_class(st_lbl, "editor-status-lbl");
state->status_label = st_lbl;
gtk_box_append(GTK_BOX(root), st_lbl);
gtk_overlay_add_overlay(GTK_OVERLAY(overlay), root);
gtk_overlay_set_measure_overlay(GTK_OVERLAY(overlay), root, TRUE);
gtk_window_set_child(GTK_WINDOW(win), overlay);
editor_add_new_tab(state, NULL);
gtk_window_present(GTK_WINDOW(win));
}
void editor_open_path_from_cli(GtkApplication *app, const char *path)
{
EditorState *state = g_object_get_data(G_OBJECT(app), "editor-state");
if (!state || !path)
return;
if (state->active_tab && !state->active_tab->file_path && !state->active_tab->modified &&
gtk_text_buffer_get_char_count(state->active_tab->buffer) == 0)
{
editor_load_tab_from_path(state->active_tab, path, NULL);
update_tab_and_status(state);
}
else
{
editor_add_new_tab(state, path);
}
}
