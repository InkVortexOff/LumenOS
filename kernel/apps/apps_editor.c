#include "shell.h"
#include "arch.h"
#include "lib.h"
#include "fb.h"
#include "inkfs.h"

extern const char *g_tpl_editor;

typedef struct {
    char path[512];
    char *buf;
    int len, cap;
    int cursor;
    int scroll_x, scroll_y;
    int modified;
    int view_w, view_h;
} EditorState;

static EditorState g_ed;

#define ED_LH 22
#define ED_GUTTER 46

static const char *ed_base(const char *path) {
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

void app_editor_title(char *buf, int n) {
    if (!g_ed.path[0]) { ksnprintf(buf, (size_t)n, "Редактор"); return; }
    ksnprintf(buf, (size_t)n, "%s%s — Редактор", ed_base(g_ed.path), g_ed.modified ? " •" : "");
}

static void ed_ensure(int need) {
    if (need < g_ed.cap) return;
    int nc = g_ed.cap ? g_ed.cap : 1024;
    while (nc < need) nc *= 2;
    char *nb = (char *)krealloc(g_ed.buf, (u64)nc);
    if (!nb) return;
    g_ed.buf = nb;
    g_ed.cap = nc;
}

void app_editor_open(const char *path) {
    if (!g_ed.buf) { g_ed.cap = 2048; g_ed.buf = (char *)kmalloc((u64)g_ed.cap); g_ed.buf[0] = 0; }
    strncpy(g_ed.path, path, sizeof(g_ed.path) - 1);
    g_ed.path[sizeof(g_ed.path) - 1] = 0;
    u32 len = 0;
    char *s = inkfs_readfile(path, &len);
    g_ed.len = 0;
    g_ed.cursor = 0;
    g_ed.modified = 0;
    g_ed.scroll_x = 0;
    g_ed.scroll_y = 0;
    if (s) {
        ed_ensure((int)len + 1);
        if (g_ed.buf) {
            memcpy(g_ed.buf, s, len);
            g_ed.len = (int)len;
            g_ed.buf[g_ed.len] = 0;
            g_ed.cursor = g_ed.len;
        }
        kfree(s);
    } else if (g_ed.buf) {
        g_ed.buf[0] = 0;
    }
    klog("[editor] open %s (%d bytes)\n", path, g_ed.len);
}

static void ed_save(void) {
    if (!g_ed.path[0] || !g_ed.buf) return;
    int r = inkfs_write(g_ed.path, g_ed.buf, (u32)g_ed.len);
    klog("[editor] save %s -> %d (%d bytes)\n", g_ed.path, r, g_ed.len);
    if (r >= 0) g_ed.modified = 0;
}

static void ed_insert(const char *s, int n) {
    ed_ensure(g_ed.len + n + 1);
    if (!g_ed.buf) return;
    memmove(g_ed.buf + g_ed.cursor + n, g_ed.buf + g_ed.cursor, (size_t)(g_ed.len - g_ed.cursor));
    memcpy(g_ed.buf + g_ed.cursor, s, (size_t)n);
    g_ed.cursor += n;
    g_ed.len += n;
    g_ed.buf[g_ed.len] = 0;
    g_ed.modified = 1;
}

static void ed_delete_range(int from, int to) {
    if (from < 0) from = 0;
    if (to > g_ed.len) to = g_ed.len;
    if (to <= from) return;
    memmove(g_ed.buf + from, g_ed.buf + to, (size_t)(g_ed.len - to));
    g_ed.len -= (to - from);
    g_ed.cursor = from;
    g_ed.buf[g_ed.len] = 0;
    g_ed.modified = 1;
}

static void ed_line_start_end(int *ls, int *le, int *pls, int *ple, int *next_ls) {
    int c = g_ed.cursor;
    int s = c;
    while (s > 0 && g_ed.buf[s - 1] != '\n') s--;
    int e = c;
    while (e < g_ed.len && g_ed.buf[e] != '\n') e++;
    if (ls) *ls = s;
    if (le) *le = e;
    if (pls) {
        if (s == 0) *pls = -1;
        else {
            int p = s - 1;
            while (p > 0 && g_ed.buf[p - 1] != '\n') p--;
            *pls = p;
        }
    }
    if (ple) {
        if (e >= g_ed.len) *ple = -1;
        else {
            int p = e + 1;
            while (p < g_ed.len && g_ed.buf[p] != '\n') p++;
            *ple = p;
        }
    }
    if (next_ls) *next_ls = (e < g_ed.len) ? e + 1 : -1;
}

static void ed_move_vertical(int dir) {
    int ls, le, pls, ple;
    ed_line_start_end(&ls, &le, &pls, &ple, NULL);
    int col = g_ed.cursor - ls;
    int tls = dir < 0 ? pls : (le < g_ed.len ? le + 1 : -1);
    if (tls < 0) return;
    int tle = tls;
    while (tle < g_ed.len && g_ed.buf[tle] != '\n') tle++;
    int c = tls + (col < tle - tls ? col : tle - tls);
    while (c > tls && c < tle && ((u8)g_ed.buf[c] & 0xC0) == 0x80) c--;
    g_ed.cursor = c;
}

static void ed_ensure_visible(void) {
    if (!g_ed.buf) return;
    int line = 0, line_start = 0;
    for (int i = 0; i < g_ed.cursor; i++) {
        if (g_ed.buf[i] == '\n') { line++; line_start = i + 1; }
    }
    int y = line * ED_LH;
    int vh = g_ed.view_h;
    if (vh > ED_LH) {
        if (y < g_ed.scroll_y) g_ed.scroll_y = y;
        if (y + ED_LH > g_ed.scroll_y + vh) g_ed.scroll_y = y + ED_LH - vh;
    }
    if (g_ed.scroll_y < 0) g_ed.scroll_y = 0;
    const FontFace *f = font_face(1, 14, 0);
    int cx = text_width_raw(f, g_ed.buf + line_start, g_ed.cursor - line_start);
    int vw = g_ed.view_w - ED_GUTTER - 20;
    if (vw > 40) {
        if (cx - g_ed.scroll_x > vw) g_ed.scroll_x = cx - vw + 8;
        if (cx - g_ed.scroll_x < 0) g_ed.scroll_x = cx;
    }
    if (g_ed.scroll_x < 0) g_ed.scroll_x = 0;
}

void app_editor_action(const char *sub, const char *arg) {
    (void)arg;
    if (strcmp(sub, "save") == 0) ed_save();
}

void app_editor_key(const KeyEvent *ev) {
    if (!g_ed.buf || !g_ed.path[0]) return;
    if (ev->ctrl && ev->kind == KEY_CHAR && (ev->cp == 's' || ev->cp == 'S')) {
        ed_save();
        return;
    }
    switch (ev->kind) {
    case KEY_CHAR: {
        if (ev->ctrl) break;
        char tmp[8];
        int n = utf8_encode(ev->cp, tmp);
        ed_insert(tmp, n);
        break;
    }
    case KEY_ENTER: ed_insert("\n", 1); break;
    case KEY_TAB: ed_insert("    ", 4); break;
    case KEY_BACKSPACE:
        if (g_ed.cursor > 0) {
            int p = utf8_prev(g_ed.buf, g_ed.cursor);
            ed_delete_range(p, g_ed.cursor);
        }
        break;
    case KEY_DELETE:
        if (g_ed.cursor < g_ed.len) {
            u32 cp;
            int n = utf8_next(g_ed.buf + g_ed.cursor, &cp);
            ed_delete_range(g_ed.cursor, g_ed.cursor + n);
        }
        break;
    case KEY_LEFT:
        if (g_ed.cursor > 0) g_ed.cursor = utf8_prev(g_ed.buf, g_ed.cursor);
        break;
    case KEY_RIGHT:
        if (g_ed.cursor < g_ed.len) {
            u32 cp;
            g_ed.cursor += utf8_next(g_ed.buf + g_ed.cursor, &cp);
        }
        break;
    case KEY_UP: ed_move_vertical(-1); break;
    case KEY_DOWN: ed_move_vertical(1); break;
    case KEY_HOME: {
        int ls, le;
        ed_line_start_end(&ls, &le, NULL, NULL, NULL);
        g_ed.cursor = ls;
        break;
    }
    case KEY_END: {
        int ls, le;
        ed_line_start_end(&ls, &le, NULL, NULL, NULL);
        g_ed.cursor = le;
        break;
    }
    default: break;
    }
    ed_ensure_visible();
}

static void emit_code(Buf *b, const char *s, int from, int to) {
    for (int i = from; i < to; i++) {
        char c = s[i];
        if (c == '&') buf_add(b, "&amp;");
        else if (c == '<') buf_add(b, "&lt;");
        else if (c == '>') buf_add(b, "&gt;");
        else if (c == '\t') buf_add(b, "    ");
        else if (c == '\r') {}
        else buf_addc(b, c);
    }
}

void app_editor_view(Buf *b, int w, int h) {
    int body_h = h - 46;
    g_ed.view_w = w;
    g_ed.view_h = body_h - 16;

    Buf lines;
    buf_init(&lines, 96 * 1024);

    int line_h_tot = ED_LH;
    int first_line = g_ed.scroll_y / line_h_tot;
    int visible = (body_h - 16) / line_h_tot + 2;
    int cur_line = 0, cur_ls = 0, cur_le = 0;
    if (g_ed.buf) {
        for (int i = 0; i <= g_ed.cursor && i < g_ed.len; i++) {
            if (g_ed.buf[i] == '\n') { cur_line++; cur_ls = i + 1; }
        }
        cur_le = cur_ls;
        while (cur_le < g_ed.len && g_ed.buf[cur_le] != '\n') cur_le++;
    }
    int blink = ((pit_ms() / 500) & 1) == 0;

    if (g_ed.buf) {
        int ln = 0;
        int pos = 0;
        while (ln < first_line && pos < g_ed.len) {
            if (g_ed.buf[pos] == '\n') ln++;
            pos++;
        }
        int last = first_line + visible;
        for (; ln < last; ln++) {
            if (pos > g_ed.len) break;
            int ls = pos;
            int le = ls;
            while (le < g_ed.len && g_ed.buf[le] != '\n') le++;
            buf_printf(&lines, "<div class=\"ln-row\"><span class=\"ln\">%d</span><span class=\"lc\">", ln + 1);
            if (ln == cur_line && blink) {
                emit_code(&lines, g_ed.buf, ls, g_ed.cursor);
                buf_add(&lines, "<span class=\"caret\"></span>");
                emit_code(&lines, g_ed.buf, g_ed.cursor, le);
            } else {
                emit_code(&lines, g_ed.buf, ls, le);
            }
            buf_add(&lines, "</span></div>");
            if (le >= g_ed.len) break;
            pos = le + 1;
        }
    }

    char sizebuf[64];
    ksnprintf(sizebuf, sizeof(sizebuf), "%d Б", g_ed.len);

    char offx[24], offy[24];
    ksnprintf(offx, sizeof(offx), "-%dpx", g_ed.scroll_x);
    ksnprintf(offy, sizeof(offy), "-%dpx", g_ed.scroll_y);
    TplVar vars[] = {
        {"path", g_ed.path[0] ? g_ed.path : "новый файл"},
        {"lines", buf_cstr(&lines)},
        {"offx", offx},
        {"offy", offy},
        {"size", sizebuf},
        {"status", g_ed.modified ? "изменён" : "сохранён"},
    };
    Buf page;
    buf_init(&page, 110 * 1024);
    tpl_render(&page, g_tpl_editor, vars, (int)ARRAY_LEN(vars));
    buf_add(b, buf_cstr(&page));

    /* emit scroll container attributes: replace placeholders via direct tags */
    (void)0;
}

void app_editor_open_into_shell(const char *path) { shell_open_app(APP_EDITOR, path); }

void editor_on_open(int app, const char *arg) {
    if (app == APP_EDITOR && arg && arg[0]) app_editor_open(arg);
}
