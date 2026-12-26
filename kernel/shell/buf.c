#include "shell.h"
#include "arch.h"
#include "lib.h"

void buf_init(Buf *b, int cap) {
    b->buf = (char *)arena_alloc((u64)cap);
    b->len = 0;
    b->cap = b->buf ? cap : 0;
    if (b->buf) b->buf[0] = 0;
}

void buf_addn(Buf *b, const char *s, int n) {
    if (!b->buf) return;
    if (b->len + n + 1 > b->cap) n = b->cap - b->len - 1;
    if (n <= 0) return;
    memcpy(b->buf + b->len, s, (size_t)n);
    b->len += n;
    b->buf[b->len] = 0;
}

void buf_add(Buf *b, const char *s) {
    if (!s) return;
    buf_addn(b, s, (int)strlen(s));
}

void buf_addc(Buf *b, char c) {
    if (!b->buf) return;
    if (b->len + 2 > b->cap) return;
    b->buf[b->len++] = c;
    b->buf[b->len] = 0;
}

void buf_printf(Buf *b, const char *fmt, ...) {
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = kvsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(tmp) - 1) n = (int)sizeof(tmp) - 1;
    buf_addn(b, tmp, n);
}

void buf_esc(Buf *b, const char *s, int len) {
    if (len < 0) len = (int)strlen(s);
    for (int i = 0; i < len; i++) {
        char c = s[i];
        if (c == '&') buf_add(b, "&amp;");
        else if (c == '<') buf_add(b, "&lt;");
        else if (c == '>') buf_add(b, "&gt;");
        else buf_addc(b, c);
    }
}

void buf_esc_attr(Buf *b, const char *s) {
    for (; *s; s++) {
        char c = *s;
        if (c == '&') buf_add(b, "&amp;");
        else if (c == '<') buf_add(b, "&lt;");
        else if (c == '>') buf_add(b, "&gt;");
        else if (c == '"') buf_add(b, "&quot;");
        else buf_addc(b, c);
    }
}

const char *buf_cstr(Buf *b) {
    return b->buf ? b->buf : "";
}

void tpl_render(Buf *out, const char *tpl, const TplVar *vars, int nvars) {
    const char *p = tpl;
    while (*p) {
        const char *open = strstr(p, "{{");
        if (!open) { buf_add(out, p); break; }
        buf_addn(out, p, (int)(open - p));
        const char *close = strstr(open + 2, "}}");
        if (!close) { buf_add(out, open); break; }
        char key[40];
        int kl = (int)(close - (open + 2));
        if (kl > 39) kl = 39;
        memcpy(key, open + 2, (size_t)kl);
        key[kl] = 0;
        int found = 0;
        for (int i = 0; i < nvars; i++) {
            if (strcmp(vars[i].key, key) == 0) {
                buf_add(out, vars[i].val ? vars[i].val : "");
                found = 1;
                break;
            }
        }
        (void)found;
        p = close + 2;
    }
}
