#include "font.h"

const FontGlyph *font_glyph(const FontFace *f, u32 cp) {
    int lo = 0, hi = (int)f->count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        u32 c = f->glyphs[mid].cp;
        if (c == cp) return &f->glyphs[mid];
        if (c < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return NULL;
}

int font_face_index(int family, int size_px, int bold) {
    int best = -1;
    int best_diff = 1000;
    for (int i = 0; i < g_font_count; i++) {
        const FontFace *f = &g_fonts[i];
        if (f->family != family) continue;
        int diff = f->px > size_px ? f->px - size_px : size_px - f->px;
        if (f->bold != (bold ? 1 : 0)) diff += 100;
        if (diff < best_diff) {
            best_diff = diff;
            best = i;
        }
    }
    return best;
}

const FontFace *font_face(int family, int size_px, int bold) {
    int idx = font_face_index(family, size_px, bold);
    if (idx < 0) return &g_fonts[0];
    return &g_fonts[idx];
}
