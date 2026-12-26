#include "shell.h"
#include "arch.h"
#include "lib.h"
#include "fb.h"
#include "inkfs.h"

typedef struct {
    char cwd[512];
    char input[256];
    int input_len;
    char out[10240];
    int out_len;
    int scroll;
    char hist[8][256];
    int hist_count;
    int hist_pos;
} TermState;

static TermState g_tm;

#define TERM_MAX 9000

static const char *tm_prompt(void) {
    static char buf[560];
    const char *p = g_tm.cwd;
    if (strncmp(p, "/home/user", 10) == 0 && (p[10] == 0 || p[10] == '/') && p[10] == 0) {
        ksnprintf(buf, sizeof(buf), "user@lumen:~$ ");
    } else if (strncmp(p, "/home/user/", 11) == 0) {
        ksnprintf(buf, sizeof(buf), "user@lumen:~%s$ ", p + 10);
    } else {
        ksnprintf(buf, sizeof(buf), "user@lumen:%s$ ", p);
    }
    return buf;
}

static void term_drop_oldest(void) {
    char *nl = strchr(g_tm.out, '\n');
    if (!nl) { g_tm.out_len = 0; g_tm.out[0] = 0; return; }
    int cut = (int)(nl - g_tm.out) + 1;
    memmove(g_tm.out, g_tm.out + cut, (size_t)(g_tm.out_len - cut + 1));
    g_tm.out_len -= cut;
}

static void term_line(char style, const char *s) {
    char buf[600];
    int n = ksnprintf(buf, sizeof(buf), "%c%s\n", style, s);
    if (n > (int)sizeof(buf) - 1) n = (int)sizeof(buf) - 1;
    while (g_tm.out_len + n >= TERM_MAX) term_drop_oldest();
    if (g_tm.out_len + n + 1 >= (int)sizeof(g_tm.out)) return;
    memcpy(g_tm.out + g_tm.out_len, buf, (size_t)n);
    g_tm.out_len += n;
    g_tm.out[g_tm.out_len] = 0;
}

static void term_puts(char style, const char *s) {
    char line[512];
    int li = 0;
    for (const char *p = s; ; p++) {
        if (*p == '\n' || *p == 0) {
            line[li] = 0;
            term_line(style, line);
            li = 0;
            if (*p == 0) break;
        } else if (li < 500) {
            line[li++] = *p;
        }
    }
}

static void term_resolve(const char *arg, char *out, int outsz) {
    char tmp[800];
    if (!arg || !arg[0]) { strncpy(out, g_tm.cwd, (size_t)outsz - 1); out[outsz - 1] = 0; return; }
    if (arg[0] == '/') ksnprintf(tmp, sizeof(tmp), "%s", arg);
    else if (strcmp(g_tm.cwd, "/") == 0) ksnprintf(tmp, sizeof(tmp), "/%s", arg);
    else ksnprintf(tmp, sizeof(tmp), "%s/%s", g_tm.cwd, arg);

    char comps[32][60];
    int nc = 0;
    const char *p = tmp;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *st = p;
        while (*p && *p != '/') p++;
        int l = (int)(p - st);
        if (l == 1 && st[0] == '.') continue;
        if (l == 2 && st[0] == '.' && st[1] == '.') { if (nc > 0) nc--; continue; }
        if (l > 59) l = 59;
        memcpy(comps[nc], st, (size_t)l);
        comps[nc][l] = 0;
        nc++;
        if (nc >= 32) break;
    }
    if (nc == 0) { strncpy(out, "/", (size_t)outsz); return; }
    int o = 0;
    out[0] = 0;
    for (int i = 0; i < nc && o < outsz - 2; i++) {
        o += ksnprintf(out + o, (size_t)(outsz - o), "/%s", comps[i]);
    }
}

static void term_tree(const char *path, int depth, int *budget) {
    if (*budget <= 0) return;
    InkDirEntry ent[64];
    int n = inkfs_list(path, ent, 64);
    if (n <= 0) return;
    for (int i = 0; i < n && *budget > 0; i++) {
        char line[400];
        char ind[64];
        int il = 0;
        for (int k = 0; k < depth * 2 && il < 60; k++) ind[il++] = ' ';
        ind[il] = 0;
        InkDirEntry *e = &ent[i];
        ksnprintf(line, sizeof(line), "%s%s%s", ind, e->name, e->type == INKFS_DIR ? "/" : "");
        term_line('/', line);
        (*budget)--;
        if (e->type == INKFS_DIR && depth < 6) {
            char sub[700];
            if (strcmp(path, "/") == 0) ksnprintf(sub, sizeof(sub), "/%s", e->name);
            else ksnprintf(sub, sizeof(sub), "%s/%s", path, e->name);
            term_tree(sub, depth + 1, budget);
        }
    }
}

static void term_help(void) {
    term_puts('/', "Команды Lumen OS:\n"
                   "  help              — этот список\n"
                   "  ls [путь]         — содержимое каталога\n"
                   "  cd <путь>         — перейти в каталог\n"
                   "  pwd               — текущий каталог\n"
                   "  cat <файл>        — показать файл\n"
                   "  mkdir <имя>       — создать папку\n"
                   "  touch <имя>       — создать пустой файл\n"
                   "  write <файл> <текст> — записать текст в файл\n"
                   "  echo <текст> > <файл> — то же самое\n"
                   "  rm <имя>          — удалить файл или папку\n"
                   "  tree [путь]       — дерево каталогов\n"
                   "  edit <файл>       — открыть в редакторе\n"
                   "  df, free, mount   — файловая система и память\n"
                   "  uname, date, uptime, whoami\n"
                   "  clear             — очистить экран");
}

static int split_args(char *s, char *argv[], int max) {
    int argc = 0;
    char *p = s;
    while (*p && argc < max) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        argv[argc++] = p;
        while (*p && *p != ' ' && *p != '\t') p++;
        if (*p) *p++ = 0;
    }
    return argc;
}

static void term_exec(void) {
    char prompt[600];
    strncpy(prompt, tm_prompt(), sizeof(prompt) - 1);
    prompt[sizeof(prompt) - 1] = 0;
    char shown[900];
    ksnprintf(shown, sizeof(shown), "%s%s", prompt, g_tm.input);
    term_line('>', shown);

    char line[256];
    memcpy(line, g_tm.input, (size_t)g_tm.input_len);
    line[g_tm.input_len] = 0;
    g_tm.input_len = 0;
    g_tm.input[0] = 0;
    g_tm.scroll = 0;

    while (*line == ' ') memmove(line, line + 1, strlen(line));
    if (!line[0]) return;
    if (g_tm.hist_count < 8) {
        strcpy(g_tm.hist[g_tm.hist_count++], line);
    } else {
        for (int i = 1; i < 8; i++) strcpy(g_tm.hist[i - 1], g_tm.hist[i]);
        strcpy(g_tm.hist[7], line);
    }
    g_tm.hist_pos = g_tm.hist_count;

    /* echo ... > file */
    char *gt = strchr(line, '>');
    if (strncmp(line, "echo ", 5) == 0 && gt) {
        *gt = 0;
        const char *text = line + 5;
        while (*text == ' ') text++;
        char *fn = gt + 1;
        while (*fn == ' ') fn++;
        int tl = (int)strlen(text);
        while (tl > 0 && text[tl - 1] == ' ') tl--;
        char path[700];
        term_resolve(fn, path, sizeof(path));
        int r = inkfs_write(path, text, (u32)tl);
        char msg[300];
        if (r >= 0) ksnprintf(msg, sizeof(msg), "Записано %d байт в %s", r, path);
        else ksnprintf(msg, sizeof(msg), "!Ошибка записи: %d", r);
        term_line(r >= 0 ? '/' : '!', msg);
        return;
    }

    char *argv[10];
    char work[256];
    strcpy(work, line);
    int argc = split_args(work, argv, 10);
    if (argc == 0) return;
    const char *cmd = argv[0];
    char msg[700];

    if (strcmp(cmd, "help") == 0) {
        term_help();
    } else if (strcmp(cmd, "clear") == 0) {
        g_tm.out_len = 0;
        g_tm.out[0] = 0;
    } else if (strcmp(cmd, "ls") == 0) {
        char path[700];
        term_resolve(argc > 1 ? argv[1] : "", path, sizeof(path));
        InkDirEntry ent[64];
        int n = inkfs_list(path, ent, 64);
        if (n < 0) { ksnprintf(msg, sizeof(msg), "!ls: нет такого каталога: %s", path); term_line('!', msg); }
        else if (n == 0) term_line('/', "(пусто)");
        else {
            char out[700];
            int o = 0;
            out[0] = 0;
            for (int i = 0; i < n && o < 600; i++) {
                o += ksnprintf(out + o, sizeof(out) - (size_t)o, "%s%s%s", i ? "  " : "", ent[i].name,
                               ent[i].type == INKFS_DIR ? "/" : "");
            }
            term_line('/', out);
        }
    } else if (strcmp(cmd, "cd") == 0) {
        char path[700];
        term_resolve(argc > 1 ? argv[1] : "/home/user", path, sizeof(path));
        if (inkfs_is_dir(path)) {
            strncpy(g_tm.cwd, path, sizeof(g_tm.cwd) - 1);
            g_tm.cwd[sizeof(g_tm.cwd) - 1] = 0;
        } else {
            ksnprintf(msg, sizeof(msg), "!cd: нет такого каталога: %s", path);
            term_line('!', msg);
        }
    } else if (strcmp(cmd, "pwd") == 0) {
        term_line('/', g_tm.cwd);
    } else if (strcmp(cmd, "cat") == 0) {
        if (argc < 2) { term_line('!', "!cat: укажите файл"); return; }
        char path[700];
        term_resolve(argv[1], path, sizeof(path));
        u32 len = 0;
        char *s = inkfs_readfile(path, &len);
        if (!s) { ksnprintf(msg, sizeof(msg), "!cat: не удалось открыть %s", path); term_line('!', msg); }
        else {
            if (len == 0) term_line('/', "(пустой файл)");
            else {
                /* strip trailing newline to avoid double blank line */
                int n = (int)len;
                while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) n--;
                s[n] = 0;
                term_puts('/', s);
            }
            kfree(s);
        }
    } else if (strcmp(cmd, "mkdir") == 0 || strcmp(cmd, "touch") == 0) {
        if (argc < 2) { term_line('!', "!укажите имя"); return; }
        char path[700];
        term_resolve(argv[1], path, sizeof(path));
        int r = inkfs_create(path, strcmp(cmd, "mkdir") == 0 ? INKFS_DIR : INKFS_FILE);
        if (r == INKFS_OK) { ksnprintf(msg, sizeof(msg), "Создано: %s", path); term_line('/', msg); }
        else if (r == INKFS_ERR_EXIST) term_line('!', "!Уже существует");
        else { ksnprintf(msg, sizeof(msg), "!Ошибка: %d", r); term_line('!', msg); }
    } else if (strcmp(cmd, "rm") == 0) {
        if (argc < 2) { term_line('!', "!укажите имя"); return; }
        char path[700];
        term_resolve(argv[1], path, sizeof(path));
        int r = inkfs_unlink(path);
        if (r == INKFS_OK) { ksnprintf(msg, sizeof(msg), "Удалено: %s", path); term_line('/', msg); }
        else { ksnprintf(msg, sizeof(msg), "!rm: не удалось удалить %s", path); term_line('!', msg); }
    } else if (strcmp(cmd, "write") == 0) {
        if (argc < 2) { term_line('!', "!write <файл> <текст>"); return; }
        const char *rest = strstr(line, argv[1]);
        rest = rest ? rest + strlen(argv[1]) : line + strlen(line);
        while (*rest == ' ') rest++;
        char path[700];
        term_resolve(argv[1], path, sizeof(path));
        int r = inkfs_write(path, rest, (u32)strlen(rest));
        if (r >= 0) { ksnprintf(msg, sizeof(msg), "Записано %d байт в %s", r, path); term_line('/', msg); }
        else { ksnprintf(msg, sizeof(msg), "!Ошибка записи: %d", r); term_line('!', msg); }
    } else if (strcmp(cmd, "tree") == 0) {
        char path[700];
        term_resolve(argc > 1 ? argv[1] : "", path, sizeof(path));
        if (!inkfs_is_dir(path)) { term_line('!', "!tree: не каталог"); return; }
        term_line('/', path);
        int budget = 60;
        term_tree(path, 1, &budget);
    } else if (strcmp(cmd, "df") == 0) {
        u64 total = inkfs_total_bytes(), freeb = inkfs_free_bytes();
        ksnprintf(msg, sizeof(msg), "InkFS: всего %llu КБ, занято %llu КБ, свободно %llu КБ",
                  (unsigned long long)(total / 1024), (unsigned long long)((total - freeb) / 1024),
                  (unsigned long long)(freeb / 1024));
        term_line('/', msg);
        ksnprintf(msg, sizeof(msg), "Inode: %u из %u занято", inkfs_inodes_used(), inkfs_inode_count());
        term_line('/', msg);
    } else if (strcmp(cmd, "free") == 0) {
        ksnprintf(msg, sizeof(msg), "Куча ядра: занято %llu КБ из %llu КБ",
                  (unsigned long long)(kmalloc_used() / 1024), (unsigned long long)(kmalloc_total() / 1024));
        term_line('/', msg);
        ksnprintf(msg, sizeof(msg), "Арена кадра: %llu КБ использовано", (unsigned long long)(arena_used() / 1024));
        term_line('/', msg);
    } else if (strcmp(cmd, "uname") == 0) {
        term_line('/', "Lumen OS 1.0 x86_64 (InkFS, HTML/CSS UI)");
    } else if (strcmp(cmd, "whoami") == 0) {
        term_line('/', "user");
    } else if (strcmp(cmd, "date") == 0) {
        u64 t = g_shell.boot_unix + (pit_ms() - g_shell.boot_ms) / 1000;
        u64 days = t / 86400;
        int sec = (int)(t % 86400);
        int y, mo, d;
        extern void shell_civil(i64 z, int *y, int *m, int *d);
        shell_civil((i64)days, &y, &mo, &d);
        static const char *mn[12] = {"января","февраля","марта","апреля","мая","июня","июля","августа","сентября","октября","ноября","декабря"};
        ksnprintf(msg, sizeof(msg), "%d %s %d, %02d:%02d:%02d", d, mn[mo - 1], y, sec / 3600, (sec % 3600) / 60, sec % 60);
        term_line('/', msg);
    } else if (strcmp(cmd, "uptime") == 0) {
        u64 ms = pit_ms() - g_shell.boot_ms;
        ksnprintf(msg, sizeof(msg), "Работает %llu мин %llu с (тиков PIT: %llu)",
                  (unsigned long long)(ms / 60000), (unsigned long long)((ms / 1000) % 60),
                  (unsigned long long)pit_ticks());
        term_line('/', msg);
    } else if (strcmp(cmd, "mount") == 0) {
        term_line('/', "InkFS (initrd) смонтирована в корень /");
        term_line('/', "Разделы: /system (интерфейс), /home/user, /docs");
    } else if (strcmp(cmd, "edit") == 0) {
        if (argc < 2) { term_line('!', "!edit <файл>"); return; }
        char path[700];
        term_resolve(argv[1], path, sizeof(path));
        shell_open_app(APP_EDITOR, path);
        term_line('/', "Открываю редактор…");
    } else if (strcmp(cmd, "about") == 0) {
        shell_open_app(APP_ABOUT, NULL);
    } else if (strcmp(cmd, "echo") == 0) {
        const char *rest = line + 4;
        while (*rest == ' ') rest++;
        term_line('/', rest);
    } else if (strcmp(cmd, "lumen") == 0) {
        term_line('/', "◆ Lumen OS — маленькая ОС, написанная на C и ассемблере x86_64.");
    } else {
        ksnprintf(msg, sizeof(msg), "!Команда не найдена: %s. Введите help.", cmd);
        term_line('!', msg);
    }
}

void app_term_view(Buf *b, int w, int h) {
    int area_h = h;
    int input_h = 30;
    int out_h = area_h - input_h - 20;
    int lh = 20;
    int visible = out_h / lh;
    if (visible < 1) visible = 1;

    int total = 0;
    for (int i = 0; i < g_tm.out_len; i++) if (g_tm.out[i] == '\n') total++;
    int first = total - visible - g_tm.scroll;
    if (first < 0) first = 0;

    Buf lines;
    buf_init(&lines, 24 * 1024);
    int ln = 0, pos = 0;
    while (pos < g_tm.out_len && ln < first) {
        if (g_tm.out[pos] == '\n') ln++;
        pos++;
    }
    for (; ln < first + visible && pos < g_tm.out_len; ln++) {
        int e = pos;
        while (e < g_tm.out_len && g_tm.out[e] != '\n') e++;
        char style = g_tm.out[pos];
        const char *txt = g_tm.out + pos + 1;
        int tlen = e - pos - 1;
        if (tlen < 0) tlen = 0;
        const char *cls = "tl";
        if (style == '>') cls = "tl tprompt";
        else if (style == '!') cls = "tl terr";
        else if (style == 's') cls = "tl tok";
        buf_printf(&lines, "<div class=\"%s\">", cls);
        buf_esc(&lines, txt, tlen);
        buf_add(&lines, "</div>");
        pos = e + 1;
    }

    Buf page;
    buf_init(&page, 40 * 1024);
    buf_add(&page, "<div class=\"app term\"><div class=\"tout\" data-text=\"1\"><div class=\"tscroll\">");
    buf_add(&page, buf_cstr(&lines));
    buf_add(&page, "</div></div><div class=\"tinput-line\" data-text=\"1\"><span class=\"tprompt\">");
    buf_esc(&page, tm_prompt(), -1);
    buf_add(&page, "</span><span class=\"tinp\">");
    buf_esc(&page, g_tm.input, g_tm.input_len);
    buf_add(&page, "</span>");
    int blink = ((pit_ms() / 500) & 1) == 0;
    buf_add(&page, blink ? "<span class=\"caret\"></span>" : "<span class=\"caret off\"></span>");
    buf_add(&page, "</div></div>");
    buf_add(b, buf_cstr(&page));
}

void app_term_action(const char *sub, const char *arg) {
    (void)sub; (void)arg;
}

void app_term_key(const KeyEvent *ev) {
    if (ev->ctrl && ev->kind == KEY_CHAR && ev->cp == 'l') {
        g_tm.out_len = 0;
        g_tm.out[0] = 0;
        return;
    }
    switch (ev->kind) {
    case KEY_CHAR: {
        if (ev->ctrl) break;
        char tmp[4];
        int n = utf8_encode(ev->cp, tmp);
        if (g_tm.input_len + n < 250) {
            memcpy(g_tm.input + g_tm.input_len, tmp, (size_t)n);
            g_tm.input_len += n;
            g_tm.input[g_tm.input_len] = 0;
        }
        break;
    }
    case KEY_ENTER: term_exec(); break;
    case KEY_BACKSPACE:
        if (g_tm.input_len > 0) {
            int p = utf8_prev(g_tm.input, g_tm.input_len);
            g_tm.input_len = p;
            g_tm.input[p] = 0;
        }
        break;
    case KEY_UP:
        if (g_tm.hist_pos > 0) {
            g_tm.hist_pos--;
            strcpy(g_tm.input, g_tm.hist[g_tm.hist_pos]);
            g_tm.input_len = (int)strlen(g_tm.input);
        }
        break;
    case KEY_DOWN:
        if (g_tm.hist_pos < g_tm.hist_count - 1) {
            g_tm.hist_pos++;
            strcpy(g_tm.input, g_tm.hist[g_tm.hist_pos]);
            g_tm.input_len = (int)strlen(g_tm.input);
        } else {
            g_tm.hist_pos = g_tm.hist_count;
            g_tm.input_len = 0;
            g_tm.input[0] = 0;
        }
        break;
    case KEY_PGUP: g_tm.scroll += 5; break;
    case KEY_PGDN: if (g_tm.scroll > 0) { g_tm.scroll -= 5; if (g_tm.scroll < 0) g_tm.scroll = 0; } break;
    default: break;
    }
}

void app_term_init(void) {
    if (g_tm.cwd[0]) return;
    strcpy(g_tm.cwd, "/home/user");
    term_puts('/', "Lumen OS — терминал файловой системы InkFS\nВведите help, чтобы увидеть список команд.");
}

void term_on_open(int app, const char *arg) {
    (void)arg;
    if (app == APP_TERMINAL) app_term_init();
}
