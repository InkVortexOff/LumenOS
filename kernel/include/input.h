#ifndef LUMEN_INPUT_H
#define LUMEN_INPUT_H

#include "types.h"

enum {
    KEY_NONE = 0,
    KEY_CHAR,
    KEY_BACKSPACE,
    KEY_ENTER,
    KEY_TAB,
    KEY_ESC,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_UP,
    KEY_DOWN,
    KEY_HOME,
    KEY_END,
    KEY_DELETE,
    KEY_PGUP,
    KEY_PGDN,
    KEY_LAYOUT,
    KEY_FREEZE,
};

typedef struct {
    u8 kind;
    u32 cp;
    u8 ctrl;
    u8 shift;
} KeyEvent;

void keyboard_init(void);
void kbd_toggle_layout(void);
int kbd_layout(void);
int input_key_pop(KeyEvent *out);
void input_push_key(KeyEvent ev);

typedef struct {
    int x, y;
    int dx, dy;
    u8 buttons;
} MouseState;

typedef struct {
    u8 buttons;
    int x, y;
} MouseEvent;

void mouse_init(void);
void mouse_poll(MouseState *st);
int mouse_event_pop(MouseEvent *ev);

#endif
