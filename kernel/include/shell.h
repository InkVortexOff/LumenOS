#ifndef LUMEN_SHELL_H
#define LUMEN_SHELL_H

#include "types.h"
#include "dom.h"
#include "input.h"

typedef struct {
    char *buf;
    int len, cap;
} Buf;

void buf_init(Buf *b, int cap);
void buf_add(Buf *b, const char *s);
void buf_addn(Buf *b, const char *s, int n);
void buf_addc(Buf *b, char c);
void buf_printf(Buf *b, const char *fmt, ...);
void buf_esc(Buf *b, const char *s, int len);
void buf_esc_attr(Buf *b, const char *s);
const char *buf_cstr(Buf *b);

typedef struct {
    const char *key;
    const char *val;
} TplVar;

void tpl_render(Buf *out, const char *tpl, const TplVar *vars, int nvars);

enum { APP_FILES = 0, APP_EDITOR, APP_TERMINAL, APP_ABOUT, APP_COUNT };

typedef struct {
    int open, minimized;
    int x, y, w, h, z;
} Win;

typedef struct {
    Win wins[APP_COUNT];
    int active;
    int menu_open;
    int ztop;
    int dirty;
    int drag_app;
    int drag_dx, drag_dy;
    char pressed_act[640];
    int pressed_path[64];
    int pressed_depth;
    int hover_path[64];
    int hover_depth;
    int hover_valid;
    int mx, my;
    u8 prev_buttons;
    u8 buttons_ui;
    u64 boot_unix;
    u64 boot_ms;
    Doc *doc;
    int help_visible;
    int freeze;
    int cursor_type;
    int hover_dirty;
    u64 hover_since;
} Shell;

extern Shell g_shell;

void shell_init(void);
void shell_mark_dirty(void);
void shell_dispatch(const char *act);
void shell_open_app(int app, const char *arg);
void shell_focus_app(int app);
void shell_render(void);
void shell_handle_keys(void);
void shell_handle_mouse(void);
void shell_main(void);
void shell_format_clock(char *time_buf, int tl, char *date_buf, int dl);

const char *app_name(int app);
const char *app_title(int app);
const char *app_css_key(int app);

void app_files_view(Buf *b, int w, int h);
void app_editor_view(Buf *b, int w, int h);
void app_term_view(Buf *b, int w, int h);
void app_about_view(Buf *b, int w, int h);
void app_action(int app, const char *sub, const char *arg);
void app_key(int app, const KeyEvent *ev);
void app_on_open(int app, const char *arg);
int app_modal_active(void);
void app_overlays(Buf *b);
void app_editor_title(char *buf, int n);
void app_files_action(const char *sub, const char *arg);
void app_editor_action(const char *sub, const char *arg);
void app_term_action(const char *sub, const char *arg);
void app_files_key(const KeyEvent *ev);
void app_editor_key(const KeyEvent *ev);
void app_term_key(const KeyEvent *ev);

#endif
