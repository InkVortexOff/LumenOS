#include "dom.h"
#include "arch.h"
#include "lib.h"

/* ------------------------------------------------------------------ */
/* colors                                                             */
/* ------------------------------------------------------------------ */

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

typedef struct { const char *name; u32 rgb; } NamedColor;

static const NamedColor named_colors[] = {
    {"transparent", 0x00000000}, {"white", 0xFFFFFFFF}, {"black", 0xFF000000},
    {"red", 0xFFFF0000}, {"green", 0xFF008000}, {"blue", 0xFF0000FF},
    {"yellow", 0xFFFFFF00}, {"orange", 0xFFFFA500}, {"purple", 0xFF800080},
    {"pink", 0xFFFFC0CB}, {"gray", 0xFF808080}, {"grey", 0xFF808080},
    {"silver", 0xFFC0C0C0}, {"navy", 0xFF000080}, {"teal", 0xFF008080},
    {"lime", 0xFF00FF00}, {"aqua", 0xFF00FFFF}, {"cyan", 0xFF00FFFF},
    {"magenta", 0xFFFF00FF}, {"maroon", 0xFF800000}, {"olive", 0xFF808000},
    {"gold", 0xFFFFD700}, {"coral", 0xFFFF7F50}, {"crimson", 0xFFDC143C},
    {"indigo", 0xFF4B0082}, {"violet", 0xFFEE82EE}, {"beige", 0xFFF5F5DC},
    {"brown", 0xFFA52A2A}, {"tomato", 0xFFFF6347}, {"salmon", 0xFFFA8072},
    {"skyblue", 0xFF87CEEB}, {"steelblue", 0xFF4682B4}, {"slateblue", 0xFF6A5ACD},
    {"dodgerblue", 0xFF1E90FF}, {"royalblue", 0xFF4169E1}, {"cornflowerblue", 0xFF6495ED},
    {"mediumpurple", 0xFF9370DB}, {"hotpink", 0xFFFF69B4}, {"deeppink", 0xFFFF1493},
    {"seagreen", 0xFF2E8B57}, {"forestgreen", 0xFF228B22}, {"darkgreen", 0xFF006400},
    {"midnightblue", 0xFF191970}, {"darkslateblue", 0xFF483D8B}, {"darkslategray", 0xFF2F4F4F},
    {"lightblue", 0xFFADD8E6}, {"lightgreen", 0xFF90EE90}, {"lightyellow", 0xFFFFFFE0},
    {"lemonchiffon", 0xFFFFFACD}, {"wheat", 0xFFF5DEB3}, {"khaki", 0xFFF0E68C},
    {"plum", 0xFFDDA0DD}, {"orchid", 0xFFDA70D6}, {"turquoise", 0xFF40E0D0},
    {"aquamarine", 0xFF7FFFD4}, {"paleturquoise", 0xFFAFEEEE}, {"whitesmoke", 0xFFF5F5F5},
    {"darkgray", 0xFFA9A9A9}, {"darkgrey", 0xFFA9A9A9}, {"lightgray", 0xFFD3D3D3},
    {"lightgrey", 0xFFD3D3D3}, {"rebeccapurple", 0xFF663399}, {"ivory", 0xFFFFFFF0},
    {"snow", 0xFFFFFAFA}, {"linen", 0xFFFAF0E6}, {"tan", 0xFFD2B48C}, {"chocolate", 0xFFD2691E},
    {"sienna", 0xFFA0522D}, {"peru", 0xFFCD853F}, {"darkorange", 0xFFFF8C00},
    {"darkred", 0xFF8B0000}, {"firebrick", 0xFFB22222}, {"indianred", 0xFFCD5C5C},
    {"lightcoral", 0xFFF08080}, {"mistyrose", 0xFFFFE4E1}, {"lavender", 0xFFE6E6FA},
    {"thistle", 0xFFD8BFD8}, {"wisteria", 0xFF9B59B6}, {"slategray", 0xFF708090},
    {"lightsteelblue", 0xFFB0C4DE}, {"aliceblue", 0xFFF0F8FF}, {"mintcream", 0xFFF5FFFA},
    {"oldlace", 0xFFFDF5E6}, {"peachpuff", 0xFFFFDAB9}, {"moccasin", 0xFFFFE4B5},
    {"darkturquoise", 0xFF00CED1}, {"deepskyblue", 0xFF00BFFF}, {"mediumblue", 0xFF0000CD},
};

u32 parse_color(const char *s, int *ok) {
    if (ok) *ok = 0;
    while (*s == ' ') s++;
    if (*s == '#') {
        s++;
        int n = 0;
        while (hexval((u8)s[n]) >= 0) n++;
        if (n == 3 || n == 4) {
            u32 r = (u32)hexval((u8)s[0]);
            u32 g = (u32)hexval((u8)s[1]);
            u32 b = (u32)hexval((u8)s[2]);
            u32 a = (n == 4) ? (u32)hexval((u8)s[3]) : 15;
            if (ok) *ok = 1;
            return ((a * 17) << 24) | ((r * 17) << 16) | ((g * 17) << 8) | (b * 17);
        }
        if (n == 6 || n == 8) {
            u32 v = 0;
            for (int i = 0; i < n; i++) v = (v << 4) | (u32)hexval((u8)s[i]);
            if (n == 6) v |= 0xFF000000;
            if (ok) *ok = 1;
            return v;
        }
        return 0;
    }
    if ((s[0] == 'r' || s[0] == 'R') && (s[1] == 'g' || s[1] == 'G') && (s[2] == 'b' || s[2] == 'B')) {
        const char *p = strchr(s, '(');
        if (!p) return 0;
        p++;
        int comp[4] = {0, 0, 0, 255};
        int ci = 0;
        while (ci < 4 && *p) {
            while (*p == ' ' || *p == ',') p++;
            int iv = 0;
            int has_dot = 0, frac = 0, scale = 1;
            while (*p >= '0' && *p <= '9') { iv = iv * 10 + (*p - '0'); p++; }
            if (*p == '.') {
                has_dot = 1;
                p++;
                while (*p >= '0' && *p <= '9' && scale < 10000) { frac = frac * 10 + (*p - '0'); scale *= 10; p++; }
            }
            if (ci == 3) {
                if (has_dot) {
                    int frac1000 = frac * 1000 / scale;
                    int a1000 = iv * 1000 + frac1000;
                    iv = a1000 <= 1000 ? a1000 * 255 / 1000 : a1000 * 255 / 100;
                } else if (iv <= 1) {
                    iv = iv * 255;
                }
            }
            if (*p == '%') { iv = iv * 255 / 100; p++; }
            comp[ci++] = iv;
            while (*p == ' ') p++;
            if (*p == ')') break;
            if (*p != ',') break;
        }
        if (ok) *ok = 1;
        return ((u32)(comp[3] & 0xFF) << 24) | ((u32)(comp[0] & 0xFF) << 16) |
               ((u32)(comp[1] & 0xFF) << 8) | (u32)(comp[2] & 0xFF);
    }
    char name[32];
    int i = 0;
    while (s[i] && s[i] != ' ' && s[i] != ')' && i < 31) { name[i] = (char)to_lower((u8)s[i]); i++; }
    name[i] = 0;
    for (size_t k = 0; k < ARRAY_LEN(named_colors); k++) {
        if (strcmp(named_colors[k].name, name) == 0) {
            if (ok) *ok = 1;
            return named_colors[k].rgb;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* value helpers                                                      */
/* ------------------------------------------------------------------ */

static int parse_len_val(const char *s, int *is_pct, int *ok) {
    while (*s == ' ') s++;
    if (is_pct) *is_pct = 0;
    if (ok) *ok = 1;
    if (strncmp(s, "auto", 4) == 0) { if (ok) *ok = 0; return STYLE_AUTO; }
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') s++;
    int v = 0, any = 0;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; any = 1; }
    if (*s == '.') {
        s++;
        int frac = 0, f = 0;
        while (*s >= '0' && *s <= '9') { if (f < 3) { frac = frac * 10 + (*s - '0'); f++; } s++; any = 1; }
        while (f-- > 0) v = v * 10 + 0;
        if (f >= 0) { /* ignore */ }
    }
    while (*s == ' ') s++;
    if (*s == '%') { if (is_pct) *is_pct = 1; if (ok) *ok = 1; return neg ? -v : v; }
    if (strncmp(s, "px", 2) == 0 || *s == 0 || *s == ' ' || *s == ';') { if (ok) *ok = any; return neg ? -v : v; }
    if (strncmp(s, "em", 2) == 0) { if (ok) *ok = any; return neg ? -v * 15 : v * 15; }
    if (strncmp(s, "rem", 3) == 0) { if (ok) *ok = any; return neg ? -v * 15 : v * 15; }
    if (ok) *ok = any;
    return neg ? -v : v;
}

static int split_tokens(const char *s, char toks[][48], int max) {
    int n = 0;
    const char *p = s;
    while (*p && n < max) {
        while (*p == ' ' || *p == '\t' || *p == '\n') p++;
        if (!*p) break;
        int i = 0;
        while (*p && *p != ' ' && *p != '\t' && *p != '\n' && i < 47) toks[n][i++] = *p++;
        toks[n][i] = 0;
        n++;
    }
    return n;
}

/* returns 1 if token looks like a color */
static int token_is_color(const char *t) {
    if (t[0] == '#') return 1;
    if (strncmp(t, "rgb", 3) == 0) return 1;
    int ok = 0;
    parse_color(t, &ok);
    return ok;
}

static int box4_parse(const char *val, int out[4], int allow_auto_pct) {
    char toks[5][48];
    int n = split_tokens(val, toks, 5);
    if (n == 0) return 0;
    int v[4];
    for (int i = 0; i < n && i < 4; i++) {
        int ok = 1, pct = 0;
        v[i] = parse_len_val(toks[i], &pct, &ok);
        if (!ok) {
            if (strncmp(toks[i], "auto", 4) == 0) {
                v[i] = allow_auto_pct ? STYLE_AUTO : 0;
            } else {
                v[i] = 0;
            }
        }
    }
    if (n == 1) { out[0] = out[1] = out[2] = out[3] = v[0]; }
    else if (n == 2) { out[0] = out[2] = v[0]; out[1] = out[3] = v[1]; }
    else if (n == 3) { out[0] = v[0]; out[1] = out[3] = v[1]; out[2] = v[2]; }
    else { out[0] = v[0]; out[1] = v[1]; out[2] = v[2]; out[3] = v[3]; }
    return 1;
}

static int parse_gradient(Style *s, const char *v) {
    /* v points after "linear-gradient(" */
    char inner[160];
    const char *p = v;
    int i = 0;
    int depth = 0;
    while (*p && i < 159) {
        if (*p == '(') depth++;
        if (*p == ')') { if (depth == 0) break; depth--; }
        inner[i++] = *p++;
    }
    inner[i] = 0;

    char parts[6][48];
    int np = split_tokens(inner, parts, 6);
    if (np == 0) return 0;
    int start = 0;
    if (strstr(parts[0], "deg") || strncmp(parts[0], "to", 2) == 0) start = 1;
    if (start == 0) {
        s->bg_type = BG_GRAD_V;
    } else if (strstr(parts[0], "deg")) {
        int deg = atoi(parts[0]);
        if (deg == 180) s->bg_type = BG_GRAD_V;
        else if (deg == 90 || deg == 270) s->bg_type = BG_GRAD_H;
        else s->bg_type = BG_GRAD_D;
    } else {
        if (strstr(inner, "to right") || strstr(inner, "to left")) s->bg_type = BG_GRAD_H;
        else if (strstr(inner, "right bottom") || strstr(inner, "left top") ||
                 strstr(inner, "left bottom") || strstr(inner, "right top")) s->bg_type = BG_GRAD_D;
        else s->bg_type = BG_GRAD_V;
    }
    u32 c1 = 0, c2 = 0;
    int got = 0;
    for (int k = start; k < np; k++) {
        int ok = 0;
        /* strip trailing percentage token like "0%" or "100%" glued */
        u32 c = parse_color(parts[k], &ok);
        if (ok) {
            if (got == 0) c1 = c;
            c2 = c;
            got++;
        }
    }
    if (got == 0) return 0;
    if (got == 1) c2 = c1;
    s->bg1 = c1;
    s->bg2 = c2;
    return 1;
}

/* ------------------------------------------------------------------ */
/* property application                                               */
/* ------------------------------------------------------------------ */

static void apply_box_prop(int out[4], const char *val) {
    int b[4];
    if (box4_parse(val, b, 1)) {
        out[0] = b[0]; out[1] = b[1]; out[2] = b[2]; out[3] = b[3];
    }
}

static void parse_border(const char *val, int *w, u32 *col) {
    char toks[6][48];
    int n = split_tokens(val, toks, 6);
    *w = 0;
    for (int i = 0; i < n; i++) {
        int ok = 0;
        u32 c = parse_color(toks[i], &ok);
        if (ok) { *col = c; continue; }
        if (strcmp(toks[i], "none") == 0 || strcmp(toks[i], "hidden") == 0) { *w = 0; continue; }
        if (strcmp(toks[i], "solid") == 0 || strcmp(toks[i], "dashed") == 0 || strcmp(toks[i], "dotted") == 0) continue;
        int pct = 0, lok = 0;
        int lv = parse_len_val(toks[i], &pct, &lok);
        if (lok) *w = lv;
    }
}

void style_apply_decl(Style *s, const char *prop_in, const char *val_in) {
    char prop[32], val[128];
    int pi = 0;
    const char *q = prop_in;
    while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
    while (*q && *q != ' ' && *q != '\t' && *q != '\n' && *q != '\r' && pi < 31) {
        prop[pi++] = (char)to_lower((u8)*q++);
    }
    prop[pi] = 0;
    int vi = 0;
    while (val_in[vi] == ' ' || val_in[vi] == '\t') vi++;
    int vl = 0;
    while (val_in[vi] && val_in[vi] != '!' && vl < 127) val[vl++] = val_in[vi++];
    while (vl > 0 && (val[vl - 1] == ' ' || val[vl - 1] == '\t')) vl--;
    val[vl] = 0;
    if (vl == 0) return;

    if (strcmp(prop, "display") == 0) {
        if (strcmp(val, "none") == 0) s->display = DISP_NONE;
        else if (strcmp(val, "block") == 0 || strcmp(val, "table") == 0 || strcmp(val, "list-item") == 0) s->display = DISP_BLOCK;
        else if (strcmp(val, "inline") == 0) s->display = DISP_INLINE;
        else if (strcmp(val, "inline-block") == 0) s->display = DISP_INLINE_BLOCK;
        else if (strcmp(val, "flex") == 0 || strcmp(val, "inline-flex") == 0) s->display = DISP_FLEX;
    } else if (strcmp(prop, "width") == 0) {
        int pct = 0, ok = 0;
        int v = parse_len_val(val, &pct, &ok);
        s->width = ok ? v : -1;
        s->width_pct = (u8)(ok && pct);
    } else if (strcmp(prop, "height") == 0) {
        int pct = 0, ok = 0;
        int v = parse_len_val(val, &pct, &ok);
        s->height = ok ? v : -1;
        s->height_pct = (u8)(ok && pct);
    } else if (strcmp(prop, "min-width") == 0) {
        int ok = 0, pct = 0;
        int v = parse_len_val(val, &pct, &ok);
        s->min_width = ok ? v : -1;
    } else if (strcmp(prop, "max-width") == 0) {
        int ok = 0, pct = 0;
        int v = parse_len_val(val, &pct, &ok);
        s->max_width = ok ? v : -1;
    } else if (strcmp(prop, "margin") == 0) {
        apply_box_prop((int *)&s->margin, val);
    } else if (strcmp(prop, "margin-top") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (strncmp(val, "auto", 4) == 0) v = STYLE_AUTO; if (ok || v == STYLE_AUTO) s->margin.top = v;
    } else if (strcmp(prop, "margin-right") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (strncmp(val, "auto", 4) == 0) v = STYLE_AUTO; if (ok || v == STYLE_AUTO) s->margin.right = v;
    } else if (strcmp(prop, "margin-bottom") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (strncmp(val, "auto", 4) == 0) v = STYLE_AUTO; if (ok || v == STYLE_AUTO) s->margin.bottom = v;
    } else if (strcmp(prop, "margin-left") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (strncmp(val, "auto", 4) == 0) v = STYLE_AUTO; if (ok || v == STYLE_AUTO) s->margin.left = v;
    } else if (strcmp(prop, "padding") == 0) {
        apply_box_prop((int *)&s->padding, val);
        s->padding.top = s->padding.top == STYLE_AUTO ? 0 : s->padding.top;
        s->padding.right = s->padding.right == STYLE_AUTO ? 0 : s->padding.right;
        s->padding.bottom = s->padding.bottom == STYLE_AUTO ? 0 : s->padding.bottom;
        s->padding.left = s->padding.left == STYLE_AUTO ? 0 : s->padding.left;
    } else if (strcmp(prop, "padding-top") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->padding.top = v;
    } else if (strcmp(prop, "padding-right") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->padding.right = v;
    } else if (strcmp(prop, "padding-bottom") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->padding.bottom = v;
    } else if (strcmp(prop, "padding-left") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->padding.left = v;
    } else if (strcmp(prop, "color") == 0) {
        int ok = 0; u32 c = parse_color(val, &ok); if (ok) s->color = c;
    } else if (strcmp(prop, "background-color") == 0) {
        if (strcmp(val, "transparent") == 0) { s->bg_type = BG_NONE; }
        else {
            int ok = 0; u32 c = parse_color(val, &ok);
            if (ok) { s->bg1 = c; s->bg_type = BG_SOLID; }
        }
    } else if (strcmp(prop, "background") == 0) {
        if (strstr(val, "linear-gradient(")) {
            const char *g = strstr(val, "linear-gradient(");
            if (parse_gradient(s, g + 16)) s->bg_type = (u8)(s->bg_type ? s->bg_type : BG_GRAD_V);
        } else if (strncmp(val, "none", 4) == 0) {
            s->bg_type = BG_NONE;
        } else {
            int ok = 0; u32 c = parse_color(val, &ok);
            if (ok) {
                if (strcmp(val, "transparent") == 0) s->bg_type = BG_NONE;
                else { s->bg1 = c; s->bg_type = BG_SOLID; }
            }
        }
    } else if (strcmp(prop, "border") == 0) {
        parse_border(val, &s->border_w, &s->border_color);
    } else if (strcmp(prop, "border-top") == 0 || strcmp(prop, "border-right") == 0 || strcmp(prop, "border-left") == 0) {
        if (strcmp(prop, "border-top") == 0) parse_border(val, &s->border_w, &s->border_color);
    } else if (strcmp(prop, "border-bottom") == 0) {
        parse_border(val, &s->border_bottom_w, &s->border_bottom_color);
    } else if (strcmp(prop, "border-width") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->border_w = v;
    } else if (strcmp(prop, "border-color") == 0) {
        int ok = 0; u32 c = parse_color(val, &ok); if (ok) { s->border_color = c; s->border_bottom_color = c; }
    } else if (strcmp(prop, "border-radius") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->radius = v;
    } else if (strcmp(prop, "font-size") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok);
        if (ok) { s->font_size = v; }
    } else if (strcmp(prop, "font-weight") == 0) {
        if (strcmp(val, "bold") == 0 || strcmp(val, "bolder") == 0) s->bold = 1;
        else if (strcmp(val, "normal") == 0 || strcmp(val, "lighter") == 0) s->bold = 0;
        else { int w = atoi(val); s->bold = w >= 600 ? 1 : 0; }
    } else if (strcmp(prop, "font-family") == 0) {
        char low[96];
        int i = 0;
        while (val[i] && i < 95) { low[i] = (char)to_lower((u8)val[i]); i++; }
        low[i] = 0;
        s->font_family = (strstr(low, "mono") || strstr(low, "courier") || strstr(low, "menlo") || strstr(low, "consolas")) ? 1 : 0;
    } else if (strcmp(prop, "line-height") == 0) {
        if (strstr(val, "px")) {
            int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->line_height = v;
        } else if (strchr(val, '.')) {
            int whole = atoi(val);
            const char *dot = strchr(val, '.');
            int frac = 0, scale = 1;
            for (int i = 1; i <= 2 && dot[i] >= '0' && dot[i] <= '9'; i++) { frac = frac * 10 + (dot[i] - '0'); scale *= 10; }
            s->line_height = (s->font_size * (whole * scale + frac)) / scale;
        } else {
            int n = atoi(val);
            if (n > 0) s->line_height = s->font_size * n;
        }
    } else if (strcmp(prop, "text-align") == 0) {
        if (strcmp(val, "center") == 0) s->text_align = TA_CENTER;
        else if (strcmp(val, "right") == 0) s->text_align = TA_RIGHT;
        else s->text_align = TA_LEFT;
    } else if (strcmp(prop, "flex-direction") == 0) {
        s->flex_dir = (strcmp(val, "column") == 0) ? FLEX_COL : FLEX_ROW;
    } else if (strcmp(prop, "justify-content") == 0) {
        if (strcmp(val, "center") == 0) s->justify = JUST_CENTER;
        else if (strcmp(val, "flex-end") == 0 || strcmp(val, "end") == 0) s->justify = JUST_END;
        else if (strcmp(val, "space-between") == 0) s->justify = JUST_BETWEEN;
        else s->justify = JUST_START;
    } else if (strcmp(prop, "align-items") == 0) {
        if (strcmp(val, "center") == 0) s->align_items = ALIGN_CENTER;
        else if (strcmp(val, "flex-end") == 0 || strcmp(val, "end") == 0) s->align_items = ALIGN_END;
        else if (strcmp(val, "flex-start") == 0 || strcmp(val, "start") == 0) s->align_items = ALIGN_START;
        else s->align_items = ALIGN_STRETCH;
    } else if (strcmp(prop, "gap") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->gap = v;
    } else if (strcmp(prop, "flex") == 0) {
        if (strcmp(val, "none") == 0) s->flex_grow = 0;
        else s->flex_grow = 1;
    } else if (strcmp(prop, "flex-grow") == 0) {
        s->flex_grow = atoi(val) > 0 ? 1 : 0;
    } else if (strcmp(prop, "position") == 0) {
        if (strcmp(val, "absolute") == 0) s->position = POS_ABSOLUTE;
        else if (strcmp(val, "relative") == 0) s->position = POS_RELATIVE;
        else s->position = POS_STATIC;
    } else if (strcmp(prop, "top") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->top = v;
    } else if (strcmp(prop, "bottom") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->bottom = v;
    } else if (strcmp(prop, "left") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->left = v;
    } else if (strcmp(prop, "right") == 0) {
        int ok = 0, pct = 0; int v = parse_len_val(val, &pct, &ok); if (ok) s->right = v;
    } else if (strcmp(prop, "z-index") == 0) {
        s->z_index = atoi(val);
    } else if (strcmp(prop, "box-shadow") == 0) {
        if (strcmp(val, "none") == 0) { s->shadow_blur = 0; s->shadow_x = s->shadow_y = 0; }
        else {
            char toks[8][48];
            int n = split_tokens(val, toks, 8);
            int nums[4], ni = 0;
            u32 col = 0x40000000;
            for (int i = 0; i < n; i++) {
                int ok = 0;
                u32 c = parse_color(toks[i], &ok);
                if (ok) { col = c; continue; }
                int pct = 0, lok = 0;
                int lv = parse_len_val(toks[i], &pct, &lok);
                if (lok && ni < 4) nums[ni++] = lv;
            }
            if (ni >= 2) {
                s->shadow_x = nums[0];
                s->shadow_y = nums[1];
                s->shadow_blur = ni >= 3 ? nums[2] : 0;
                s->shadow_color = col;
            }
        }
    } else if (strcmp(prop, "opacity") == 0) {
        int whole = atoi(val);
        int a;
        if (strchr(val, '.')) {
            const char *dot = strchr(val, '.');
            int frac = 0, scale = 1;
            for (int i = 1; i <= 2 && dot[i] >= '0' && dot[i] <= '9'; i++) { frac = frac * 10 + (dot[i] - '0'); scale *= 10; }
            a = whole * 255 + (frac * 255) / scale;
        } else {
            a = whole * 255;
        }
        if (a < 0) a = 0;
        if (a > 255) a = 255;
        s->opacity = (u8)a;
    } else if (strcmp(prop, "overflow") == 0) {
        s->overflow_hidden = (strcmp(val, "hidden") == 0 || strcmp(val, "auto") == 0 || strcmp(val, "scroll") == 0);
    } else if (strcmp(prop, "white-space") == 0) {
        if (strcmp(val, "nowrap") == 0) s->white_space = WS_NOWRAP;
        else if (strcmp(val, "pre") == 0) s->white_space = WS_PRE;
        else s->white_space = WS_NORMAL;
    }
}

/* ------------------------------------------------------------------ */
/* stylesheet parsing                                                 */
/* ------------------------------------------------------------------ */

#define MAX_RULES 320
#define MAX_SEL_PARTS 5
#define MAX_DECL_POOL 3200

typedef struct {
    char tag[12];
    char cls[28];
    char id[28];
    u8 hover;
} SelPart;

typedef struct {
    char prop[22];
    char val[86];
} CssDecl;

typedef struct {
    SelPart parts[MAX_SEL_PARTS];
    int nparts;
    int spec;
    int order;
    int decl_start;
    int decl_count;
} CssRule;

static CssRule g_rules[MAX_RULES];
static int g_nrules = 0;
static int g_rule_order = 0;
static CssDecl g_decls[MAX_DECL_POOL];
static int g_ndecls = 0;

static void css_reset(void) {
    g_nrules = 0;
    g_ndecls = 0;
    g_rule_order = 0;
}

static int parse_sel_compound(const char *s, int len, SelPart *part) {
    memset(part, 0, sizeof(*part));
    int i = 0;
    if (i < len && s[i] == '*') i++;
    else {
        int t = 0;
        while (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && t < 11) part->tag[t++] = s[i++];
        part->tag[t] = 0;
    }
    while (i < len) {
        if (s[i] == '.') {
            i++;
            int c = 0;
            while (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && c < 27) part->cls[c++] = s[i++];
            part->cls[c] = 0;
        } else if (s[i] == '#') {
            i++;
            int c = 0;
            while (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && c < 27) part->id[c++] = s[i++];
            part->id[c] = 0;
        } else if (s[i] == ':') {
            i++;
            char nm[16];
            int c = 0;
            while (i < len && s[i] != '.' && s[i] != '#' && s[i] != ':' && c < 15) nm[c++] = (char)to_lower((u8)s[i++]);
            nm[c] = 0;
            if (strcmp(nm, "hover") == 0) part->hover = 1;
            else return 0;
        } else {
            i++;
        }
    }
    return part->tag[0] || part->cls[0] || part->id[0] || part->hover;
}

static int parse_selector(const char *s, int len, CssRule *rule) {
    int nparts = 0;
    int i = 0;
    int spec = 0;
    while (i < len) {
        while (i < len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '>')) i++;
        if (i >= len) break;
        int start = i;
        while (i < len && s[i] != ' ' && s[i] != '\t' && s[i] != '\n' && s[i] != '>') i++;
        if (nparts >= MAX_SEL_PARTS) return 0;
        if (!parse_sel_compound(s + start, i - start, &rule->parts[nparts])) return 0;
        SelPart *p = &rule->parts[nparts];
        if (p->id[0]) spec += 100;
        if (p->cls[0]) spec += 10;
        if (p->hover) spec += 10;
        if (p->tag[0]) spec += 1;
        nparts++;
    }
    rule->nparts = nparts;
    rule->spec = spec;
    return nparts > 0;
}

static void parse_decl_block(const char *s, int len, int *start, int *count) {
    *start = g_ndecls;
    int i = 0;
    while (i < len && g_ndecls < MAX_DECL_POOL) {
        int st = i;
        int depth = 0;
        while (i < len) {
            if (s[i] == '(') depth++;
            else if (s[i] == ')') depth--;
            else if (s[i] == ';' && depth <= 0) break;
            i++;
        }
        int en = i;
        if (i < len && s[i] == ';') i++;
        const char *colon = NULL;
        for (int k = st; k < en; k++) if (s[k] == ':') { colon = s + k; break; }
        if (!colon) continue;
        while (st < en && (s[st] == ' ' || s[st] == '\t' || s[st] == '\n' || s[st] == '\r')) st++;
        int pl = (int)(colon - (s + st));
        while (pl > 0 && (s[st + pl - 1] == ' ' || s[st + pl - 1] == '\t' || s[st + pl - 1] == '\n' || s[st + pl - 1] == '\r')) pl--;
        int vs = (int)(colon - s) + 1;
        while (vs < en && (s[vs] == ' ' || s[vs] == '\t')) vs++;
        int vl = en - vs;
        while (vl > 0 && (s[vs + vl - 1] == ' ' || s[vs + vl - 1] == '\t')) vl--;
        if (pl <= 0 || vl <= 0) continue;
        if (pl > 21) pl = 21;
        if (vl > 85) vl = 85;
        CssDecl *d = &g_decls[g_ndecls++];
        memcpy(d->prop, s + st, (size_t)pl);
        d->prop[pl] = 0;
        memcpy(d->val, s + vs, (size_t)vl);
        d->val[vl] = 0;
    }
    *count = g_ndecls - *start;
}

void doc_add_css_text(Doc *doc, const char *txt, int len) {
    size_t cur = strlen(doc->css);
    if (cur + (size_t)len + 2 < 96 * 1024) {
        memcpy(doc->css + cur, txt, (size_t)len);
        doc->css[cur + len] = '\n';
        doc->css[cur + len + 1] = 0;
    }
}

static void css_parse_sheet(const char *css) {
    const char *p = css;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
        if (!*p) break;
        if (p[0] == '/' && p[1] == '*') {
            const char *e = strstr(p + 2, "*/");
            p = e ? e + 2 : p + strlen(p);
            continue;
        }
        const char *sel_start = p;
        while (*p && *p != '{' && *p != '}') p++;
        if (!*p) break;
        if (*p == '}') { p++; continue; }
        int sel_len = (int)(p - sel_start);
        p++;
        const char *blk_start = p;
        int depth = 1;
        while (*p && depth > 0) {
            if (*p == '{') depth++;
            else if (*p == '}') depth--;
            if (depth > 0) p++;
        }
        int blk_len = (int)(p - blk_start);
        if (*p == '}') p++;

        while (sel_len > 0 && (sel_start[sel_len - 1] == ' ' || sel_start[sel_len - 1] == '\t' ||
                               sel_start[sel_len - 1] == '\n' || sel_start[sel_len - 1] == '\r')) sel_len--;
        if (sel_len == 0) continue;
        if (sel_start[0] == '@') continue;

        int dstart = 0, dcount = 0;
        parse_decl_block(blk_start, blk_len, &dstart, &dcount);
        if (dcount == 0) continue;

        int i = 0;
        while (i < sel_len && g_nrules < MAX_RULES) {
            int st = i, depth2 = 0;
            while (i < sel_len) {
                if (sel_start[i] == '(' || sel_start[i] == '[') depth2++;
                else if (sel_start[i] == ')' || sel_start[i] == ']') depth2--;
                else if (sel_start[i] == ',' && depth2 <= 0) break;
                i++;
            }
            int one_len = i - st;
            if (i < sel_len && sel_start[i] == ',') i++;
            CssRule *r = &g_rules[g_nrules];
            memset(r, 0, sizeof(*r));
            if (parse_selector(sel_start + st, one_len, r)) {
                r->order = g_rule_order++;
                r->decl_start = dstart;
                r->decl_count = dcount;
                g_nrules++;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* selector matching and cascade                                      */
/* ------------------------------------------------------------------ */

static int has_class(Node *n, const char *cls) {
    const char *c = node_attr(n, "class");
    if (!c) return 0;
    size_t cl = strlen(cls);
    const char *p = c;
    while (*p) {
        while (*p == ' ') p++;
        const char *st = p;
        while (*p && *p != ' ') p++;
        if ((size_t)(p - st) == cl && strncmp(st, cls, cl) == 0) return 1;
    }
    return 0;
}

static int part_matches(Node *n, const SelPart *part) {
    if (!n || n->type != 0) return 0;
    if (part->tag[0] && strcmp(part->tag, n->tag) != 0) return 0;
    if (part->cls[0] && !has_class(n, part->cls)) return 0;
    if (part->id[0]) {
        const char *id = node_attr(n, "id");
        if (!id || strcmp(id, part->id) != 0) return 0;
    }
    if (part->hover && !n->hover) return 0;
    return 1;
}

static int rule_matches(Node *n, const CssRule *r) {
    int pi = r->nparts - 1;
    if (!part_matches(n, &r->parts[pi])) return 0;
    Node *anc = n->parent;
    pi--;
    while (pi >= 0) {
        while (anc && !part_matches(anc, &r->parts[pi])) anc = anc->parent;
        if (!anc) return 0;
        anc = anc->parent;
        pi--;
    }
    return 1;
}

typedef struct {
    int key;
    int order;
    const CssDecl *d;
} MatchDecl;

static void apply_inline_style(Style *s, const char *style) {
    const char *p = style;
    while (*p) {
        const char *semi = strchr(p, ';');
        int len = semi ? (int)(semi - p) : (int)strlen(p);
        const char *colon = NULL;
        for (int i = 0; i < len; i++) if (p[i] == ':') { colon = p + i; break; }
        if (colon) {
            char prop[24], val[110];
            int pl = (int)(colon - p);
            if (pl > 23) pl = 23;
            memcpy(prop, p, (size_t)pl);
            prop[pl] = 0;
            int vl = len - (int)(colon - p) - 1;
            if (vl > 109) vl = 109;
            memcpy(val, colon + 1, (size_t)vl);
            val[vl] = 0;
            style_apply_decl(s, prop, val);
        }
        if (!semi) break;
        p = semi + 1;
    }
}

static void compute_style(Node *n, Style *parent_st) {
    Style *s = &n->st;
    style_init_default(s, parent_st, n->type == 0 ? n->tag : NULL);
    if (n->type != 0) return;

    MatchDecl matches[192];
    int nm = 0;
    for (int i = 0; i < g_nrules && nm < 190; i++) {
        const CssRule *r = &g_rules[i];
        if (!rule_matches(n, r)) continue;
        for (int k = 0; k < r->decl_count && nm < 190; k++) {
            const CssDecl *d = &g_decls[r->decl_start + k];
            if (strcmp(d->prop, "display") == 0 && nm > 0) { /* fine */ }
            matches[nm].key = r->spec * 100000 + r->order;
            matches[nm].order = r->order;
            matches[nm].d = d;
            nm++;
        }
    }
    /* insertion sort by key (stable) */
    for (int i = 1; i < nm; i++) {
        MatchDecl key = matches[i];
        int j = i - 1;
        while (j >= 0 && matches[j].key > key.key) {
            matches[j + 1] = matches[j];
            j--;
        }
        matches[j + 1] = key;
    }
    for (int i = 0; i < nm; i++) style_apply_decl(s, matches[i].d->prop, matches[i].d->val);

    const char *inl = node_attr(n, "style");
    if (inl) apply_inline_style(s, inl);
}

static void walk_styles(Doc *doc, Node *n, Style *parent_st, int is_root) {
    if (n->type == 1) return;
    compute_style(n, parent_st);
    if (is_root) {
        n->st.display = DISP_BLOCK;
        n->st.margin.top = n->st.margin.right = n->st.margin.bottom = n->st.margin.left = 0;
    }
    n->is_block = (n->st.display == DISP_BLOCK || n->st.display == DISP_FLEX);
    for (Node *c = n->first; c; c = c->next) {
        if (c->type == 1) {
            style_init_default(&c->st, &n->st, NULL);
            c->is_block = 0;
        } else {
            walk_styles(doc, c, &n->st, 0);
        }
    }
    (void)doc;
}

static u32 g_css_hash = 0;
static int g_css_len = -1;

int css_rule_count(void) { return g_nrules; }
void css_compute_styles(Doc *doc) {
    u32 h = 2166136261u;
    int len = (int)strlen(doc->css);
    for (int i = 0; i < len; i++) { h ^= (u8)doc->css[i]; h *= 16777619u; }
    if (h != g_css_hash || len != g_css_len) {
        css_reset();
        css_parse_sheet(doc->css);
        g_css_hash = h;
        g_css_len = len;
    }
    walk_styles(doc, doc->root, NULL, 1);
}

/* ------------------------------------------------------------------ */
/* default (UA) styles                                                */
/* ------------------------------------------------------------------ */

void style_init_default(Style *s, const Style *p, const char *tag) {
    memset(s, 0, sizeof(*s));
    s->width = -1;
    s->height = -1;
    s->min_width = -1;
    s->max_width = -1;
    s->font_size = 15;
    s->line_height = -1;
    s->font_family = 0;
    s->bold = 0;
    s->color = 0xFF1E2230u;
    s->bg_type = BG_NONE;
    s->bg1 = 0;
    s->bg2 = 0;
    s->display = DISP_BLOCK;
    s->flex_dir = FLEX_ROW;
    s->justify = JUST_START;
    s->align_items = ALIGN_STRETCH;
    s->position = POS_STATIC;
    s->top = s->bottom = s->left = s->right = STYLE_AUTO;
    s->opacity = 255;
    s->text_align = TA_LEFT;
    s->white_space = WS_NORMAL;
    s->border_color = 0xFF000000u;
    s->border_bottom_color = 0xFF000000u;

    if (p) {
        s->color = p->color;
        s->font_size = p->font_size;
        s->font_family = p->font_family;
        s->bold = p->bold;
        s->line_height = p->line_height;
        s->text_align = p->text_align;
        s->white_space = p->white_space;
        s->opacity = 255;
    }
    if (!tag) { s->display = DISP_INLINE; return; }

    if (strcmp(tag, "span") == 0 || strcmp(tag, "b") == 0 || strcmp(tag, "strong") == 0 ||
        strcmp(tag, "i") == 0 || strcmp(tag, "em") == 0 || strcmp(tag, "u") == 0 ||
        strcmp(tag, "small") == 0 || strcmp(tag, "big") == 0 || strcmp(tag, "a") == 0 ||
        strcmp(tag, "label") == 0 || strcmp(tag, "code") == 0 || strcmp(tag, "mark") == 0 ||
        strcmp(tag, "bdi") == 0) {
        s->display = DISP_INLINE;
    }
    if (strcmp(tag, "b") == 0 || strcmp(tag, "strong") == 0) s->bold = 1;
    if (strcmp(tag, "small") == 0) s->font_size = 13;
    if (strcmp(tag, "h1") == 0) { s->font_size = 34; s->bold = 1; s->margin.top = 10; s->margin.bottom = 10; }
    if (strcmp(tag, "h2") == 0) { s->font_size = 24; s->bold = 1; s->margin.top = 8; s->margin.bottom = 8; }
    if (strcmp(tag, "h3") == 0) { s->font_size = 18; s->bold = 1; s->margin.top = 6; s->margin.bottom = 6; }
    if (strcmp(tag, "p") == 0) { s->margin.top = 6; s->margin.bottom = 6; }
    if (strcmp(tag, "pre") == 0) { s->font_family = 1; s->white_space = WS_PRE; }
    if (strcmp(tag, "code") == 0) { s->font_family = 1; }
    if (strcmp(tag, "ul") == 0 || strcmp(tag, "ol") == 0) { s->padding.left = 22; s->margin.top = 6; s->margin.bottom = 6; }
    if (strcmp(tag, "li") == 0) { s->display = DISP_BLOCK; }
    if (strcmp(tag, "hr") == 0) { s->margin.top = 8; s->margin.bottom = 8; s->height = 1; s->bg_type = BG_SOLID; s->bg1 = 0xFF808080; }
    if (strcmp(tag, "a") == 0) { s->color = 0xFF4C8DFF; }
    if (strcmp(tag, "button") == 0 || strcmp(tag, "input") == 0 || strcmp(tag, "select") == 0) {
        s->display = DISP_INLINE_BLOCK;
    }
    if (strcmp(tag, "body") == 0 || strcmp(tag, "html") == 0) {
        s->margin.top = s->margin.right = s->margin.bottom = s->margin.left = 0;
    }
}
