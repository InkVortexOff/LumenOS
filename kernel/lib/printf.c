#include "arch.h"
#include "lib.h"
#include "io.h"

typedef struct {
    char *buf;
    size_t cap;
    size_t len;
} Out;

static void out_ch(Out *o, char c) {
    if (o->len + 1 < o->cap) o->buf[o->len] = c;
    o->len++;
}

static void out_str(Out *o, const char *s) {
    while (*s) out_ch(o, *s++);
}

static void out_pad(Out *o, char c, int n) {
    while (n-- > 0) out_ch(o, c);
}

static void out_num(Out *o, u64 v, int base, int upper, int width, char pad, int neg) {
    char tmp[32];
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    int i = 0;
    if (v == 0) tmp[i++] = '0';
    while (v) { tmp[i++] = digits[v % (u64)base]; v /= (u64)base; }
    if (neg) tmp[i++] = '-';
    int total = i;
    if (width > total) out_pad(o, pad, width - total);
    while (i--) out_ch(o, tmp[i]);
}

int kvsnprintf(char *buf, size_t n, const char *fmt, va_list ap) {
    Out o = { buf, n, 0 };
    if (n == 0) return 0;
    while (*fmt) {
        if (*fmt != '%') { out_ch(&o, *fmt++); continue; }
        fmt++;
        char pad = ' ';
        int width = 0;
        int lng = 0;
        if (*fmt == '0') { pad = '0'; fmt++; }
        while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; }
        if (*fmt == 'l') { lng++; fmt++; if (*fmt == 'l') { lng++; fmt++; } }
        else if (*fmt == 'z') { lng = 2; fmt++; }
        switch (*fmt) {
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            int l = (int)strlen(s);
            if (width > l) out_pad(&o, ' ', width - l);
            out_str(&o, s);
            break;
        }
        case 'c': out_ch(&o, (char)va_arg(ap, int)); break;
        case 'd':
        case 'i': {
            i64 v;
            if (lng >= 2) v = va_arg(ap, i64);
            else v = va_arg(ap, int);
            u64 uv = v < 0 ? (u64)(-v) : (u64)v;
            out_num(&o, uv, 10, 0, width, pad, v < 0);
            break;
        }
        case 'u': {
            u64 v;
            if (lng >= 2) v = va_arg(ap, u64);
            else v = va_arg(ap, unsigned int);
            out_num(&o, v, 10, 0, width, pad, 0);
            break;
        }
        case 'x':
        case 'X': {
            u64 v;
            if (lng >= 2) v = va_arg(ap, u64);
            else v = va_arg(ap, unsigned int);
            out_num(&o, v, 16, *fmt == 'X', width, pad, 0);
            break;
        }
        case 'p': {
            u64 v = (u64)va_arg(ap, void *);
            out_str(&o, "0x");
            out_num(&o, v, 16, 0, 0, '0', 0);
            break;
        }
        case '%': out_ch(&o, '%'); break;
        default: out_ch(&o, '%'); if (*fmt) out_ch(&o, *fmt); break;
        }
        if (*fmt) fmt++;
    }
    if (o.len < o.cap) o.buf[o.len] = 0;
    else o.buf[o.cap - 1] = 0;
    return (int)o.len;
}

int ksnprintf(char *buf, size_t n, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = kvsnprintf(buf, n, fmt, ap);
    va_end(ap);
    return r;
}

void klog(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    serial_write(buf);
}

void kpanic(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = kvsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    (void)n;
    serial_write("\n*** KERNEL PANIC: ");
    serial_write(buf);
    serial_write("\n");
    for (;;) { cli(); hlt(); }
}

u64 parse_u64(const char *s, const char **end) {
    u64 v = 0;
    while (*s == ' ') s++;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (u64)(*s - '0'); s++; }
    if (end) *end = s;
    return v;
}
