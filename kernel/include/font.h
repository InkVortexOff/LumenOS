#ifndef LUMEN_FONT_H
#define LUMEN_FONT_H

#include "types.h"

typedef struct {
    u32 cp;
    u16 w, h;
    i16 bx, top;
    u16 adv;
    u32 off;
} FontGlyph;

typedef struct {
    const char *name;
    i16 family;
    i16 bold;
    i16 px;
    i16 ascent;
    i16 descent;
    i16 line_height;
    u16 count;
    const FontGlyph *glyphs;
    const u8 *bits;
} FontFace;

extern const FontFace g_fonts[];
extern const int g_font_count;

int font_face_index(int family, int size_px, int bold);
const FontFace *font_face(int family, int size_px, int bold);
const FontGlyph *font_glyph(const FontFace *f, u32 cp);

#endif
