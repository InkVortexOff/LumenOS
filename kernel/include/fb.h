#ifndef LUMEN_FB_H
#define LUMEN_FB_H

#include "types.h"

typedef struct {
    u64 addr;
    u32 pitch;
    u32 width;
    u32 height;
    u32 bpp;
    int ready;
} FbInfo;

extern FbInfo g_fb;

int fb_init(u64 addr, u32 pitch, u32 width, u32 height, u32 bpp);
void fb_flip(void);
u32 fb_vram_get(int x, int y);
void fb_vram_put(int x, int y, u32 c);
void fb_vram_blend(int x, int y, u32 c, u8 a);
void fb_pixel(int x, int y, u32 c);
u32 fb_get(int x, int y);
void fb_blend(int x, int y, u32 c, u8 a);
void fb_fill(int x, int y, int w, int h, u32 c);
void fb_blend_rect(int x, int y, int w, int h, u32 c, u8 a);
void fb_gradient_v(int x, int y, int w, int h, u32 top, u32 bottom);
void fb_gradient_h(int x, int y, int w, int h, u32 left, u32 right);
void fb_round_rect(int x, int y, int w, int h, int r, u32 c);
void fb_round_rect_alpha(int x, int y, int w, int h, int r, u32 c, u8 a);
void fb_round_gradient(int x, int y, int w, int h, int r, u32 top, u32 bottom);
void fb_round_border(int x, int y, int w, int h, int r, int bw, u32 c);
void fb_round_border_alpha(int x, int y, int w, int h, int r, int bw, u32 c, u8 a);
void fb_shadow(int x, int y, int w, int h, int r, int blur, u32 c, u8 alpha);
void fb_shadow_prepare(int w, int h, int r, int blur);
void fb_shadow_ex(int x, int y, int w, int h, int r, int blur, u32 c, u8 alpha, int skip_x, int skip_y, int skip_w, int skip_h);
int fb_shadow_core_inset(int blur);
void fb_round_gradient_dir(int x, int y, int w, int h, int r, u32 c1, u32 c2, int dir);
void fb_blit(int x, int y, int w, int h, const u32 *src, int src_pitch_px);
void fb_backup(void);
void fb_restore(void);
void fb_clip_set(int x0, int y0, int x1, int y1);
void fb_clip_reset(void);
int round_cover4(int px, int py, int x, int y, int w, int h, int r);

static inline u32 rgb(u32 r, u32 g, u32 b) { return (r << 16) | (g << 8) | b; }
static inline u32 rgba(u32 r, u32 g, u32 b, u32 a) { return ((a & 0xFF) << 24) | ((r & 0xFF) << 16) | ((g & 0xFF) << 8) | (b & 0xFF); }
static inline u32 color_r(u32 c) { return (c >> 16) & 0xFF; }
static inline u32 color_g(u32 c) { return (c >> 8) & 0xFF; }
static inline u32 color_b(u32 c) { return c & 0xFF; }
static inline u32 color_a(u32 c) { return (c >> 24) & 0xFF; }
static inline u32 color_lerp(u32 a, u32 b, int t, int max) {
    if (max <= 0) return a;
    u32 r = color_r(a) + (int)(color_r(b) - color_r(a)) * t / max;
    u32 g = color_g(a) + (int)(color_g(b) - color_g(a)) * t / max;
    u32 bl = color_b(a) + (int)(color_b(b) - color_b(a)) * t / max;
    return (r << 16) | (g << 8) | bl;
}

#endif
