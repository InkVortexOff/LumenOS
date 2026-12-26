#include "shell.h"
#include "arch.h"
#include "lib.h"
#include "fb.h"
#include "inkfs.h"

extern const char *g_tpl_files;

typedef struct {
    char path[512];
    int scroll;
    int modal;
    char input[64];
    int input_len;
    char error[96];
} FilesState;

static FilesState g_fs;
static int g_last_visible = 11;

int app_modal_active(void) { return g_fs.modal != 0; }

static const char *base_name(const char *path) {
    if (strcmp(path, "/") == 0) return "/";
    const char *s = strrchr(path, '/');
    return (s && s[1]) ? s + 1 : "/";
}

static void path_join(char *out, int outsz, const char *dir, const char *name) {
    if (strcmp(dir, "/") == 0) ksnprintf(out, (size_t)outsz, "/%s", name);
    else ksnprintf(out, (size_t)outsz, "%s/%s", dir, name);
}

static void goto_dir(const char *path) {
    if (!inkfs_is_dir(path)) return;
    strncpy(g_fs.path, path, sizeof(g_fs.path) - 1);
    g_fs.path[sizeof(g_fs.path) - 1] = 0;
    g_fs.scroll = 0;
    g_fs.modal = 0;
    g_fs.error[0] = 0;
}

static void parent_path(const char *path, char *out, int outsz) {
    if (strcmp(path, "/") == 0) { strcpy(out, "/"); return; }
    const char *s = strrchr(path, '/');
    if (!s || s == path) { strcpy(out, "/"); return; }
    int n = (int)(s - path);
    if (n >= outsz) n = outsz - 1;
    memcpy(out, path, (size_t)n);
    out[n] = 0;
}

static void fmt_size(Buf *b, u32 size, int is_dir) {
    if (is_dir) { buf_add(b, "папка"); return; }
    if (size < 1024) buf_printf(b, "%u Б", size);
    else if (size < 1024 * 1024) buf_printf(b, "%u.%u КБ", size / 1024, (size % 1024) * 10 / 1024);
    else buf_printf(b, "%u.%u МБ", size / (1024 * 1024), (size % (1024 * 1024)) * 10 / (1024 * 1024));
}

static void crumbs_html(Buf *b) {
    buf_add(b, "<span class=\"crumb\" data-act=\"files:place:/\">Корень</span>");
    if (strcmp(g_fs.path, "/") == 0) return;
    char acc[512];
    acc[0] = 0;
    const char *p = g_fs.path;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *st = p;
        while (*p && *p != '/') p++;
        size_t l = (size_t)(p - st);
        size_t al = strlen(acc);
        if (al + 1 + l < sizeof(acc)) { acc[al] = '/'; memcpy(acc + al + 1, st, l); acc[al + 1 + l] = 0; }
        buf_add(b, "<span class=\"csep\">/</span><span class=\"crumb\" data-act=\"files:place:");
        buf_esc_attr(b, acc);
        buf_add(b, "\">");
        buf_esc(b, st, (int)l);
        buf_add(b, "</span>");
    }
}

void app_files_view(Buf *b, int w, int h) {
    if (!inkfs_mounted()) {
        buf_add(b, "<div class=\"app files\"><div class=\"empty\">InkFS не смонтирована</div></div>");
        return;
    }
    if (g_fs.path[0] != '/' || !inkfs_is_dir(g_fs.path)) goto_dir("/home/user");
    if (!inkfs_is_dir(g_fs.path)) goto_dir("/");

    InkDirEntry ent[200];
    int n = inkfs_list(g_fs.path, ent, 200);
    if (n < 0) { goto_dir("/"); n = inkfs_list(g_fs.path, ent, 200); }

    int list_h = h - 54 - 34 - 16;
    int row_h = 46;
    int visible = list_h / row_h;
    if (visible < 1) visible = 1;
    g_last_visible = visible;
    if (g_fs.scroll > n - visible) g_fs.scroll = n - visible;
    if (g_fs.scroll < 0) g_fs.scroll = 0;

    Buf list;
    buf_init(&list, 48 * 1024);
    if (n == 0) {
        buf_add(&list, "<div class=\"empty\"><div class=\"empty-ico\">◇</div><div>Папка пуста</div>"
                       "<div class=\"empty-sub\">Создайте папку или текстовый файл кнопками справа сверху</div></div>");
    }
    for (int i = g_fs.scroll; i < n && i < g_fs.scroll + visible; i++) {
        InkDirEntry *e = &ent[i];
        int is_dir = e->type == INKFS_DIR;
        buf_printf(&list, "<div class=\"row\" data-act=\"files:open:");
        buf_esc_attr(&list, e->name);
        buf_add(&list, "\">");
        buf_printf(&list, "<span class=\"rico %s\">%s</span>", is_dir ? "ico-dir" : "ico-file", is_dir ? "▸" : "✎");
        buf_add(&list, "<span class=\"rname\">");
        buf_esc(&list, e->name, -1);
        buf_add(&list, "</span><span class=\"rsize\">");
        fmt_size(&list, e->size, is_dir);
        buf_add(&list, "</span><span class=\"rdel\" data-act=\"files:del:");
        buf_esc_attr(&list, e->name);
        buf_add(&list, "\">✕</span></div>");
    }

    Buf footer;
    buf_init(&footer, 2048);
    int first = n ? g_fs.scroll + 1 : 0;
    int last = MIN(n, g_fs.scroll + visible);
    buf_printf(&footer, "<span>%d–%d из %d</span><span class=\"fspacer\"></span>", first, last, n);
    buf_add(&footer, "<span class=\"pgbtn\" data-act=\"files:scrollup\">↑</span>");
    buf_add(&footer, "<span class=\"pgbtn\" data-act=\"files:scrolldown\">↓</span>");

    Buf crumbs;
    buf_init(&crumbs, 4096);
    crumbs_html(&crumbs);

    Buf stat;
    buf_init(&stat, 256);
    buf_printf(&stat, "InkFS · %llu КБ свободно · %u/%u inode",
               (unsigned long long)(inkfs_free_bytes() / 1024), inkfs_inodes_used(), inkfs_inode_count());

    TplVar vars[] = {
        {"home_cls", strcmp(g_fs.path, "/home/user") == 0 ? "side-item active" : "side-item"},
        {"docs_cls", strcmp(g_fs.path, "/docs") == 0 ? "side-item active" : "side-item"},
        {"sys_cls", strcmp(g_fs.path, "/system") == 0 ? "side-item active" : "side-item"},
        {"root_cls", strcmp(g_fs.path, "/") == 0 ? "side-item active" : "side-item"},
        {"crumbs", buf_cstr(&crumbs)},
        {"list", buf_cstr(&list)},
        {"footer", buf_cstr(&footer)},
        {"fsstat", buf_cstr(&stat)},
    };
    tpl_render(b, g_tpl_files, vars, (int)ARRAY_LEN(vars));
}

void app_overlays(Buf *b) {
    if (!g_fs.modal) return;
    int is_dir = g_fs.modal == 1;
    buf_add(b, "<div class=\"overlay\"><div class=\"modal\">");
    buf_printf(b, "<div class=\"modal-title\">%s</div>", is_dir ? "Новая папка" : "Новый файл");
    buf_printf(b, "<div class=\"mhint\">%s</div>",
               is_dir ? "Введите имя папки в текущем каталоге" : "Введите имя файла, например «заметка.txt»");
    buf_add(b, "<div class=\"minput\" data-text=\"1\">");
    if (g_fs.input_len == 0) {
        buf_add(b, "<span class=\"mplaceholder\">Имя…</span>");
    } else {
        buf_add(b, "<span class=\"mtext\">");
        buf_esc(b, g_fs.input, g_fs.input_len);
        buf_add(b, "</span>");
    }
    int blink = ((pit_ms() / 500) & 1) == 0;
    buf_add(b, blink ? "<span class=\"caret\"></span>" : "<span class=\"caret off\"></span>");
    buf_add(b, "</div>");
    if (g_fs.error[0]) {
        buf_add(b, "<div class=\"merror\">");
        buf_esc(b, g_fs.error, -1);
        buf_add(b, "</div>");
    }
    buf_add(b, "<div class=\"modal-btns\">"
               "<button class=\"tbtn\" data-act=\"files:cancel\">Отмена</button>"
               "<button class=\"tbtn primary\" data-act=\"files:ok\">Создать</button></div>");
    buf_add(b, "</div></div>");
}

static void modal_open(int kind) {
    g_fs.modal = kind;
    g_fs.input_len = 0;
    g_fs.input[0] = 0;
    g_fs.error[0] = 0;
    g_shell.dirty = 1;
}

static void modal_ok(void) {
    if (!g_fs.modal) return;
    if (g_fs.input_len == 0) {
        strcpy(g_fs.error, "Введите имя");
        return;
    }
    for (int i = 0; i < g_fs.input_len; i++) {
        if (g_fs.input[i] == '/') { strcpy(g_fs.error, "Имя не может содержать /"); return; }
    }
    if (g_fs.input_len >= 56) { strcpy(g_fs.error, "Слишком длинное имя"); return; }
    char full[600];
    path_join(full, sizeof(full), g_fs.path, g_fs.input);
    if (inkfs_exists(full)) { strcpy(g_fs.error, "Такое имя уже существует"); return; }
    int r = inkfs_create(full, g_fs.modal == 1 ? INKFS_DIR : INKFS_FILE);
    if (r != INKFS_OK) { ksnprintf(g_fs.error, sizeof(g_fs.error), "Ошибка InkFS: %d", r); return; }
    int kind = g_fs.modal;
    g_fs.modal = 0;
    g_fs.error[0] = 0;
    if (kind == 2) {
        shell_open_app(APP_EDITOR, full);
    }
    g_shell.dirty = 1;
}

static void modal_key(const KeyEvent *ev) {
    if (ev->kind == KEY_ESC) { g_fs.modal = 0; g_fs.error[0] = 0; return; }
    if (ev->kind == KEY_ENTER) { modal_ok(); return; }
    if (ev->kind == KEY_BACKSPACE) {
        if (g_fs.input_len > 0) {
            int p = utf8_prev(g_fs.input, g_fs.input_len);
            g_fs.input_len = p;
            g_fs.input[p] = 0;
            g_fs.error[0] = 0;
        }
        return;
    }
    if (ev->kind == KEY_CHAR && !ev->ctrl) {
        char tmp[4];
        int n = utf8_encode(ev->cp, tmp);
        if (g_fs.input_len + n < 60) {
            memcpy(g_fs.input + g_fs.input_len, tmp, (size_t)n);
            g_fs.input_len += n;
            g_fs.input[g_fs.input_len] = 0;
            g_fs.error[0] = 0;
        }
    }
}

void app_files_action(const char *sub, const char *arg) {
    if (strcmp(sub, "place") == 0) {
        goto_dir(arg);
    } else if (strcmp(sub, "up") == 0) {
        char up[512];
        parent_path(g_fs.path, up, sizeof(up));
        goto_dir(up);
    } else if (strcmp(sub, "open") == 0) {
        char full[600];
        path_join(full, sizeof(full), g_fs.path, arg);
        if (inkfs_is_dir(full)) goto_dir(full);
        else if (inkfs_exists(full)) shell_open_app(APP_EDITOR, full);
    } else if (strcmp(sub, "del") == 0) {
        char full[600];
        path_join(full, sizeof(full), g_fs.path, arg);
        if (inkfs_unlink(full) == INKFS_OK) klog("[files] deleted %s\n", full);
        g_fs.modal = 0;
    } else if (strcmp(sub, "newdir") == 0) {
        modal_open(1);
    } else if (strcmp(sub, "newfile") == 0) {
        modal_open(2);
    } else if (strcmp(sub, "ok") == 0) {
        modal_ok();
    } else if (strcmp(sub, "cancel") == 0) {
        g_fs.modal = 0;
        g_fs.error[0] = 0;
    } else if (strcmp(sub, "scrollup") == 0) {
        g_fs.scroll -= g_last_visible - 1;
        if (g_fs.scroll < 0) g_fs.scroll = 0;
    } else if (strcmp(sub, "scrolldown") == 0) {
        g_fs.scroll += g_last_visible - 1;
    } else if (strcmp(sub, "goto") == 0) {
        goto_dir(arg);
    }
}

void app_files_key(const KeyEvent *ev) {
    if (g_fs.modal) modal_key(ev);
}

void files_on_open(int app, const char *arg) {
    if (app == APP_FILES) {
        if (arg && arg[0] && inkfs_is_dir(arg)) goto_dir(arg);
        else if (g_fs.path[0] == 0) goto_dir("/home/user");
    }
}
