#ifndef LUMEN_CURSOR_H
#define LUMEN_CURSOR_H

#include "types.h"

enum { CURSOR_ARROW = 0, CURSOR_HAND = 1, CURSOR_IBEAM = 2, CURSOR_COUNT = 3 };

typedef struct {
    const char *name;
    u16 w, h;
    i16 hot_x, hot_y;
    const u32 *px;
} CursorShape;

extern const CursorShape g_cursors[CURSOR_COUNT];

void cursor_init(void);
void cursor_erase(void);
void cursor_draw(int type, int x, int y);
void cursor_update(int type, int x, int y);
void cursor_forget(void);

#endif
