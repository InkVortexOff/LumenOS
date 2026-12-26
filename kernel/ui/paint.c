#include "dom.h"
#include "arch.h"
#include "lib.h"
#include "fb.h"

static int cstack[32][4];
static int csp = 0;

static void clip_push(int x0, int y0, int x1, int y1) {
    if (csp > 0) {
        x0 = MAX(x0, cstack[csp - 1][0]);
        y0 = MAX(y0, cstack[csp - 1][1]);
        x1 = MIN(x1, cstack[csp - 1][2]);
        y1 = MIN(y1, cstack[csp - 1][3]);
    }
    if (csp < 32) {
        cstack[csp][0] = x0; cstack[csp][1] = y0; cstack[csp][2] = x1; cstack[csp][3] = y1;
        csp++;
    }
    fb_clip_set(x0, y0, x1, y1);
}

static void clip_pop(void) {
    if (csp > 0) csp--;
    if (csp > 0) {
        fb_clip_set(cstack[csp - 1][0], cstack[csp - 1][1], cstack[csp - 1][2], cstack[csp - 1][3]);
    } else {
        fb_clip_reset();
    }
}

void draw_text_clipped(const FontFace *f, const char *s, int len, int x, int baseline, u32 color, u8 alpha) {
    int cx0 = csp ? cstack[csp - 1][0] : 0;
    int cy0 = csp ? cstack[csp - 1][1] : 0;
    int cx1 = csp ? cstack[csp - 1][2] : (int)g_fb.width;
    int cy1 = csp ? cstack[csp - 1][3] : (int)g_fb.height;
    int pen = x;
    int cr = (int)color_r(color), cg = (int)color_g(color), cb = (int)color_b(color);
    int i = 0;
    while (i < len) {
        u32 cp;
        int n = utf8_next(s + i, &cp);
        i += n;
        const FontGlyph *g = font_glyph(f, cp);
        if (!g) g = font_glyph(f, '?');
        if (!g) { pen += 7; continue; }
        if (g->w && g->h) {
            const u8 *bits = f->bits + g->off;
            int gx = pen + g->bx;
            int gy = baseline + g->top;
            int r0 = 0, r1 = g->h;
            if (gy < cy0) r0 = cy0 - gy;
            if (gy + g->h > cy1) r1 = cy1 - gy;
            int px0 = MAX(gx, cx0), px1 = MIN(gx + (int)g->w, cx1);
            if (px1 > px0) {
                for (int row = r0; row < r1; row++) {
                    int py = gy + row;
                    u32 *prow = (u32 *)(g_fb.addr + (u64)py * g_fb.pitch);
                    const u8 *brow = bits + row * g->w;
                    for (int px = px0; px < px1; px++) {
                        u8 cov = brow[px - gx];
                        if (!cov) continue;
                        u8 a = (u8)((u32)cov * alpha / 255);
                        if (!a) continue;
                        u32 *p = &prow[px];
                        if (a == 255) { *p = color & 0xFFFFFF; continue; }
                        u32 d = *p;
                        u32 ia = 255 - a;
                        *p = (((cr * a + (int)color_r(d) * ia) >> 8) << 16) |
                             (((cg * a + (int)color_g(d) * ia) >> 8) << 8) |
                             ((cb * a + (int)color_b(d) * ia) >> 8);
                    }
                }
            }
        }
        pen += g->adv;
    }
}

void draw_text(const FontFace *f, const char *s, int len, int x, int baseline, u32 color, u8 alpha) {
    draw_text_clipped(f, s, len, x, baseline, color, alpha);
}

static void paint_node(Node *n, u8 alpha) {
    Style *st = &n->st;
    if (st->display == DISP_NONE) return;
    u8 a = (u8)((u32)alpha * st->opacity / 255);
    if (a == 0) return;

    if (n->type == 1) {
        if (n->frags) {
            for (Frag *f = n->frags; f; f = f->next) {
                draw_text(f->font, f->text, f->len, f->x, f->baseline, f->color, a);
            }
        }
        return;
    }

    int x = n->x, y = n->y, w = n->w, h = n->h;

    if (w > 0 && h > 0) {
        if (st->shadow_blur > 0 || st->shadow_x || st->shadow_y) {
            int sa = (int)color_a(st->shadow_color);
            if (sa > 0) {
                int blur = st->shadow_blur > 0 ? st->shadow_blur : 2;
                int skx = 0, sky = 0, skw = 0, skh = 0;
                int opaque_bg = (st->bg_type == BG_SOLID && color_a(st->bg1) == 255) || st->bg_type >= BG_GRAD_V;
                if (opaque_bg) {
                    int ins = fb_shadow_core_inset(blur);
                    int cx0 = x + st->shadow_x + ins, cy0 = y + st->shadow_y + ins;
                    int cx1 = x + st->shadow_x + w - ins, cy1 = y + st->shadow_y + h - ins;
                    if (cx0 < x) cx0 = x;
                    if (cy0 < y) cy0 = y;
                    if (cx1 > x + w) cx1 = x + w;
                    if (cy1 > y + h) cy1 = y + h;
                    if (cx1 > cx0 && cy1 > cy0) { skx = cx0; sky = cy0; skw = cx1 - cx0; skh = cy1 - cy0; }
                }
                fb_shadow_ex(x + st->shadow_x, y + st->shadow_y, w, h, st->radius, blur,
                             st->shadow_color & 0xFFFFFF, (u8)((u32)sa * a / 255), skx, sky, skw, skh);
            }
        }
        if (st->bg_type == BG_SOLID) {
            u8 ba = (u8)((u32)color_a(st->bg1) * a / 255);
            fb_round_rect_alpha(x, y, w, h, st->radius, st->bg1 & 0xFFFFFF, ba);
        } else if (st->bg_type == BG_GRAD_V) {
            fb_round_gradient_dir(x, y, w, h, st->radius, st->bg1 & 0xFFFFFF, st->bg2 & 0xFFFFFF, 0);
        } else if (st->bg_type == BG_GRAD_H) {
            fb_round_gradient_dir(x, y, w, h, st->radius, st->bg1 & 0xFFFFFF, st->bg2 & 0xFFFFFF, 1);
        } else if (st->bg_type == BG_GRAD_D) {
            fb_round_gradient_dir(x, y, w, h, st->radius, st->bg1 & 0xFFFFFF, st->bg2 & 0xFFFFFF, 2);
        }
        if (st->border_w > 0) {
            u8 ba = (u8)((u32)color_a(st->border_color) * a / 255);
            fb_round_border_alpha(x, y, w, h, st->radius, st->border_w, st->border_color & 0xFFFFFF, ba);
        }
        if (st->border_bottom_w > 0) {
            u8 ba = (u8)((u32)color_a(st->border_bottom_color) * a / 255);
            fb_blend_rect(x, y + h - st->border_bottom_w, w, st->border_bottom_w,
                          st->border_bottom_color & 0xFFFFFF, ba);
        }
    }

    int pushed = 0;
    if (st->overflow_hidden) {
        clip_push(n->cx, n->cy, n->cx + n->cw, n->cy + n->ch);
        pushed = 1;
    }

    for (Node *c = n->first; c; c = c->next) {
        if (c->type == 0 && c->st.z_index > 0) continue;
        paint_node(c, a);
    }
    Node *zc[16];
    int nz = 0;
    for (Node *c = n->first; c && nz < 16; c = c->next) {
        if (c->type == 0 && c->st.z_index > 0 && c->st.display != DISP_NONE) zc[nz++] = c;
    }
    for (int i = 1; i < nz; i++) {
        Node *k = zc[i];
        int j = i - 1;
        while (j >= 0 && zc[j]->st.z_index > k->st.z_index) { zc[j + 1] = zc[j]; j--; }
        zc[j + 1] = k;
    }
    for (int i = 0; i < nz; i++) paint_node(zc[i], a);

    if (pushed) clip_pop();
}

void paint_doc(Doc *doc, int clip_x, int clip_y, int clip_w, int clip_h) {
    csp = 0;
    clip_push(clip_x, clip_y, clip_x + clip_w, clip_y + clip_h);
    paint_node(doc->root, 255);
    csp = 0;
    fb_clip_reset();
}

void doc_paint(Doc *doc, int ox, int oy, int clip_x, int clip_y, int clip_w, int clip_h) {
    (void)ox; (void)oy;
    paint_doc(doc, clip_x, clip_y, clip_w, clip_h);
}

/* ------------------------------------------------------------------ */
/* hit testing                                                        */
/* ------------------------------------------------------------------ */

static int is_actionable(Node *n) {
    return node_has_attr(n, "data-act") || node_has_attr(n, "data-drag") || node_has_attr(n, "data-input");
}

static Node *hit_rec(Node *n, int px, int py, int want_action, int cx0, int cy0, int cx1, int cy1) {
    if (n->type == 0 && n->st.display == DISP_NONE) return NULL;
    if (px < cx0 || py < cy0 || px >= cx1 || py >= cy1) return NULL;

    int inside_self = (n->type == 0) && px >= n->x && py >= n->y && px < n->x + n->w && py < n->y + n->h;
    if (n->type == 0 && !inside_self && n->st.overflow_hidden) return NULL;

    int nx0 = cx0, ny0 = cy0, nx1 = cx1, ny1 = cy1;
    if (n->type == 0 && n->st.overflow_hidden) {
        nx0 = MAX(nx0, n->cx);
        ny0 = MAX(ny0, n->cy);
        nx1 = MIN(nx1, n->cx + n->cw);
        ny1 = MIN(ny1, n->cy + n->ch);
    }

    Node *kids[512];
    int nk = 0;
    for (Node *c = n->first; c && nk < 512; c = c->next) kids[nk++] = c;

    /* z > 0 children first, highest z on top */
    for (int pass = 1; pass >= 0; pass--) {
        for (int i = nk - 1; i >= 0; i--) {
            Node *c = kids[i];
            int z = (c->type == 0) ? c->st.z_index : 0;
            if (pass == 1 ? z <= 0 : z > 0) continue;
            Node *r = hit_rec(c, px, py, want_action, nx0, ny0, nx1, ny1);
            if (r) return r;
        }
    }

    if (n->type == 0 && inside_self) {
        if (!want_action || is_actionable(n)) return n;
    }
    return NULL;
}

Node *doc_hit(Doc *doc, int px, int py) {
    return hit_rec(doc->root, px, py, 0, 0, 0, (int)g_fb.width, (int)g_fb.height);
}

Node *doc_hit_action(Doc *doc, int px, int py) {
    return hit_rec(doc->root, px, py, 1, 0, 0, (int)g_fb.width, (int)g_fb.height);
}
