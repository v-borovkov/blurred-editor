#include "../src/editor.h"

static void test_editor_load_save_and_syntax(void)
{
    char *tmp_dir = g_dir_make_tmp("blurred_editor_test_XXXXXX", NULL);
    char *src_file = g_build_filename(tmp_dir, "hello.c", NULL);
    char *out_file = g_build_filename(tmp_dir, "saved.c", NULL);

    g_file_set_contents(src_file, "#include <stdio.h>\nint main(void) { return 0; }\n", -1, NULL);

    EditorTab tab;
    memset(&tab, 0, sizeof(tab));
    tab.buffer = gtk_text_buffer_new(NULL);

    GError *err = NULL;
    g_assert_true(editor_load_tab_from_path(&tab, src_file, &err));
    g_assert_no_error(err);
    g_assert_cmpstr(tab.lang_name, ==, "C / C++");
    g_assert_false(tab.modified);

    g_assert_true(editor_save_tab_to_path(&tab, out_file, &err));
    g_assert_no_error(err);
    g_assert_true(g_file_test(out_file, G_FILE_TEST_EXISTS));

    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 900, 680);
    cairo_t *cr = cairo_create(surf);
    on_draw_editor_chrome(NULL, cr, 900, 680, NULL);
    g_assert_cmpint(cairo_status(cr), ==, CAIRO_STATUS_SUCCESS);
    cairo_destroy(cr);
    cairo_surface_destroy(surf);

    g_object_unref(tab.buffer);
    g_free(tab.file_path);
    g_free(src_file);
    g_free(out_file);
    g_free(tmp_dir);
}

int main(int argc, char **argv)
{
    g_setenv("GSK_RENDERER", "cairo", FALSE);
    g_setenv("GTK_A11Y", "none", FALSE);
    g_test_init(&argc, &argv, NULL);
    gtk_init();

    g_test_add_func("/editor/load_save_and_syntax", test_editor_load_save_and_syntax);
    return g_test_run();
}
