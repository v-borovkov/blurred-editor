#include "editor.h"
#include <string.h>

const char *editor_detect_language(const char *path)
{
    if (!path)
        return "Plain Text";
    if (g_str_has_suffix(path, ".c") || g_str_has_suffix(path, ".h") ||
        g_str_has_suffix(path, ".cpp") || g_str_has_suffix(path, ".hpp"))
        return "C / C++";
    if (g_str_has_suffix(path, ".py"))
        return "Python";
    if (g_str_has_suffix(path, ".sh") || g_str_has_suffix(path, "Makefile"))
        return "Shell / Build";
    if (g_str_has_suffix(path, ".json"))
        return "JSON";
    if (g_str_has_suffix(path, ".ini") || g_str_has_suffix(path, ".toml") || g_str_has_suffix(path, ".conf"))
        return "Config / INI";
    if (g_str_has_suffix(path, ".md"))
        return "Markdown";
    if (g_str_has_suffix(path, ".css"))
        return "CSS";
    return "Plain Text";
}

static void ensure_syntax_tags(GtkTextBuffer *buf)
{
    GtkTextTagTable *tt = gtk_text_buffer_get_tag_table(buf);
    const BlurredSharedTheme *bt = blurred_theme_get();

    GtkTextTag *t_kw = gtk_text_tag_table_lookup(tt, "syn-kw");
    if (!t_kw)
        t_kw = gtk_text_buffer_create_tag(buf, "syn-kw", "weight", PANGO_WEIGHT_BOLD, NULL);
    g_object_set(t_kw, "foreground", bt->is_light ? "#1D4ED8" : "#60A5FA", NULL);

    GtkTextTag *t_str = gtk_text_tag_table_lookup(tt, "syn-str");
    if (!t_str)
        t_str = gtk_text_buffer_create_tag(buf, "syn-str", NULL);
    g_object_set(t_str, "foreground", bt->is_light ? "#B45309" : "#FBBF24", NULL);

    GtkTextTag *t_cmt = gtk_text_tag_table_lookup(tt, "syn-cmt");
    if (!t_cmt)
        t_cmt = gtk_text_buffer_create_tag(buf, "syn-cmt", "style", PANGO_STYLE_ITALIC, NULL);
    g_object_set(t_cmt, "foreground", bt->is_light ? "#64748B" : "#94A3B8", NULL);

    GtkTextTag *t_pre = gtk_text_tag_table_lookup(tt, "syn-pre");
    if (!t_pre)
        t_pre = gtk_text_buffer_create_tag(buf, "syn-pre", NULL);
    g_object_set(t_pre, "foreground", bt->is_light ? "#059669" : "#34D399", NULL);
}

static void tag_regex_matches(GtkTextBuffer *buf, const char *text, const char *pattern, const char *tag_name)
{
    g_autoptr(GRegex) rx = g_regex_new(pattern, G_REGEX_MULTILINE, 0, NULL);
    if (!rx)
        return;

    g_autoptr(GMatchInfo) mi = NULL;
    if (!g_regex_match(rx, text, 0, &mi))
        return;

    while (g_match_info_matches(mi))
    {
        int start_b = 0, end_b = 0;
        if (g_match_info_fetch_pos(mi, 0, &start_b, &end_b) && end_b > start_b)
        {
            glong start_c = g_utf8_pointer_to_offset(text, text + start_b);
            glong end_c = g_utf8_pointer_to_offset(text, text + end_b);
            GtkTextIter it1, it2;
            gtk_text_buffer_get_iter_at_offset(buf, &it1, (int)start_c);
            gtk_text_buffer_get_iter_at_offset(buf, &it2, (int)end_c);
            gtk_text_buffer_apply_tag_by_name(buf, tag_name, &it1, &it2);
        }
        g_match_info_next(mi, NULL);
    }
}

void editor_apply_syntax_highlighting(EditorTab *tab)
{
    if (!tab || !tab->buffer)
        return;

    ensure_syntax_tags(tab->buffer);

    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(tab->buffer, &start, &end);
    gtk_text_buffer_remove_all_tags(tab->buffer, &start, &end);

    char *text = gtk_text_buffer_get_text(tab->buffer, &start, &end, FALSE);
    if (!text || !*text)
    {
        g_free(text);
        return;
    }

    /* Preprocessor / Section headers */
    tag_regex_matches(tab->buffer, text, "^[ \\t]*#include.*$|^[ \\t]*#define.*$|^\\[[^\\]\\n]+\\]", "syn-pre");
    /* Keywords */
    tag_regex_matches(tab->buffer, text,
                      "\\b(if|else|for|while|return|void|int|char|double|float|long|const|static|struct|typedef|enum|sizeof|NULL|TRUE|FALSE|def|class|import|from|elif|try|except|with|as|let|fn|pub|use|function|var|export)\\b",
                      "syn-kw");
    /* Quoted strings */
    tag_regex_matches(tab->buffer, text, "\"([^\"\\\\]|\\\\.)*\"|'([^'\\\\]|\\\\.)*'", "syn-str");
    /* Comments */
    tag_regex_matches(tab->buffer, text, "//[^\\n]*|/\\*([^*]|\\*+[^*/])*\\*+/|^[ \\t]*#(?!(include|define|ifdef|ifndef|endif|pragma)).*$", "syn-cmt");

    g_free(text);
}

gboolean editor_load_tab_from_path(EditorTab *tab, const char *path, GError **error)
{
    if (!tab || !path)
        return FALSE;

    char *contents = NULL;
    gsize len = 0;
    if (!g_file_get_contents(path, &contents, &len, error))
        return FALSE;

    if (!g_utf8_validate(contents, (gssize)len, NULL))
    {
        g_free(contents);
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "File is not valid UTF-8 text");
        return FALSE;
    }

    gtk_text_buffer_set_text(tab->buffer, contents, (gint)len);
    g_free(contents);

    g_free(tab->file_path);
    tab->file_path = g_strdup(path);
    tab->lang_name = (char *)editor_detect_language(path);
    tab->modified = FALSE;
    editor_apply_syntax_highlighting(tab);
    return TRUE;
}

gboolean editor_save_tab_to_path(EditorTab *tab, const char *path, GError **error)
{
    if (!tab || !path || !tab->buffer)
        return FALSE;

    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(tab->buffer, &start, &end);
    char *text = gtk_text_buffer_get_text(tab->buffer, &start, &end, FALSE);

    gboolean ok = g_file_set_contents(path, text ? text : "", -1, error);
    g_free(text);
    if (!ok)
        return FALSE;

    if (tab->file_path != path)
    {
        g_free(tab->file_path);
        tab->file_path = g_strdup(path);
    }
    tab->lang_name = (char *)editor_detect_language(path);
    tab->modified = FALSE;
    editor_apply_syntax_highlighting(tab);
    return TRUE;
}
