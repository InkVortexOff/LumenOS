#include "cursor.h"
#include "fb.h"
#include "arch.h"
#include "lib.h"

#define CUR_MAX_W 32
#define CUR_MAX_H 32

static u32 g_bg[CUR_MAX_H][CUR_MAX_W];
static int g_drawn = 0;
static int g_dx, g_dy, g_dw, g_dh;
static int g_cur_type = -1;
static int g_cur_x = -1, g_cur_y = -1;

void cursor_init(void) {
    g_drawn = 0;
    g_cur_type = -1;
}

void cursor_forget(void) {
    g_drawn = 0;
    g_cur_type = -1;
}

void cursor_erase(void) {
    if (!g_drawn) return;
    for (int row = 0; row < g_dh; row++) {
        for (int col = 0; col < g_dw; col++) {
            int px = g_dx + col, py = g_dy + row;
            fb_vram_put(px, py, g_bg[row][col]);
        }
    }
    g_drawn = 0;
}

void cursor_draw(int type, int x, int y) {
    if (type < 0 || type >= CURSOR_COUNT) type = CURSOR_ARROW;
    const CursorShape *s = &g_cursors[type];
    int ox = x - s->hot_x;
    int oy = y - s->hot_y;
    int w = s->w, h = s->h;
    if (w > CUR_MAX_W) w = CUR_MAX_W;
    if (h > CUR_MAX_H) h = CUR_MAX_H;
    for (int row = 0; row < h; row++) {
        for (int col = 0; col < w; col++) {
            g_bg[row][col] = fb_vram_get(ox + col, oy + row);
        }
    }
    g_dx = ox; g_dy = oy; g_dw = w; g_dh = h;
    g_drawn = 1;
    g_cur_type = type;
    g_cur_x = x;
    g_cur_y = y;
    for (int row = 0; row < h; row++) {
        for (int col = 0; col < w; col++) {
            u32 v = s->px[row * s->w + col];
            u8 a = (u8)(v >> 24);
            if (!a) continue;
            fb_vram_blend(ox + col, oy + row, v & 0xFFFFFF, a);
        }
    }
}

void cursor_update(int type, int x, int y) {
    if (g_drawn && g_cur_type == type && g_cur_x == x && g_cur_y == y) return;
    if (g_drawn) cursor_erase();
    cursor_draw(type, x, y);
}
