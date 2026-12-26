#include "dom.h"
#include "arch.h"
#include "lib.h"

#define BIG_W 100000000
#define MAX_WORDS 512
#define WORD_SLOTS 16

static int g_dry = 0;

const FontFace *style_font(const Style *st) {
    return font_face(st->font_family, st->font_size, st->bold);
}

int line_height_of(const Style *st) {
    if (st->line_height > 0) return st->line_height;
    return style_font(st)->line_height;
}

static int adv_of(const FontFace *f, u32 cp) {
    const FontGlyph *g = font_glyph(f, cp);
    if (!g) g = font_glyph(f, '?');
    return g ? g->adv : 7;
}

int text_width_raw(const FontFace *f, const char *s, int len) {
    int w = 0;
    int i = 0;
    while (i < len) {
        u32 cp;
        int n = utf8_next(s + i, &cp);
        w += adv_of(f, cp);
        i += n;
    }
    return w;
}

int paint_text_width(const FontFace *f, const char *s, int len) {
    return text_width_raw(f, s, len);
}

/* ------------------------------------------------------------------ */
/* intrinsic sizing                                                   */
/* ------------------------------------------------------------------ */

static int text_natural_width(Node *t) {
    const FontFace *f = style_font(&t->st);
    const char *s = t->text;
    int i = 0, n = (int)strlen(s), w = 0, prev_space = 1;
    if (t->st.white_space == WS_PRE) return text_width_raw(f, s, n);
    while (i < n) {
        u8 c = (u8)s[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            if (!prev_space) {
                w += adv_of(f, ' ');
                prev_space = 1;
            }
            i++;
            continue;
        }
        prev_space = 0;
        u32 cp;
        int l = utf8_next(s + i, &cp);
        w += adv_of(f, cp);
        i += l;
    }
    return w;
}

static int is_atomic_node(Node *el) {
    if (el->type != 0) return 0;
    Style *s = &el->st;
    if (s->display != DISP_INLINE && s->display != DISP_INLINE_BLOCK) return 0;
    if (s->display == DISP_INLINE_BLOCK) return 1;
    if (s->bg_type != BG_NONE || s->border_w > 0 || s->radius > 0) return 1;
    if (s->shadow_blur > 0 || s->shadow_x || s->shadow_y) return 1;
    if (s->padding.top || s->padding.right || s->padding.bottom || s->padding.left) return 1;
    if (s->width >= 0 || s->height >= 0) return 1;
    return 0;
}

static void measure_inline_content(Node *el, int *out_w, int *out_h);

static int preferred_width(Node *n);

static int node_margin_h(Node *n) {
    int ml = n->st.margin.left == STYLE_AUTO ? 0 : n->st.margin.left;
    int mr = n->st.margin.right == STYLE_AUTO ? 0 : n->st.margin.right;
    return ml + mr;
}

static int preferred_width(Node *n) {
    if (n->type == 1) return text_natural_width(n);
    Style *st = &n->st;
    if (st->display == DISP_NONE) return 0;
    int pad = st->padding.left + st->padding.right + 2 * st->border_w;
    if (st->width >= 0 && !st->width_pct) return st->width + node_margin_h(n);
    if (is_atomic_node(n)) {
        int cw = 0, ch = 0;
        measure_inline_content(n, &cw, &ch);
        return cw + pad + node_margin_h(n);
    }
    int inner = 0;
    int run = 0;
    for (Node *c = n->first; c; c = c->next) {
        if (c->type == 0 && c->st.display == DISP_NONE) continue;
        if (c->type == 0 && c->st.position == POS_ABSOLUTE) continue;
        int block = (c->type == 0 && (c->st.display == DISP_BLOCK || c->st.display == DISP_FLEX));
        if (block) {
            if (run > inner) inner = run;
            run = 0;
            int cw = preferred_width(c);
            if (cw > inner) inner = cw;
        } else {
            run += preferred_width(c);
        }
    }
    if (run > inner) inner = run;
    if (st->display == DISP_FLEX && st->flex_dir == FLEX_ROW) {
        int sum = 0, cnt = 0, mx = 0;
        for (Node *c = n->first; c; c = c->next) {
            if (c->type == 0 && c->st.display == DISP_NONE) continue;
            int pw = 0;
            if (c->type == 0) pw = preferred_width(c);
            else pw = preferred_width(c);
            sum += pw;
            if (c->type == 0 || 1) cnt++;
            if (pw > mx) mx = pw;
        }
        inner = cnt > 1 ? sum + st->gap * (cnt - 1) : mx;
    }
    return inner + pad + node_margin_h(n);
}

static void measure_inline_content(Node *el, int *out_w, int *out_h) {
    int tw = 0, th = 0;
    for (Node *c = el->first; c; c = c->next) {
        if (c->type == 1) {
            tw += text_width_raw(style_font(&c->st), c->text, (int)strlen(c->text));
            int lh = line_height_of(&c->st);
            if (lh > th) th = lh;
        } else {
            if (c->st.display == DISP_NONE) continue;
            Style *s = &c->st;
            int pad = s->padding.left + s->padding.right + 2 * s->border_w;
            int padv = s->padding.top + s->padding.bottom + 2 * s->border_w;
            int cw = 0, ch = 0;
            measure_inline_content(c, &cw, &ch);
            tw += cw + pad + node_margin_h(c);
            if (ch + padv > th) th = ch + padv;
        }
    }
    if (th == 0) th = line_height_of(&el->st);
    *out_w = tw;
    *out_h = th;
}

/* ------------------------------------------------------------------ */
/* inline layout                                                      */
/* ------------------------------------------------------------------ */

typedef struct {
    u8 kind;
    u8 nowrap;
    Node *node;
    const char *text;
    int len;
    int w;
    int line_h;
    int ascent;
    int space_before;
    int atom_w, atom_h;
    const FontFace *font;
    u32 color;
    int x;
} Word;

static void add_text_word(Word *words, int *nw, Node *t, const char *txt, int len,
                          int space_before) {
    if (*nw >= MAX_WORDS) return;
    Word *w = &words[(*nw)++];
    memset(w, 0, sizeof(*w));
    Style *st = &t->st;
    w->kind = 0;
    w->node = t;
    w->text = txt;
    w->len = len;
    w->font = style_font(st);
    w->color = st->color;
    w->line_h = line_height_of(st);
    w->ascent = w->font->ascent + (w->line_h > w->font->line_height ? (w->line_h - w->font->line_height) / 2 : 0);
    w->w = text_width_raw(w->font, txt, len);
    w->space_before = space_before;
    w->nowrap = (st->white_space == WS_NOWRAP || st->white_space == WS_PRE);
}

static void collect_text(Node *t, Word *words, int *nw, int *pending_space) {
    Style *st = &t->st;
    const FontFace *f = style_font(st);
    const char *s = t->text;
    int n = (int)strlen(s);
    if (n == 0) return;
    if (st->white_space == WS_PRE) {
        add_text_word(words, nw, t, s, n, 0);
        return;
    }
    int i = 0;
    while (i < n) {
        int sp_start = i;
        while (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
        if (i > sp_start && *nw > 0) {
            *pending_space = adv_of(f, ' ');
        }
        if (i >= n) break;
        int ws = i;
        while (i < n && !(s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++;
        int sb = *pending_space > 0 ? *pending_space : 0;
        *pending_space = -1;
        add_text_word(words, nw, t, s + ws, i - ws, sb);
    }
}

static void collect_words(Node *c, Word *words, int *nw, int *pending_space) {
    if (c->type == 1) {
        collect_text(c, words, nw, pending_space);
        return;
    }
    if (is_atomic_node(c)) {
        Style *s = &c->st;
        int cwid = 0, chei = 0;
        measure_inline_content(c, &cwid, &chei);
        int pad = s->padding.left + s->padding.right + 2 * s->border_w;
        int padv = s->padding.top + s->padding.bottom + 2 * s->border_w;
        if (*nw < MAX_WORDS) {
            Word *w = &words[(*nw)++];
            memset(w, 0, sizeof(*w));
            w->kind = 1;
            w->node = c;
            w->atom_w = cwid + pad;
            w->atom_h = chei + padv;
            if (s->height >= 0 && !s->height_pct && s->height > w->atom_h) w->atom_h = s->height;
            if (s->width >= 0 && !s->width_pct) w->atom_w = s->width;
            w->w = w->atom_w;
            w->line_h = w->atom_h;
            w->ascent = w->atom_h;
            w->space_before = *pending_space > 0 ? *pending_space : 0;
            w->nowrap = 1;
            *pending_space = -1;
        }
        return;
    }
    for (Node *k = c->first; k; k = k->next) {
        if (k->type == 0 && (k->st.display == DISP_NONE || k->st.position == POS_ABSOLUTE)) continue;
        if (k->type == 0 && (k->st.display == DISP_BLOCK || k->st.display == DISP_FLEX)) continue;
        collect_words(k, words, nw, pending_space);
    }
}

static void layout_box(Node *n, int x, int y, int w, int avail_h);

static void union_rect(Node *n, int x, int y, int w, int h) {
    if (!n->box_set) {
        n->x = x; n->y = y; n->w = w; n->h = h;
        n->box_set = 1;
    } else {
        int x2 = MAX(n->x + n->w, x + w);
        int y2 = MAX(n->y + n->h, y + h);
        if (x < n->x) n->x = x;
        if (y < n->y) n->y = y;
        n->w = x2 - n->x;
        n->h = y2 - n->y;
    }
}

static Word g_word_bufs[WORD_SLOTS][MAX_WORDS];
static int g_lidepth = 0;

static int layout_inline(Node *first, int x0, int y0, int avail_w, const Style *cst, Node **after) {
    if (g_lidepth >= WORD_SLOTS) { *after = first ? first->next : NULL; return 0; }
    Word *words = g_word_bufs[g_lidepth];
    g_lidepth++;
    int nw = 0;
    int pending_space = -1;
    Node *c = first;
    while (c) {
        if (c->type == 0) {
            if (c->st.display == DISP_BLOCK || c->st.display == DISP_FLEX) break;
            if (c->st.display == DISP_NONE) { c = c->next; continue; }
            if (c->st.position == POS_ABSOLUTE) { c = c->next; continue; }
        }
        collect_words(c, words, &nw, &pending_space);
        c = c->next;
    }
    *after = c;
    if (nw == 0) { g_lidepth--; return 0; }

    int cx = 0;
    int line_top = 0;
    int line_h = 0, line_ascent = 0;
    int line_start = 0;
    int total_h = 0;

    for (int i = 0; i < nw; i++) {
        Word *w = &words[i];
        int sb = (cx > 0) ? w->space_before : 0;
        int need = cx + sb + w->w;
        int can_wrap = avail_w < BIG_W && !w->nowrap;
        if (cx > 0 && need > avail_w && cst->white_space != WS_NOWRAP && can_wrap) {
            /* finalize line [line_start, i) */
            int line_w = 0;
            for (int k = line_start; k < i; k++) {
                int r = words[k].x + words[k].w;
                if (r > line_w) line_w = r;
            }
            int off = 0;
            if (cst->text_align == TA_CENTER) off = (avail_w - line_w) / 2;
            else if (cst->text_align == TA_RIGHT) off = avail_w - line_w;
            if (off < 0) off = 0;
            for (int k = line_start; k < i; k++) {
                Word *lw = &words[k];
                int wx = x0 + lw->x + off;
                if (lw->kind == 0) {
                    if (!g_dry) {
                        Frag *f = frag_new();
                        f->node = lw->node;
                        f->text = lw->text;
                        f->len = lw->len;
                        f->x = wx;
                        f->baseline = y0 + line_top + line_ascent;
                        f->w = lw->w;
                        f->line_h = line_h;
                        f->font = lw->font;
                        f->color = lw->color;
                        f->next = lw->node->frags;
                        lw->node->frags = f;
                        union_rect(lw->node, wx, y0 + line_top, lw->w, line_h);
                    }
                } else {
                    int ay = y0 + line_top + (line_h - lw->atom_h) / 2;
                    layout_box(lw->node, wx, ay, lw->atom_w, BIG_W);
                }
            }
            line_top += line_h;
            total_h = line_top;
            cx = 0;
            line_h = 0;
            line_ascent = 0;
            line_start = i;
            sb = 0;
        }
        if (sb > 0) cx += sb;
        w->x = cx;
        cx += w->w;
        if (w->line_h > line_h) line_h = w->line_h;
        if (w->ascent > line_ascent) line_ascent = w->ascent;
    }

    /* final line */
    if (line_start < nw) {
        int line_w = 0;
        for (int k = line_start; k < nw; k++) {
            int r = words[k].x + words[k].w;
            if (r > line_w) line_w = r;
        }
        int off = 0;
        if (avail_w < BIG_W) {
            if (cst->text_align == TA_CENTER) off = (avail_w - line_w) / 2;
            else if (cst->text_align == TA_RIGHT) off = avail_w - line_w;
            if (off < 0) off = 0;
        }
        if (line_ascent == 0) line_ascent = line_h;
        for (int k = line_start; k < nw; k++) {
            Word *lw = &words[k];
            int wx = x0 + lw->x + off;
            if (lw->kind == 0) {
                if (!g_dry) {
                    Frag *f = frag_new();
                    f->node = lw->node;
                    f->text = lw->text;
                    f->len = lw->len;
                    f->x = wx;
                    f->baseline = y0 + line_top + line_ascent;
                    f->w = lw->w;
                    f->line_h = line_h;
                    f->font = lw->font;
                    f->color = lw->color;
                    f->next = lw->node->frags;
                    lw->node->frags = f;
                    union_rect(lw->node, wx, y0 + line_top, lw->w, line_h);
                }
            } else {
                int ay = y0 + line_top + (line_h - lw->atom_h) / 2;
                layout_box(lw->node, wx, ay, lw->atom_w, BIG_W);
            }
        }
        total_h = line_top + line_h;
    }
    g_lidepth--;
    return total_h;
}

/* ------------------------------------------------------------------ */
/* block & flex layout                                                */
/* ------------------------------------------------------------------ */

static int layout_children_flow(Node *n, int cx, int cy, int cw, int avail_h) {
    int ycur = cy;
    Node *c = n->first;
    while (c) {
        if (c->type == 0 && c->st.display == DISP_NONE) { c = c->next; continue; }
        if (c->type == 0 && c->st.position == POS_ABSOLUTE) { c = c->next; continue; }
        int inline_like = (c->type == 1) ||
                          (c->st.display == DISP_INLINE) ||
                          (c->st.display == DISP_INLINE_BLOCK);
        if (inline_like) {
            Node *after = NULL;
            int h = layout_inline(c, cx, ycur, cw, &n->st, &after);
            ycur += h;
            c = after;
            continue;
        }
        Style *cs = &c->st;
        int mt = cs->margin.top == STYLE_AUTO ? 0 : cs->margin.top;
        int mb = cs->margin.bottom == STYLE_AUTO ? 0 : cs->margin.bottom;
        int ml = cs->margin.left == STYLE_AUTO ? 0 : cs->margin.left;
        int mr = cs->margin.right == STYLE_AUTO ? 0 : cs->margin.right;
        ycur += mt;
        int aw = cw - ml - mr;
        if (aw < 0) aw = 0;
        int w;
        if (cs->width >= 0) w = cs->width_pct ? cw * cs->width / 100 : cs->width;
        else w = aw;
        if (cs->max_width >= 0 && w > cs->max_width) w = cs->max_width;
        if (cs->min_width >= 0 && w < cs->min_width) w = cs->min_width;
        int x = cx + ml;
        if (cs->margin.left == STYLE_AUTO && cs->margin.right == STYLE_AUTO) x = cx + (cw - w) / 2;
        else if (cs->margin.left == STYLE_AUTO) x = cx + cw - mr - w;
        if (cs->position == POS_RELATIVE) {
            if (cs->left != STYLE_AUTO) x += cs->left;
            else if (cs->right != STYLE_AUTO) x -= cs->right;
        }
        int yy = ycur;
        if (cs->position == POS_RELATIVE && cs->top != STYLE_AUTO) yy += cs->top;
        else if (cs->position == POS_RELATIVE && cs->bottom != STYLE_AUTO) yy -= cs->bottom;
        layout_box(c, x, yy, w, avail_h);
        ycur += c->h + mb;
        c = c->next;
    }
    return ycur - cy;
}

static int layout_children_flex(Node *n, int cx, int cy, int cw, int known_h) {
    Style *st = &n->st;
    int gap = st->gap;
    Node *items[128];
    int ni = 0;
    for (Node *c = n->first; c && ni < 128; c = c->next) {
        if (c->type != 0) continue;
        if (c->st.display == DISP_NONE) continue;
        if (c->st.position == POS_ABSOLUTE) continue;
        items[ni++] = c;
    }
    if (ni == 0) return 0;
    int item_ah = known_h >= 0 ? known_h : BIG_W;

    if (st->flex_dir == FLEX_ROW) {
        int w[128];
        int total = 0;
        int grow_n = 0;
        for (int i = 0; i < ni; i++) {
            Node *it = items[i];
            Style *s = &it->st;
            int ml = s->margin.left == STYLE_AUTO ? 0 : s->margin.left;
            int mr = s->margin.right == STYLE_AUTO ? 0 : s->margin.right;
            int bw;
            if (s->width >= 0) bw = s->width_pct ? cw * s->width / 100 : s->width;
            else bw = preferred_width(it) - ml - mr;
            if (s->max_width >= 0 && bw > s->max_width) bw = s->max_width;
            if (s->min_width >= 0 && bw < s->min_width) bw = s->min_width;
            if (bw < 0) bw = 0;
            w[i] = bw;
            total += bw + ml + mr;
            if (s->flex_grow) grow_n++;
        }
        total += gap * (ni - 1);
        if (grow_n > 0 && total < cw) {
            int extra = (cw - total) / grow_n;
            for (int i = 0; i < ni; i++) if (items[i]->st.flex_grow) w[i] += extra;
        }
        /* dry pass for heights */
        int saved_dry = g_dry;
        g_dry = 1;
        int cross = 0;
        for (int i = 0; i < ni; i++) {
            Style *s = &items[i]->st;
            int ml = s->margin.left == STYLE_AUTO ? 0 : s->margin.left;
            int mt = s->margin.top == STYLE_AUTO ? 0 : s->margin.top;
            layout_box(items[i], cx + ml, cy + mt, w[i], item_ah);
            int ih = items[i]->h + mt + (s->margin.bottom == STYLE_AUTO ? 0 : s->margin.bottom);
            if (ih > cross) cross = ih;
        }
        g_dry = saved_dry;
        int box_h = known_h >= 0 ? known_h : cross;
        int total2 = 0;
        for (int i = 0; i < ni; i++) {
            Style *s = &items[i]->st;
            total2 += w[i] + (s->margin.left == STYLE_AUTO ? 0 : s->margin.left) +
                      (s->margin.right == STYLE_AUTO ? 0 : s->margin.right);
        }
        total2 += gap * (ni - 1);
        int off = 0, egap = gap;
        if (total2 < cw) {
            if (st->justify == JUST_CENTER) off = (cw - total2) / 2;
            else if (st->justify == JUST_END) off = cw - total2;
            else if (st->justify == JUST_BETWEEN && ni > 1) egap = gap + (cw - total2) / (ni - 1);
        }
        int x = cx + off;
        for (int i = 0; i < ni; i++) {
            Node *it = items[i];
            Style *s = &it->st;
            int ml = s->margin.left == STYLE_AUTO ? 0 : s->margin.left;
            int mr = s->margin.right == STYLE_AUTO ? 0 : s->margin.right;
            int mt = s->margin.top == STYLE_AUTO ? 0 : s->margin.top;
            int mb = s->margin.bottom == STYLE_AUTO ? 0 : s->margin.bottom;
            int iy = cy + mt;
            if (st->align_items == ALIGN_CENTER) iy = cy + (box_h - it->h) / 2;
            else if (st->align_items == ALIGN_END) iy = cy + box_h - it->h - mb;
            layout_box(it, x + ml, iy, w[i], item_ah);
            x += ml + w[i] + mr + egap;
        }
        return box_h;
    }

    /* column */
    int h[128];
    int total = 0;
    for (int i = 0; i < ni; i++) {
        Node *it = items[i];
        Style *s = &it->st;
        int ml = s->margin.left == STYLE_AUTO ? 0 : s->margin.left;
        int mr = s->margin.right == STYLE_AUTO ? 0 : s->margin.right;
        int mt = s->margin.top == STYLE_AUTO ? 0 : s->margin.top;
        int mb = s->margin.bottom == STYLE_AUTO ? 0 : s->margin.bottom;
        int bw;
        if (st->align_items == ALIGN_STRETCH) {
            bw = cw - ml - mr;
            if (s->width >= 0) bw = s->width_pct ? cw * s->width / 100 : s->width;
        } else {
            if (s->width >= 0) bw = s->width_pct ? cw * s->width / 100 : s->width;
            else bw = preferred_width(it) - ml - mr;
        }
        if (s->max_width >= 0 && bw > s->max_width) bw = s->max_width;
        if (s->min_width >= 0 && bw < s->min_width) bw = s->min_width;
        if (bw < 0) bw = 0;
        int saved_dry_c = g_dry;
        g_dry = 1;
        layout_box(it, cx + ml, cy + mt, bw, item_ah);
        g_dry = saved_dry_c;
        h[i] = it->h;
        total += it->h + mt + mb;
    }
    total += gap * (ni - 1);
    {
        int grow_n = 0;
        for (int i = 0; i < ni; i++) if (items[i]->st.flex_grow) grow_n++;
        if (known_h >= 0 && grow_n > 0 && total < known_h) {
            int extra = (known_h - total) / grow_n;
            for (int i = 0; i < ni; i++) if (items[i]->st.flex_grow) h[i] += extra;
        }
    }
    int off = 0, egap = gap;
    if (known_h >= 0 && total < known_h) {
        if (st->justify == JUST_CENTER) off = (known_h - total) / 2;
        else if (st->justify == JUST_END) off = known_h - total;
        else if (st->justify == JUST_BETWEEN && ni > 1) egap = gap + (known_h - total) / (ni - 1);
    }
    int y = cy + off;
    for (int i = 0; i < ni; i++) {
        Node *it = items[i];
        Style *s = &it->st;
        int ml = s->margin.left == STYLE_AUTO ? 0 : s->margin.left;
        int mr = s->margin.right == STYLE_AUTO ? 0 : s->margin.right;
        int mt = s->margin.top == STYLE_AUTO ? 0 : s->margin.top;
        int mb = s->margin.bottom == STYLE_AUTO ? 0 : s->margin.bottom;
        int bw;
        if (st->align_items == ALIGN_STRETCH) {
            bw = cw - ml - mr;
            if (s->width >= 0) bw = s->width_pct ? cw * s->width / 100 : s->width;
        } else {
            if (s->width >= 0) bw = s->width_pct ? cw * s->width / 100 : s->width;
            else bw = preferred_width(it) - ml - mr;
        }
        if (s->max_width >= 0 && bw > s->max_width) bw = s->max_width;
        if (s->min_width >= 0 && bw < s->min_width) bw = s->min_width;
        if (bw < 0) bw = 0;
        int ix = cx + ml;
        if (st->align_items == ALIGN_CENTER) ix = cx + (cw - bw) / 2;
        else if (st->align_items == ALIGN_END) ix = cx + cw - mr - bw;
        int saved_h2 = s->height;
        u8 saved_hp2 = s->height_pct;
        if (s->flex_grow && s->height < 0) { s->height = h[i]; s->height_pct = 0; }
        layout_box(it, ix, y + mt, bw, item_ah);
        s->height = saved_h2;
        s->height_pct = saved_hp2;
        y += h[i] + mt + mb + egap;
    }
    return known_h >= 0 ? known_h : total;
}

static void layout_absolute_children(Node *n) {
    for (Node *c = n->first; c; c = c->next) {
        if (c->type != 0 || c->st.position != POS_ABSOLUTE) continue;
        if (c->st.display == DISP_NONE) continue;
        Style *s = &c->st;
        int pw = n->cw, ph = n->ch;
        if (pw <= 0) pw = n->w;
        if (ph <= 0) ph = n->h;
        int w;
        if (s->width >= 0) w = s->width_pct ? pw * s->width / 100 : s->width;
        else if (s->left != STYLE_AUTO && s->right != STYLE_AUTO) w = pw - s->left - s->right;
        else w = preferred_width(c);
        if (s->max_width >= 0 && w > s->max_width) w = s->max_width;
        if (s->min_width >= 0 && w < s->min_width) w = s->min_width;
        if (w > pw && pw > 0 && !(s->left != STYLE_AUTO && s->right != STYLE_AUTO)) w = pw;
        if (w < 0) w = 0;
        int x = n->cx + (s->left != STYLE_AUTO ? s->left : (s->right != STYLE_AUTO ? pw - w - s->right : 0));
        /* height for bottom-positioned or explicit */
        int h_fixed = -1;
        if (s->height >= 0) h_fixed = s->height_pct ? ph * s->height / 100 : s->height;
        else if (s->top != STYLE_AUTO && s->bottom != STYLE_AUTO) {
            h_fixed = ph - s->top - s->bottom;
            if (h_fixed < 0) h_fixed = 0;
        }
        int y;
        if (s->top != STYLE_AUTO) y = n->cy + s->top;
        else if (s->bottom != STYLE_AUTO && h_fixed >= 0) y = n->cy + ph - s->bottom - h_fixed;
        else if (s->bottom != STYLE_AUTO && s->top == STYLE_AUTO) {
            int saved_dry_a = g_dry;
            g_dry = 1;
            layout_box(c, x, 0, w, ph);
            g_dry = saved_dry_a;
            int hh = h_fixed >= 0 ? h_fixed : c->h;
            y = n->cy + ph - s->bottom - hh;
        } else y = n->cy;
        int saved_h = s->height;
        u8 saved_hp = s->height_pct;
        if (h_fixed >= 0 && s->height < 0) { s->height = h_fixed; s->height_pct = 0; }
        layout_box(c, x, y, w, ph);
        s->height = saved_h;
        s->height_pct = saved_hp;
    }
}

static void layout_box(Node *n, int x, int y, int w, int avail_h) {
    Style *st = &n->st;
    if (st->display == DISP_NONE) {
        n->x = n->y = n->w = n->h = 0;
        return;
    }
    if (n->type == 0 && st->position == POS_RELATIVE) {
        if (st->left != STYLE_AUTO) x += st->left;
        else if (st->right != STYLE_AUTO) x -= st->right;
        if (st->top != STYLE_AUTO) y += st->top;
        else if (st->bottom != STYLE_AUTO) y -= st->bottom;
    }
    if (w < 0) w = 0;
    int bw = st->border_w;
    int padt = st->padding.top, padb = st->padding.bottom;
    int padl = st->padding.left, padr = st->padding.right;
    int cw = w - 2 * bw - padl - padr;
    if (cw < 0) cw = 0;

    n->x = x;
    n->y = y;
    n->w = w;
    n->cx = x + bw + padl;
    n->cy = y + bw + padt;
    n->cw = cw;
    n->box_set = 1;

    int known_h = -1;
    if (st->height >= 0) {
        known_h = st->height_pct ? (avail_h < BIG_W ? avail_h * st->height / 100 : 0) : st->height;
    }

    int content_h = 0;
    int inner_avail_h = known_h >= 0 ? known_h - 2 * bw - padt - padb : BIG_W;
    if (st->display == DISP_FLEX) {
        int inner_known_h = known_h >= 0 ? known_h - 2 * bw - padt - padb : -1;
        content_h = layout_children_flex(n, n->cx, n->cy, cw, inner_known_h);
        if (known_h >= 0) content_h = inner_known_h;
    } else {
        content_h = layout_children_flow(n, n->cx, n->cy, cw, inner_avail_h);
    }

    int h;
    if (known_h >= 0) h = known_h;
    else h = content_h + 2 * bw + padt + padb;
    if (h < 0) h = 0;
    n->h = h;
    n->ch = h - 2 * bw - padt - padb;
    if (n->ch < 0) n->ch = 0;

    layout_absolute_children(n);
}

static void fix_inline_rects(Node *n) {
    for (Node *c = n->first; c; c = c->next) fix_inline_rects(c);
    if (n->type == 0 && !n->box_set && n->st.display != DISP_NONE) {
        int any = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        for (Node *c = n->first; c; c = c->next) {
            if (!c->box_set) continue;
            if (!any) { x0 = c->x; y0 = c->y; x1 = c->x + c->w; y1 = c->y + c->h; any = 1; }
            else {
                if (c->x < x0) x0 = c->x;
                if (c->y < y0) y0 = c->y;
                if (c->x + c->w > x1) x1 = c->x + c->w;
                if (c->y + c->h > y1) y1 = c->y + c->h;
            }
        }
        if (any) {
            n->x = x0; n->y = y0; n->w = x1 - x0; n->h = y1 - y0;
            n->cx = x0; n->cy = y0; n->cw = n->w; n->ch = n->h;
            n->box_set = 1;
        } else {
            n->x = n->y = n->w = n->h = 0;
            n->cx = n->cy = n->cw = n->ch = 0;
        }
    }
}

static void layout_node_top(Node *n, int x, int y, int avail_w, int avail_h) {
    Style *st = &n->st;
    if (st->display == DISP_NONE) { n->x = n->y = n->w = n->h = 0; return; }
    int ml = st->margin.left == STYLE_AUTO ? 0 : st->margin.left;
    int mr = st->margin.right == STYLE_AUTO ? 0 : st->margin.right;
    int w;
    if (st->width >= 0) w = st->width_pct ? avail_w * st->width / 100 : st->width;
    else if (st->display == DISP_INLINE_BLOCK || st->display == DISP_INLINE) {
        int pref = preferred_width(n) - node_margin_h(n);
        w = MIN(pref, avail_w - ml - mr);
        if (w < 0) w = 0;
    } else {
        w = avail_w - ml - mr;
    }
    if (st->max_width >= 0 && w > st->max_width) w = st->max_width;
    if (st->min_width >= 0 && w < st->min_width) w = st->min_width;
    if (w < 0) w = 0;
    int px = x + ml;
    if (st->margin.left == STYLE_AUTO && st->margin.right == STYLE_AUTO) px = x + (avail_w - w) / 2;
    else if (st->margin.left == STYLE_AUTO) px = x + avail_w - mr - w;
    layout_box(n, px, y, w, avail_h);
}

void layout_document(Doc *doc) {
    g_dry = 0;
    doc_reset_fragments();
    if (doc->have_hover) {
        Node *h = doc_resolve_path(doc, doc->hover_path, doc->hover_depth);
        while (h) { h->hover = 1; h = h->parent; }
    }
    css_compute_styles(doc);
    Node *root = doc->root;
    Style *st = &root->st;
    st->display = DISP_BLOCK;
    st->position = POS_STATIC;
    int bw = st->border_w;
    int cw = doc->width - 2 * bw - st->padding.left - st->padding.right;
    if (cw < 0) cw = 0;
    root->x = 0;
    root->y = 0;
    root->w = doc->width;
    root->cx = bw + st->padding.left;
    root->cy = bw + st->padding.top;
    root->cw = cw;
    root->box_set = 1;
    if (st->display == DISP_FLEX) layout_children_flex(root, root->cx, root->cy, cw, doc->height);
    else layout_children_flow(root, root->cx, root->cy, cw, doc->height);
    int maxb = 0;
    for (Node *c = root->first; c; c = c->next) {
        if (c->type == 0 && c->st.display == DISP_NONE) continue;
        if (c->type == 0 && c->st.position == POS_ABSOLUTE) continue;
        int b = c->box_set ? c->y + c->h : 0;
        if (b > maxb) maxb = b;
    }
    root->h = doc->height;
    root->ch = doc->height - 2 * bw - st->padding.top - st->padding.bottom;
    layout_absolute_children(root);
    fix_inline_rects(root);
}
