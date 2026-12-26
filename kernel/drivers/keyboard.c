#include "input.h"
#include "arch.h"
#include "io.h"
#include "lib.h"

static volatile u8 shift_l = 0, shift_r = 0, ctrl = 0, caps = 0, ext = 0;
static volatile int layout = 0;

#define QSIZE 128
static KeyEvent q[QSIZE];
static volatile int q_head = 0, q_tail = 0;

void kbd_toggle_layout(void) { layout ^= 1; }
int kbd_layout(void) { return layout; }

void input_push_key(KeyEvent ev) {
    int next = (q_head + 1) % QSIZE;
    if (next == q_tail) return;
    q[q_head] = ev;
    q_head = next;
}

int input_key_pop(KeyEvent *out) {
    if (q_tail == q_head) return 0;
    *out = q[q_tail];
    q_tail = (q_tail + 1) % QSIZE;
    return 1;
}

static const char en_map[128] = {
    0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b', '\t',
    'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n', 0,
    'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0,
    '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0, '*', 0, ' '
};

static const char en_shift[128] = {
    0, 27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b', '\t',
    'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n', 0,
    'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0,
    '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0, '*', 0, ' '
};

static const u16 ru_map[128] = {
    0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b', '\t',
    0x439, 0x446, 0x443, 0x43A, 0x435, 0x43D, 0x433, 0x448, 0x449, 0x437, 0x445, 0x44A, '\n', 0,
    0x444, 0x44B, 0x432, 0x430, 0x43F, 0x440, 0x43E, 0x43B, 0x434, 0x436, 0x44D, 0x451, 0,
    '\\', 0x44F, 0x447, 0x441, 0x43C, 0x438, 0x442, 0x44C, 0x431, 0x44E, '.', 0, '*', 0, ' '
};

static const u16 ru_shift[128] = {
    0, 27, '!', '"', 0x2116, ';', '%', ':', '?', '*', '(', ')', '_', '+', '\b', '\t',
    0x419, 0x426, 0x423, 0x41A, 0x415, 0x41D, 0x413, 0x428, 0x429, 0x417, 0x425, 0x42A, '\n', 0,
    0x424, 0x42B, 0x412, 0x410, 0x41F, 0x420, 0x41E, 0x41B, 0x414, 0x416, 0x42D, 0x401, 0,
    '|', 0x42F, 0x427, 0x421, 0x41C, 0x418, 0x422, 0x42C, 0x411, 0x42E, ',', 0, '*', 0, ' '
};

static void emit_cp(u32 cp) {
    KeyEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = KEY_CHAR;
    ev.cp = cp;
    ev.ctrl = ctrl;
    ev.shift = shift_l | shift_r;
    input_push_key(ev);
}

static void emit_key(u8 kind) {
    KeyEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = kind;
    ev.ctrl = ctrl;
    ev.shift = shift_l | shift_r;
    input_push_key(ev);
}

static u32 translate(u8 sc) {
    int sh = shift_l | shift_r;
    if (layout == 0 || ctrl) {
        char c = sh ? en_shift[sc] : en_map[sc];
        if (caps && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) {
            c = sh ? (char)(c + 32) : (char)(c - 32);
        }
        return (u32)(u8)c;
    }
    u32 cp = sh ? ru_shift[sc] : ru_map[sc];
    if (caps && cp >= 0x430 && cp <= 0x44F) cp -= 0x20;
    else if (caps && cp >= 0x410 && cp <= 0x42F) cp += 0x20;
    return cp;
}

static void kbd_irq(void) {
    u8 sc = inb(0x60);
    if (sc == 0xE0) { ext = 1; return; }
    int is_ext = ext;
    ext = 0;

    if (sc & 0x80) {
        u8 b = sc & 0x7F;
        if (b == 0x2A) shift_l = 0;
        else if (b == 0x36) shift_r = 0;
        else if (b == 0x1D) ctrl = 0;
        return;
    }

    if (sc == 0x2A) {
        if (ctrl) { kbd_toggle_layout(); emit_key(KEY_LAYOUT); }
        shift_l = 1;
        return;
    }
    if (sc == 0x36) {
        if (ctrl) { kbd_toggle_layout(); emit_key(KEY_LAYOUT); }
        shift_r = 1;
        return;
    }
    if (sc == 0x3A) { caps ^= 1; return; }
    if (sc == 0x1D) { ctrl = 1; return; }

    if (is_ext) {
        switch (sc) {
        case 0x48: emit_key(KEY_UP); break;
        case 0x50: emit_key(KEY_DOWN); break;
        case 0x4B: emit_key(KEY_LEFT); break;
        case 0x4D: emit_key(KEY_RIGHT); break;
        case 0x47: emit_key(KEY_HOME); break;
        case 0x4F: emit_key(KEY_END); break;
        case 0x53: emit_key(KEY_DELETE); break;
        case 0x49: emit_key(KEY_PGUP); break;
        case 0x51: emit_key(KEY_PGDN); break;
        case 0x1C: emit_key(KEY_ENTER); break;
        case 0x35: emit_cp('/'); break;
        }
        return;
    }

    switch (sc) {
    case 0x0E: emit_key(KEY_BACKSPACE); return;
    case 0x0F: emit_key(KEY_TAB); return;
    case 0x1C: emit_key(KEY_ENTER); return;
    case 0x01: emit_key(KEY_ESC); return;
    case 0x58: emit_key(KEY_FREEZE); return;
    }

    u32 cp = translate(sc);
    if (cp >= 32) emit_cp(cp);
}

void keyboard_init(void) {
    while (inb(0x64) & 1) inb(0x60);
    irq_register(1, kbd_irq);
    pic_unmask_irq(1);
}
