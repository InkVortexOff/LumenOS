#include "shell.h"
#include "arch.h"
#include "lib.h"
#include "io.h"
#include "fb.h"
#include "inkfs.h"
#include "bootinfo.h"
#include "cursor.h"

Shell g_shell;

static const char *g_tpl_desktop = NULL;
static const char *g_tpl_wall = NULL;
static char *g_css_all = NULL;
static int g_css_len = 0;
static int g_w, g_h;

const char *g_tpl_files = NULL;
const char *g_tpl_editor = NULL;
const char *g_tpl_term = NULL;
const char *g_tpl_about = NULL;

const char *app_name(int app) {
    switch (app) {
    case APP_FILES: return "files";
    case APP_EDITOR: return "editor";
    case APP_TERMINAL: return "terminal";
    case APP_ABOUT: return "about";
    }
    return "?";
}

const char *app_title(int app) {
    switch (app) {
    case APP_FILES: return "Файлы";
    case APP_EDITOR: return "Редактор";
    case APP_TERMINAL: return "Терминал";
    case APP_ABOUT: return "О системе";
    }
    return "?";
}

static const char *app_glyph(int app) {
    switch (app) {
    case APP_FILES: return "⌂";
    case APP_EDITOR: return "✎";
    case APP_TERMINAL: return "▸";
    case APP_ABOUT: return "⚙";
    }
    return "•";
}

static const char *app_desc(int app) {
    switch (app) {
    case APP_FILES: return "Файловый менеджер InkFS";
    case APP_EDITOR: return "Текстовый редактор";
    case APP_TERMINAL: return "Командная оболочка";
    case APP_ABOUT: return "Сведения о системе";
    }
    return "";
}

static int app_from_name(const char *s) {
    for (int i = 0; i < APP_COUNT; i++) if (strcmp(app_name(i), s) == 0) return i;
    return -1;
}

static void css_append(const char *path) {
    u32 len = 0;
    char *s = inkfs_readfile(path, &len);
    if (!s) { klog("[shell] missing css %s\n", path); return; }
    if (g_css_len + (int)len + 2 < 90 * 1024) {
        memcpy(g_css_all + g_css_len, s, len);
        g_css_len += (int)len;
        g_css_all[g_css_len++] = '\n';
        g_css_all[g_css_len] = 0;
    }
    kfree(s);
}

static const char *load_tpl(const char *path) {
    u32 len = 0;
    char *s = inkfs_readfile(path, &len);
    if (!s) { klog("[shell] missing template %s\n", path); return ""; }
    return s;
}

static u64 now_unix(void) {
    return g_shell.boot_unix + (pit_ms() - g_shell.boot_ms) / 1000;
}

void shell_civil(i64 z, int *y, int *m, int *d) {
    z += 719468;
    i64 era = (z >= 0 ? z : z - 146096) / 146097;
    u64 doe = (u64)(z - era * 146097);
    u64 yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    i64 yy = (i64)yoe + era * 400;
    u64 doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    u64 mp = (5 * doy + 2) / 153;
    u64 dd = doy - (153 * mp + 2) / 5 + 1;
    u64 mm = mp < 10 ? mp + 3 : mp - 9;
    *y = (int)(yy + (mm <= 2));
    *m = (int)mm;
    *d = (int)dd;
}

static const char *month_names[12] = {
    "января", "февраля", "марта", "апреля", "мая", "июня",
    "июля", "августа", "сентября", "октября", "ноября", "декабря"
};

void shell_format_clock(char *time_buf, int tl, char *date_buf, int dl) {
    u64 t = now_unix();
    u64 days = t / 86400;
    int sec = (int)(t % 86400);
    int hh = sec / 3600, mm = (sec % 3600) / 60;
    int y, mo, d;
    shell_civil((i64)days, &y, &mo, &d);
    ksnprintf(time_buf, (size_t)tl, "%02d:%02d", hh, mm);
    ksnprintf(date_buf, (size_t)dl, "%d %s", d, month_names[mo - 1]);
}

void shell_mark_dirty(void) { g_shell.dirty = 1; }

void shell_focus_app(int app) {
    if (!g_shell.wins[app].open) return;
    g_shell.wins[app].minimized = 0;
    g_shell.wins[app].z = ++g_shell.ztop;
    g_shell.active = app;
    g_shell.dirty = 1;
}

void shell_open_app(int app, const char *arg) {
    Win *w = &g_shell.wins[app];
    if (!w->open) {
        static const int def[APP_COUNT][4] = {
            {150, 84, 820, 580},
            {330, 120, 720, 520},
            {380, 190, 680, 420},
            {420, 100, 520, 540},
        };
        w->open = 1;
        w->minimized = 0;
        w->x = def[app][0];
        w->y = def[app][1];
        w->w = def[app][2];
        w->h = def[app][3];
        w->z = ++g_shell.ztop;
        app_on_open(app, arg);
        g_shell.active = app;
    } else {
        g_shell.wins[app].minimized = 0;
        g_shell.wins[app].z = ++g_shell.ztop;
        g_shell.active = app;
        if (arg) app_on_open(app, arg);
    }
    g_shell.menu_open = 0;
    g_shell.dirty = 1;
}

static void close_app(int app) {
    g_shell.wins[app].open = 0;
    if (g_shell.active == app) {
        g_shell.active = -1;
        int best = -1;
        for (int i = 0; i < APP_COUNT; i++) {
            Win *w = &g_shell.wins[i];
            if (w->open && !w->minimized && (best < 0 || w->z > g_shell.wins[best].z)) best = i;
        }
        g_shell.active = best;
    }
    g_shell.dirty = 1;
}

void shell_dispatch(const char *act) {
    if (!act) return;
    if (strncmp(act, "win:close:", 10) == 0) {
        int app = app_from_name(act + 10);
        if (app >= 0) close_app(app);
    } else if (strncmp(act, "win:min:", 8) == 0) {
        int app = app_from_name(act + 8);
        if (app >= 0) {
            g_shell.wins[app].minimized = 1;
            if (g_shell.active == app) g_shell.active = -1;
            g_shell.dirty = 1;
        }
    } else if (strncmp(act, "win:focus:", 10) == 0) {
        int app = app_from_name(act + 10);
        if (app >= 0) shell_focus_app(app);
    } else if (strncmp(act, "dock:", 5) == 0) {
        int app = app_from_name(act + 5);
        if (app < 0) return;
        Win *w = &g_shell.wins[app];
        if (w->open && !w->minimized && g_shell.active == app) { w->minimized = 1; g_shell.active = -1; g_shell.dirty = 1; }
        else shell_open_app(app, NULL);
    } else if (strncmp(act, "launch:", 7) == 0) {
        int app = app_from_name(act + 7);
        if (app >= 0) shell_open_app(app, NULL);
    } else if (strcmp(act, "menu:toggle") == 0) {
        g_shell.menu_open = !g_shell.menu_open;
        g_shell.dirty = 1;
    } else if (strcmp(act, "menu:close") == 0) {
        g_shell.menu_open = 0;
        g_shell.dirty = 1;
    } else if (strcmp(act, "lang:toggle") == 0) {
        kbd_toggle_layout();
        g_shell.dirty = 1;
    } else if (strcmp(act, "power") == 0) {
        klog("[shell] power off requested\n");
        cursor_forget();
        fb_fill(0, 0, (int)g_fb.width, (int)g_fb.height, rgb(0, 0, 0));
        fb_flip();
        outw(0x604, 0x2000);
        outw(0xB004, 0x2000);
        outw(0x4004, 0x3400);
        cpu_halt_forever();
    } else {
        /* app:sub:arg */
        const char *c1 = strchr(act, ':');
        if (!c1) return;
        char an[16];
        int al = (int)(c1 - act);
        if (al > 15) al = 15;
        memcpy(an, act, (size_t)al);
        an[al] = 0;
        int app = app_from_name(an);
        if (app < 0) return;
        const char *rest = c1 + 1;
        const char *c2 = strchr(rest, ':');
        char sub[24];
        if (c2) {
            int sl = (int)(c2 - rest);
            if (sl > 23) sl = 23;
            memcpy(sub, rest, (size_t)sl);
            sub[sl] = 0;
            app_action(app, sub, c2 + 1);
        } else {
            strncpy(sub, rest, 23);
            sub[23] = 0;
            app_action(app, sub, "");
        }
    }
}

/* ------------------------------------------------------------------ */

static void emit_window(Buf *out, int app) {
    Win *w = &g_shell.wins[app];
    char title[160];
    if (app == APP_EDITOR) {
        extern void app_editor_title(char *buf, int n);
        app_editor_title(title, sizeof(title));
    } else {
        strncpy(title, app_title(app), sizeof(title) - 1);
        title[sizeof(title) - 1] = 0;
    }
    buf_printf(out, "<div class=\"win\" data-win=\"%s\" style=\"left:%dpx;top:%dpx;width:%dpx;height:%dpx;z-index:%d\">",
               app_name(app), w->x, w->y, w->w, w->h, 10 + w->z);
    buf_printf(out, "<div class=\"wtitle\" data-drag=\"%s\"><div class=\"wtitle-left\">"
                    "<span class=\"wico ico-%s\">%s</span><span class=\"wtitle-text\">",
               app_name(app), app_name(app), app_glyph(app));
    buf_esc(out, title, -1);
    buf_printf(out, "</span></div><div class=\"wtitle-btns\">"
                    "<span class=\"wbtn wmin\" data-act=\"win:min:%s\">–</span>"
                    "<span class=\"wbtn wclose\" data-act=\"win:close:%s\">✕</span></div></div>",
               app_name(app), app_name(app));
    buf_printf(out, "<div class=\"wbody\" style=\"height:%dpx\">", w->h - 44);
    switch (app) {
    case APP_FILES: app_files_view(out, w->w, w->h - 44); break;
    case APP_EDITOR: app_editor_view(out, w->w, w->h - 44); break;
    case APP_TERMINAL: app_term_view(out, w->w, w->h - 44); break;
    case APP_ABOUT: app_about_view(out, w->w, w->h - 44); break;
    }
    buf_add(out, "</div></div>");
}

static void emit_dock(Buf *out) {
    Buf inner;
    buf_init(&inner, 4096);
    for (int i = 0; i < APP_COUNT; i++) {
        int on = g_shell.wins[i].open;
        buf_printf(&inner, "<div class=\"dock-item%s\" data-act=\"dock:%s\">"
                           "<span class=\"dock-ico ico-%s\">%s</span>"
                           "<span class=\"dock-label\">%s</span></div>",
                   on ? " on" : "", app_name(i), app_name(i), app_glyph(i), app_title(i));
    }
    buf_printf(out, "<div class=\"dock\"><div class=\"dock-inner\">%s</div></div>", buf_cstr(&inner));
}

static void emit_launcher(Buf *out) {
    if (!g_shell.menu_open) return;
    buf_add(out, "<div class=\"backdrop\" data-act=\"menu:close\"></div>");
    buf_add(out, "<div class=\"launcher\"><div class=\"launcher-title\">Приложения</div><div class=\"lgrid\">");
    for (int i = 0; i < APP_COUNT; i++) {
        buf_printf(out, "<div class=\"ltile\" data-act=\"launch:%s\">"
                        "<span class=\"lico ico-%s\">%s</span>"
                        "<div class=\"ltext\"><div class=\"lname\">%s</div><div class=\"ldesc\">%s</div></div></div>",
                   app_name(i), app_name(i), app_glyph(i), app_title(i), app_desc(i));
    }
    buf_add(out, "</div></div>");
}

void shell_render(void) {
    arena_reset();
    int W = (int)g_fb.width, H = (int)g_fb.height;
    // reap: nothing long-lived in arena

    Buf wins;
    buf_init(&wins, 300 * 1024);
    for (int z = 1; z <= g_shell.ztop; z++) {
        for (int i = 0; i < APP_COUNT; i++) {
            Win *w = &g_shell.wins[i];
            if (w->open && !w->minimized && w->z == z) emit_window(&wins, i);
        }
    }

    Buf launcher;
    buf_init(&launcher, 8 * 1024);
    emit_launcher(&launcher);

    Buf dock;
    buf_init(&dock, 8 * 1024);
    emit_dock(&dock);

    Buf open_modals;
    buf_init(&open_modals, 12 * 1024);
    {
        extern void app_overlays(Buf *b);
        app_overlays(&open_modals);
    }

    char time_buf[16], date_buf[48];
    shell_format_clock(time_buf, sizeof(time_buf), date_buf, sizeof(date_buf));

    TplVar vars[] = {
        {"windows", buf_cstr(&wins)},
        {"launcher", buf_cstr(&launcher)},
        {"dock", buf_cstr(&dock)},
        {"overlays", buf_cstr(&open_modals)},
        {"time", time_buf},
        {"date", date_buf},
        {"lang", kbd_layout() ? "РУ" : "EN"},
    };
    Buf page;
    buf_init(&page, 400 * 1024);
    tpl_render(&page, g_tpl_desktop, vars, (int)ARRAY_LEN(vars));

    cursor_forget();
    fb_restore();

    Doc *doc = doc_create(buf_cstr(&page), g_css_all);
    if (!doc) return;
    doc->width = W;
    doc->height = H;
    if (g_shell.hover_valid) {
        int d = g_shell.hover_depth;
        if (d > 63) d = 63;
        for (int i = 0; i < d; i++) doc->hover_path[i] = g_shell.hover_path[i];
        doc->hover_depth = d;
        doc->have_hover = 1;
    }
    layout_document(doc);
    doc_paint(doc, 0, 0, 0, 0, W, H);
    fb_flip();
    g_shell.doc = doc;
}

/* ------------------------------------------------------------------ */
/* input                                                              */
/* ------------------------------------------------------------------ */

static int focus_app(void) {
    if (g_shell.active < 0) return -1;
    Win *w = &g_shell.wins[g_shell.active];
    if (!w->open || w->minimized) return -1;
    return g_shell.active;
}

void shell_handle_keys(void) {
    KeyEvent ev;
    while (input_key_pop(&ev)) {
        g_shell.dirty = 1;
        if (ev.kind == KEY_LAYOUT) continue;
        if (ev.kind == KEY_FREEZE) { g_shell.freeze = !g_shell.freeze; continue; }
        if (ev.kind == KEY_ESC && g_shell.menu_open) {
            g_shell.menu_open = 0;
            continue;
        }
        int fa = focus_app();
        if (fa >= 0) app_key(fa, &ev);
    }
}

static int cursor_type_for(Node *n) {
    for (Node *k = n; k; k = k->parent) {
        if (k->type != 0) continue;
        if (node_has_attr(k, "data-text")) return CURSOR_IBEAM;
        if (node_has_attr(k, "data-act") || node_has_attr(k, "data-drag")) return CURSOR_HAND;
    }
    return CURSOR_ARROW;
}

static void ui_press(int x, int y) {
    Doc *doc = g_shell.doc;
    if (!doc) return;
    Node *n = doc_hit(doc, x, y);
    for (Node *k = n; k; k = k->parent) {
        const char *wn = node_attr(k, "data-win");
        if (wn) {
            int app = app_from_name(wn);
            if (app >= 0 && g_shell.active != app) shell_focus_app(app);
            break;
        }
    }
    n = doc_hit_action(doc, x, y);
    g_shell.pressed_act[0] = 0;
    if (!n) return;
    const char *drag = node_attr(n, "data-drag");
    const char *act = node_attr(n, "data-act");
    if (drag) {
        int app = app_from_name(drag);
        if (app >= 0) {
            g_shell.drag_app = app;
            g_shell.drag_dx = x - g_shell.wins[app].x;
            g_shell.drag_dy = y - g_shell.wins[app].y;
        }
    } else if (act) {
        strncpy(g_shell.pressed_act, act, sizeof(g_shell.pressed_act) - 1);
        g_shell.pressed_act[sizeof(g_shell.pressed_act) - 1] = 0;
        g_shell.dirty = 1;
    }
}

static void ui_release(int x, int y) {
    Doc *doc = g_shell.doc;
    if (g_shell.drag_app >= 0) {
        g_shell.drag_app = -1;
        return;
    }
    if (!g_shell.pressed_act[0]) return;
    char copy[640];
    strcpy(copy, g_shell.pressed_act);
    g_shell.pressed_act[0] = 0;
    if (!doc) return;
    Node *n = doc_hit_action(doc, x, y);
    const char *act = n ? node_attr(n, "data-act") : NULL;
    if (act && strcmp(act, copy) == 0) shell_dispatch(copy);
}

void shell_handle_mouse(void) {
    MouseState ms;
    mouse_poll(&ms);
    int moved = (ms.x != g_shell.mx || ms.y != g_shell.my);
    g_shell.mx = ms.x;
    g_shell.my = ms.y;

    MouseEvent me;
    while (mouse_event_pop(&me)) {
        int was = g_shell.buttons_ui & 1;
        int now = me.buttons & 1;
        g_shell.buttons_ui = me.buttons;
        if (now && !was) ui_press(me.x, me.y);
        else if (!now && was) ui_release(me.x, me.y);
    }

    if (g_shell.drag_app >= 0 && (g_shell.buttons_ui & 1)) {
        if (moved) {
            Win *w = &g_shell.wins[g_shell.drag_app];
            w->x = ms.x - g_shell.drag_dx;
            w->y = ms.y - g_shell.drag_dy;
            if (w->x < -w->w + 80) w->x = -w->w + 80;
            if (w->y < 44) w->y = 44;
            if (w->x > (int)g_fb.width - 60) w->x = (int)g_fb.width - 60;
            if (w->y > (int)g_fb.height - 60) w->y = (int)g_fb.height - 60;
            g_shell.dirty = 1;
        }
        g_shell.cursor_type = CURSOR_ARROW;
    }

    Doc *doc = g_shell.doc;
    if (doc && (moved || g_shell.cursor_type < 0) && !(g_shell.buttons_ui & 1) && g_shell.drag_app < 0) {
        Node *n = doc_hit(doc, ms.x, ms.y);
        g_shell.cursor_type = cursor_type_for(n);
        int path[64];
        int depth = 64;
        if (n) node_path(n, path, &depth);
        else depth = 0;
        int changed = (depth != g_shell.hover_depth);
        if (!changed && depth > 0 && memcmp(path, g_shell.hover_path, (size_t)depth * sizeof(int)) != 0) changed = 1;
        if (changed) {
            for (int i = 0; i < depth; i++) g_shell.hover_path[i] = path[i];
            g_shell.hover_depth = depth;
            g_shell.hover_valid = depth > 0;
            g_shell.hover_dirty = 1;
            g_shell.hover_since = pit_ms();
        }
    }
}

void shell_init(void) {
    memset(&g_shell, 0, sizeof(g_shell));
    g_shell.active = -1;
    g_shell.drag_app = -1;
    g_shell.prev_buttons = 0;
    g_shell.cursor_type = CURSOR_ARROW;
    cursor_init();
    g_w = (int)g_fb.width;
    g_h = (int)g_fb.height;
    g_shell.boot_unix = rtc_unix_time();
    g_shell.boot_ms = pit_ms();

    g_css_all = (char *)kmalloc(96 * 1024);
    g_css_len = 0;
    g_css_all[0] = 0;
    css_append("/system/ui/theme.css");
    css_append("/system/apps/files.css");
    css_append("/system/apps/editor.css");
    css_append("/system/apps/terminal.css");
    css_append("/system/apps/about.css");

    g_tpl_desktop = load_tpl("/system/ui/desktop.html");
    g_tpl_wall = load_tpl("/system/ui/wallpaper.html");
    g_tpl_files = load_tpl("/system/apps/files.html");
    g_tpl_editor = load_tpl("/system/apps/editor.html");
    g_tpl_about = load_tpl("/system/apps/about.html");

    /* prebuild window shadow maps so the first open is instant */
    fb_shadow_prepare(820, 580, 16, 70);
    fb_shadow_prepare(720, 520, 16, 70);
    fb_shadow_prepare(680, 420, 16, 70);
    fb_shadow_prepare(520, 540, 16, 70);
    fb_shadow_prepare(420, 200, 18, 70);
    fb_shadow_prepare(450, 300, 18, 60);

    /* render the wallpaper once and cache it */
    {
        Doc *wd = doc_create(g_tpl_wall, g_css_all);
        if (wd) {
            wd->width = g_w;
            wd->height = g_h;
            layout_document(wd);
            doc_paint(wd, 0, 0, 0, 0, g_w, g_h);
            fb_backup();
            fb_flip();
        }
    }
    klog("[shell] ready: %dx%d, css=%d bytes, templates=%s\n", g_w, g_h, g_css_len,
         (g_tpl_desktop[0] && g_tpl_files[0]) ? "ok" : "MISSING");
    (void)g_tpl_wall;
    (void)g_w;
}

static u64 g_last_render_ms = 0;

void shell_main(void) {
    shell_init();
    g_shell.dirty = 1;
    u64 last_blink = pit_ms(), last_min = 0;
    for (;;) {
        shell_handle_keys();
        shell_handle_mouse();
        u64 t = now_unix();
        if (t / 60 != last_min) {
            last_min = t / 60;
            g_shell.dirty = 1;
        }
        if (g_shell.freeze) { hlt(); continue; }
        if (!g_shell.dirty && g_shell.hover_dirty && pit_ms() - g_shell.hover_since >= 70) {
            g_shell.hover_dirty = 0;
            g_shell.dirty = 1;
        }
        int fa = focus_app();
        int caret = (fa == APP_EDITOR || fa == APP_TERMINAL || (fa == APP_FILES && app_modal_active()));
        if (caret && pit_ms() - last_blink >= 500) {
            last_blink = pit_ms();
            g_shell.dirty = 1;
        }
        if (g_shell.dirty) {
            u64 now_ms = pit_ms();
            int dragging = (g_shell.drag_app >= 0 && (g_shell.buttons_ui & 1));
            if (dragging && now_ms - g_last_render_ms < 40) {
                /* drag: throttle full render, keep dirty for the next frame */
            } else {
                g_shell.dirty = 0;
                g_shell.hover_dirty = 0;
                shell_render();
                g_last_render_ms = now_ms;
                last_blink = now_ms;
            }
        }
        cursor_update(g_shell.cursor_type, g_shell.mx, g_shell.my);
        hlt();
    }
}
