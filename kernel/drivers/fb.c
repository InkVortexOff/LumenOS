#include "fb.h"
#include "arch.h"
#include "lib.h"

FbInfo g_fb;

static u64 g_vram_addr = 0;
static u32 *g_vram = NULL;
static u32 *g_backup = NULL;
static u32 g_backup_w = 0, g_backup_h = 0;

static void copy64(u64 *dst, const u64 *src, u64 bytes);

static int g_clip[4];
static int g_clip_on = 0;

void fb_clip_set(int x0, int y0, int x1, int y1) {
    g_clip[0] = x0; g_clip[1] = y0; g_clip[2] = x1; g_clip[3] = y1;
    g_clip_on = 1;
}

void fb_clip_reset(void) { g_clip_on = 0; }

static inline int clip_x0(void) { return g_clip_on && g_clip[0] > 0 ? g_clip[0] : 0; }
static inline int clip_y0(void) { return g_clip_on && g_clip[1] > 0 ? g_clip[1] : 0; }
static inline int clip_x1(void) { return g_clip_on && g_clip[2] < (int)g_fb.width ? g_clip[2] : (int)g_fb.width; }
static inline int clip_y1(void) { return g_clip_on && g_clip[3] < (int)g_fb.height ? g_clip[3] : (int)g_fb.height; }

int fb_init(u64 addr, u32 pitch, u32 width, u32 height, u32 bpp) {
    g_vram_addr = addr;
    g_vram = (u32 *)addr;
    u64 bytes = (u64)width * height * 4;
    u32 *back = (u32 *)kmalloc(bytes);
    if (back) {
        memset(back, 0, bytes);
        g_fb.addr = (u64)back;
    } else {
        g_fb.addr = addr;
    }
    g_fb.pitch = width * 4;
    g_fb.width = width;
    g_fb.height = height;
    g_fb.bpp = bpp;
    g_fb.ready = 1;
    return 0;
}

void fb_flip(void) {
    if (!g_vram || g_fb.addr == g_vram_addr) return;
    if (g_fb.pitch == g_fb.width * 4) {
        copy64((u64 *)g_vram_addr, (const u64 *)g_fb.addr, (u64)g_fb.width * g_fb.height * 4);
    } else {
        for (u32 yy = 0; yy < g_fb.height; yy++) {
            copy64((u64 *)(g_vram_addr + (u64)yy * g_fb.pitch),
                   (const u64 *)(g_fb.addr + (u64)yy * g_fb.pitch), (u64)g_fb.width * 4);
        }
    }
}

u32 fb_vram_get(int x, int y) {
    if ((u32)x >= g_fb.width || (u32)y >= g_fb.height) return 0;
    return g_vram[(u64)y * (g_fb.pitch / 4) + (u32)x];
}

void fb_vram_put(int x, int y, u32 c) {
    if ((u32)x >= g_fb.width || (u32)y >= g_fb.height) return;
    g_vram[(u64)y * (g_fb.pitch / 4) + (u32)x] = c;
}

void fb_vram_blend(int x, int y, u32 c, u8 a) {
    if ((u32)x >= g_fb.width || (u32)y >= g_fb.height) return;
    u32 *p = &g_vram[(u64)y * (g_fb.pitch / 4) + (u32)x];
    if (a == 0) return;
    if (a == 255) { *p = c; return; }
    u32 d = *p;
    u32 ia = 255 - a;
    *p = ((((color_r(c) * a + color_r(d) * ia) >> 8)) << 16) |
         ((((color_g(c) * a + color_g(d) * ia) >> 8)) << 8) |
         ((color_b(c) * a + color_b(d) * ia) >> 8);
}

static inline u32 *fb_row(int y) {
    return (u32 *)(g_fb.addr + (u64)y * g_fb.pitch);
}

void fb_pixel(int x, int y, u32 c) {
    if (x < clip_x0() || y < clip_y0() || x >= clip_x1() || y >= clip_y1()) return;
    fb_row(y)[x] = c;
}

u32 fb_get(int x, int y) {
    if ((u32)x >= g_fb.width || (u32)y >= g_fb.height) return 0;
    return fb_row(y)[x];
}

void fb_blend(int x, int y, u32 c, u8 a) {
    if (a == 0) return;
    if (x < clip_x0() || y < clip_y0() || x >= clip_x1() || y >= clip_y1()) return;
    u32 *p = &fb_row(y)[x];
    if (a == 255) { *p = c; return; }
    u32 d = *p;
    u32 ia = 255 - a;
    *p = ((((color_r(c) * a + color_r(d) * ia) >> 8)) << 16) |
         ((((color_g(c) * a + color_g(d) * ia) >> 8)) << 8) |
         ((color_b(c) * a + color_b(d) * ia) >> 8);
}

void fb_fill(int x, int y, int w, int h, u32 c) {
    if (w <= 0 || h <= 0) return;
    int x0 = MAX(x, clip_x0()), y0 = MAX(y, clip_y0());
    int x1 = MIN(x + w, clip_x1()), y1 = MIN(y + h, clip_y1());
    for (int yy = y0; yy < y1; yy++) {
        u32 *row = fb_row(yy);
        for (int xx = x0; xx < x1; xx++) row[xx] = c;
    }
}

void fb_blend_rect(int x, int y, int w, int h, u32 c, u8 a) {
    if (a == 255) { fb_fill(x, y, w, h, c); return; }
    if (a == 0 || w <= 0 || h <= 0) return;
    int x0 = MAX(x, clip_x0()), y0 = MAX(y, clip_y0());
    int x1 = MIN(x + w, clip_x1()), y1 = MIN(y + h, clip_y1());
    u32 ia = 255 - a;
    u32 cr = color_r(c) * a, cg = color_g(c) * a, cb = color_b(c) * a;
    for (int yy = y0; yy < y1; yy++) {
        u32 *row = fb_row(yy);
        for (int xx = x0; xx < x1; xx++) {
            u32 d = row[xx];
            row[xx] = (((cr + color_r(d) * ia) >> 8) << 16) |
                      (((cg + color_g(d) * ia) >> 8) << 8) |
                      ((cb + color_b(d) * ia) >> 8);
        }
    }
}

void fb_gradient_v(int x, int y, int w, int h, u32 top, u32 bottom) {
    if (h <= 0 || w <= 0) return;
    int x0 = MAX(x, clip_x0()), x1 = MIN(x + w, clip_x1());
    for (int i = 0; i < h; i++) {
        int yy = y + i;
        if (yy < clip_y0() || yy >= clip_y1()) continue;
        u32 c = color_lerp(top, bottom, i, h - 1);
        u32 *row = fb_row(yy);
        for (int xx = x0; xx < x1; xx++) row[xx] = c;
    }
}

void fb_gradient_h(int x, int y, int w, int h, u32 left, u32 right) {
    if (w <= 0 || h <= 0) return;
    int y0 = MAX(y, clip_y0()), y1 = MIN(y + h, clip_y1());
    int x0 = MAX(x, clip_x0()), x1 = MIN(x + w, clip_x1());
    for (int yy = y0; yy < y1; yy++) {
        u32 *row = fb_row(yy);
        for (int xx = x0; xx < x1; xx++) {
            row[xx] = color_lerp(left, right, xx - x, w - 1);
        }
    }
}

int round_cover4(int px, int py, int x, int y, int w, int h, int r) {
    if (r <= 0) return (px >= x && py >= y && px < x + w && py < y + h) ? 4 : 0;
    if (px < x || py < y || px >= x + w || py >= y + h) return 0;
    int r4 = r * 4;
    int cx = x + r, cy = y + r;
    int rx = x + w - r, ry = y + h - r;
    if ((px >= cx && px < rx) || (py >= cy && py < ry)) return 4;
    int qex = (px < cx ? cx : rx) * 4;
    int qey = (py < cy ? cy : ry) * 4;
    int inside = 0;
    for (int sy = 0; sy < 2; sy++) {
        for (int sx = 0; sx < 2; sx++) {
            int qx = px * 4 + 1 + sx * 2;
            int qy = py * 4 + 1 + sy * 2;
            int dx = qx - qex, dy = qy - qey;
            if (dx * dx + dy * dy <= r4 * r4) inside++;
        }
    }
    return inside;
}

static inline void blend_px(u32 *p, u32 c, u8 a) {
    if (a == 255) { *p = c; return; }
    u32 d = *p;
    u32 ia = 255 - a;
    *p = ((((color_r(c) * a + color_r(d) * ia) >> 8)) << 16) |
         ((((color_g(c) * a + color_g(d) * ia) >> 8)) << 8) |
         ((color_b(c) * a + color_b(d) * ia) >> 8);
}

/* dir: 0 = vertical, 1 = horizontal, 2 = diagonal */
static inline void row_blend(u32 *row, int x0, int x1, u32 c, u8 a) {
    if (x1 <= x0) return;
    if (a == 255) {
        for (int xx = x0; xx < x1; xx++) row[xx] = c;
    } else if (a == 0) {
        return;
    } else {
        u32 cr = color_r(c) * a, cg = color_g(c) * a, cb = color_b(c) * a;
        u32 ia = 255 - a;
        for (int xx = x0; xx < x1; xx++) {
            u32 d = row[xx];
            row[xx] = (((cr + color_r(d) * ia) >> 8) << 16) |
                      (((cg + color_g(d) * ia) >> 8) << 8) |
                      ((cb + color_b(d) * ia) >> 8);
        }
    }
}

static void round_fill_dir(int x, int y, int w, int h, int r, u32 top, u32 bottom, u8 alpha, int dir) {
    if (w <= 0 || h <= 0 || alpha == 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    int x0 = MAX(x, clip_x0()), y0 = MAX(y, clip_y0());
    int x1 = MIN(x + w, clip_x1()), y1 = MIN(y + h, clip_y1());
    if (x1 <= x0 || y1 <= y0) return;

    for (int yy = y0; yy < y1; yy++) {
        u32 *row = fb_row(yy);
        int yrel = yy - y;
        int corner_row = r > 0 && (yrel < r || yrel >= h - r);
        if (dir == 0) {
            u32 c = (h > 1) ? color_lerp(top, bottom, yrel, h - 1) : top;
            if (!corner_row) {
                row_blend(row, MAX(x, x0), MIN(x + w, x1), c, alpha);
            } else {
                int mid0 = MAX(x + r, x0), mid1 = MIN(x + w - r, x1);
                row_blend(row, mid0, mid1, c, alpha);
                for (int xx = x; xx < x + r; xx++) {
                    if (xx < x0 || xx >= x1) continue;
                    int cov = round_cover4(xx, yy, x, y, w, h, r);
                    if (cov) blend_px(&row[xx], c, (u8)((u32)alpha * cov / 4));
                }
                for (int xx = x + w - r; xx < x + w; xx++) {
                    if (xx < x0 || xx >= x1) continue;
                    int cov = round_cover4(xx, yy, x, y, w, h, r);
                    if (cov) blend_px(&row[xx], c, (u8)((u32)alpha * cov / 4));
                }
            }
        } else {
            for (int xx = MAX(x, x0); xx < MIN(x + w, x1); xx++) {
                int cov = corner_row ? round_cover4(xx, yy, x, y, w, h, r) : 4;
                if (!cov) continue;
                u32 c = (dir == 1) ? ((w > 1) ? color_lerp(top, bottom, xx - x, w - 1) : top)
                                   : ((w + h > 2) ? color_lerp(top, bottom, (xx - x) + yrel, w + h - 2) : top);
                blend_px(&row[xx], c, (u8)((u32)alpha * cov / 4));
            }
        }
    }
}

void fb_round_rect_alpha(int x, int y, int w, int h, int r, u32 c, u8 a) {
    round_fill_dir(x, y, w, h, r, c, c, a, 0);
}

void fb_round_rect(int x, int y, int w, int h, int r, u32 c) {
    round_fill_dir(x, y, w, h, r, c, c, 255, 0);
}

void fb_round_gradient(int x, int y, int w, int h, int r, u32 top, u32 bottom) {
    round_fill_dir(x, y, w, h, r, top, bottom, 255, 0);
}

void fb_round_gradient_dir(int x, int y, int w, int h, int r, u32 c1, u32 c2, int dir) {
    round_fill_dir(x, y, w, h, r, c1, c2, 255, dir);
}

void fb_round_border_alpha(int x, int y, int w, int h, int r, int bw, u32 c, u8 a) {
    if (bw <= 0 || w <= 0 || h <= 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    int ir = r > bw ? r - bw : 0;
    int x0 = MAX(x, clip_x0()), y0 = MAX(y, clip_y0());
    int x1 = MIN(x + w, clip_x1()), y1 = MIN(y + h, clip_y1());
    if (x1 <= x0 || y1 <= y0) return;
    for (int yy = y0; yy < y1; yy++) {
        u32 *row = fb_row(yy);
        int yrel = yy - y;
        int corner_row = r > 0 && (yrel < r || yrel >= h - r);
        if (!corner_row) {
            if (yrel < bw) row_blend(row, MAX(x, x0), MIN(x + w, x1), c, a);
            else if (yrel >= h - bw) row_blend(row, MAX(x, x0), MIN(x + w, x1), c, a);
            else {
                row_blend(row, MAX(x, x0), MIN(x + bw, x1), c, a);
                row_blend(row, MAX(x + w - bw, x0), MIN(x + w, x1), c, a);
            }
        } else {
            for (int xx = MAX(x, x0); xx < MIN(x + w, x1); xx++) {
                int cov = round_cover4(xx, yy, x, y, w, h, r);
                if (cov == 0) continue;
                int cin = 0;
                if (w > 2 * bw && h > 2 * bw)
                    cin = round_cover4(xx, yy, x + bw, y + bw, w - 2 * bw, h - 2 * bw, ir);
                else continue;
                int ring = cov - cin;
                if (ring <= 0) continue;
                blend_px(&row[xx], c, (u8)((u32)a * ring / 4));
            }
        }
    }
}

void fb_round_border(int x, int y, int w, int h, int r, int bw, u32 c) {
    fb_round_border_alpha(x, y, w, h, r, bw, c, 255);
}

#define SHADOW_CACHE_N 8

typedef struct {
    int w, h, r, blur;
    int ox, oy, mw, mh;
    int core;
    u8 *map;
} ShadowEntry;

static ShadowEntry g_sce[SHADOW_CACHE_N];
static int g_sc_next = 0;

static void box_blur_h(const u8 *src, u8 *dst, int w, int h, int r) {
    int win = 2 * r + 1;
    for (int y = 0; y < h; y++) {
        const u8 *srow = src + (u64)y * w;
        u8 *drow = dst + (u64)y * w;
        int sum = 0;
        for (int x = 0; x <= r && x < w; x++) sum += srow[x];
        for (int x = 0; x < w; x++) {
            drow[x] = (u8)(sum / win);
            int add = x + r + 1;
            int sub = x - r;
            if (add < w) sum += srow[add];
            if (sub >= 0) sum -= srow[sub];
        }
    }
}

static void box_blur_v(const u8 *src, u8 *dst, int w, int h, int r) {
    int win = 2 * r + 1;
    for (int x = 0; x < w; x++) {
        int sum = 0;
        for (int y = 0; y <= r && y < h; y++) sum += src[(u64)y * w + x];
        for (int y = 0; y < h; y++) {
            dst[(u64)y * w + x] = (u8)(sum / win);
            int add = y + r + 1;
            int sub = y - r;
            if (add < h) sum += src[(u64)add * w + x];
            if (sub >= 0) sum -= src[(u64)sub * w + x];
        }
    }
}

static ShadowEntry *shadow_entry(int w, int h, int r, int blur) {
    for (int i = 0; i < SHADOW_CACHE_N; i++) {
        ShadowEntry *e = &g_sce[i];
        if (e->map && e->w == w && e->h == h && e->r == r && e->blur == blur) return e;
    }
    int br = (blur + 2) / 3;
    if (br < 1) br = 1;
    int pad = 2 * br + 2;
    int mw = w + 2 * pad, mh = h + 2 * pad;
    u64 bytes = (u64)mw * mh;
    u8 *map = (u8 *)kmalloc(bytes);
    u8 *tmp = (u8 *)kmalloc(bytes);
    if (!map || !tmp) {
        if (map) kfree(map);
        if (tmp) kfree(tmp);
        return NULL;
    }
    memset(map, 0, bytes);
    for (int yy = 0; yy < h; yy++) {
        u8 *row = map + (u64)(yy + pad) * mw;
        for (int xx = 0; xx < w; xx++) {
            int cov = round_cover4(xx, yy, 0, 0, w, h, r);
            if (cov) row[xx + pad] = (u8)(cov * 63);
        }
    }
    for (int pass = 0; pass < 2; pass++) {
        box_blur_h(map, tmp, mw, mh, br);
        box_blur_v(tmp, map, mw, mh, br);
    }
    kfree(tmp);

    ShadowEntry *e = &g_sce[g_sc_next];
    g_sc_next = (g_sc_next + 1) % SHADOW_CACHE_N;
    if (e->map) kfree(e->map);
    e->map = map;
    e->w = w; e->h = h; e->r = r; e->blur = blur;
    e->ox = pad; e->oy = pad;
    e->mw = mw; e->mh = mh;
    e->core = 2 * br;
    return e;
}

void fb_shadow_prepare(int w, int h, int r, int blur) {
    if (w > 0 && h > 0 && blur > 0) shadow_entry(w, h, r, blur);
}

int fb_shadow_core_inset(int blur) {
    int br = (blur + 2) / 3;
    if (br < 1) br = 1;
    return 2 * br;
}

void fb_shadow_ex(int x, int y, int w, int h, int r, int blur, u32 c, u8 alpha,
                  int skip_x, int skip_y, int skip_w, int skip_h) {
    if (blur <= 0 || alpha == 0 || w <= 0 || h <= 0) return;
    ShadowEntry *e = shadow_entry(w, h, r, blur);
    if (!e) return;
    int sx = x - e->ox, sy = y - e->oy;
    int x0 = MAX(sx, clip_x0()), y0 = MAX(sy, clip_y0());
    int x1 = MIN(sx + e->mw, clip_x1()), y1 = MIN(sy + e->mh, clip_y1());
    int has_skip = (skip_w > 0 && skip_h > 0);
    u32 cr = color_r(c), cg = color_g(c), cb = color_b(c);
    for (int yy = y0; yy < y1; yy++) {
        int row_skip = has_skip && yy >= skip_y && yy < skip_y + skip_h;
        u32 *row = fb_row(yy);
        const u8 *m = e->map + (u64)(yy - sy) * e->mw;
        for (int xx = x0; xx < x1; xx++) {
            if (row_skip && xx >= skip_x && xx < skip_x + skip_w) { xx = skip_x + skip_w - 1; continue; }
            u8 mv = m[xx - sx];
            if (!mv) continue;
            u8 a = (u8)((u32)mv * alpha / 255);
            if (!a) continue;
            u32 *p = &row[xx];
            if (a == 255) { *p = c; continue; }
            u32 d = *p;
            u32 ia = 255 - a;
            *p = (((cr * a + color_r(d) * ia) >> 8) << 16) |
                 (((cg * a + color_g(d) * ia) >> 8) << 8) |
                 ((cb * a + color_b(d) * ia) >> 8);
        }
    }
}

void fb_shadow(int x, int y, int w, int h, int r, int blur, u32 c, u8 alpha) {
    fb_shadow_ex(x, y, w, h, r, blur, c, alpha, 0, 0, 0, 0);
}

void fb_blit(int x, int y, int w, int h, const u32 *src, int src_pitch_px) {
    for (int yy = 0; yy < h; yy++) {
        int py = y + yy;
        if (py < clip_y0() || py >= clip_y1()) continue;
        u32 *dst = fb_row(py);
        const u32 *s = src + (u64)yy * src_pitch_px;
        int px0 = MAX(x, clip_x0()), px1 = MIN(x + w, clip_x1());
        for (int xx = px0; xx < px1; xx++) dst[xx] = s[xx - x];
    }
}

static void copy64(u64 *dst, const u64 *src, u64 bytes) {
    u64 n = bytes / 8;
    for (u64 i = 0; i < n; i++) dst[i] = src[i];
}

void fb_backup(void) {
    if (g_backup && g_backup_w == g_fb.width && g_backup_h == g_fb.height) return;
    if (g_backup) kfree(g_backup);
    u64 size = (u64)g_fb.width * g_fb.height * 4;
    g_backup = (u32 *)kmalloc(size);
    if (!g_backup) return;
    g_backup_w = g_fb.width;
    g_backup_h = g_fb.height;
    int sx = clip_x0(), sy = clip_y0(), sx1 = clip_x1(), sy1 = clip_y1();
    fb_clip_reset();
    if (g_fb.pitch == g_fb.width * 4) {
        copy64((u64 *)g_backup, (const u64 *)g_fb.addr, (u64)g_fb.width * g_fb.height * 4);
    } else {
        for (u32 yy = 0; yy < g_fb.height; yy++) {
            copy64((u64 *)(g_backup + (u64)yy * g_fb.width), (const u64 *)fb_row((int)yy), (u64)g_fb.width * 4);
        }
    }
    fb_clip_set(sx, sy, sx1, sy1);
}

void fb_restore(void) {
    if (!g_backup) return;
    if (g_backup_w != g_fb.width || g_backup_h != g_fb.height) return;
    int sx = clip_x0(), sy = clip_y0(), sx1 = clip_x1(), sy1 = clip_y1();
    fb_clip_reset();
    if (g_fb.pitch == g_fb.width * 4) {
        copy64((u64 *)g_fb.addr, (const u64 *)g_backup, (u64)g_fb.width * g_fb.height * 4);
    } else {
        for (u32 yy = 0; yy < g_fb.height; yy++) {
            memcpy(fb_row((int)yy), g_backup + (u64)yy * g_fb.width, g_fb.width * 4);
        }
    }
    fb_clip_set(sx, sy, sx1, sy1);
}
