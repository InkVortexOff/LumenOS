#include "input.h"
#include "arch.h"
#include "io.h"
#include "lib.h"
#include "fb.h"

static volatile int mx = (int)(1280 / 2), my = (int)(800 / 2);
static volatile u8 buttons = 0;
static volatile int mouse_dirty = 0;

#define MOUSE_Q 32
static MouseEvent g_evq[MOUSE_Q];
static volatile int g_ev_head = 0, g_ev_tail = 0;

static void push_event(u8 b, int x, int y) {
    int next = (g_ev_head + 1) % MOUSE_Q;
    if (next == g_ev_tail) g_ev_tail = (g_ev_tail + 1) % MOUSE_Q;
    g_evq[g_ev_head].buttons = b;
    g_evq[g_ev_head].x = x;
    g_evq[g_ev_head].y = y;
    g_ev_head = next;
}

int mouse_event_pop(MouseEvent *ev) {
    if (g_ev_tail == g_ev_head) return 0;
    *ev = g_evq[g_ev_tail];
    g_ev_tail = (g_ev_tail + 1) % MOUSE_Q;
    return 1;
}

static int wait_write(void) {
    for (int i = 0; i < 200000; i++) {
        if (!(inb(0x64) & 2)) return 1;
    }
    return 0;
}

static int wait_read(void) {
    for (int i = 0; i < 200000; i++) {
        if (inb(0x64) & 1) return 1;
    }
    return 0;
}

static void mouse_write(u8 v) {
    wait_write();
    outb(0x64, 0xD4);
    wait_write();
    outb(0x60, v);
}

static u8 mouse_read(void) {
    wait_read();
    return inb(0x60);
}

static void mouse_irq(void) {
    static u8 packet[3];
    static int idx = 0;
    u8 status = inb(0x64);
    if (!(status & 0x20)) return;
    u8 data = inb(0x60);
    if (idx == 0 && !(data & 0x08)) return;
    packet[idx++] = data;
    if (idx < 3) return;
    idx = 0;

    int dx = (int)(i8)packet[1];
    int dy = (int)(i8)packet[2];
    if (packet[0] & 0xC0) { dx = 0; dy = 0; }
    mx += dx;
    my -= dy;
    if (mx < 0) mx = 0;
    if (my < 0) my = 0;
    if (mx >= (int)g_fb.width) mx = (int)g_fb.width - 1;
    if (my >= (int)g_fb.height) my = (int)g_fb.height - 1;
    u8 nb = packet[0] & 0x07;
    if (nb != buttons) push_event(nb, mx, my);
    buttons = nb;
    mouse_dirty = 1;
}

void mouse_init(void) {
    mx = (int)g_fb.width / 2;
    my = (int)g_fb.height / 2;
    while (inb(0x64) & 1) inb(0x60);

    wait_write();
    outb(0x64, 0xA8);

    wait_write();
    outb(0x64, 0x20);
    wait_read();
    u8 status = inb(0x60);
    status |= 0x02;
    status &= (u8)~0x20;
    wait_write();
    outb(0x64, 0x60);
    wait_write();
    outb(0x60, status);

    mouse_write(0xF6);
    mouse_read();
    mouse_write(0xF4);
    mouse_read();

    irq_register(12, mouse_irq);
    pic_unmask_irq(2);
    pic_unmask_irq(12);
    mouse_dirty = 0;
}

void mouse_poll(MouseState *st) {
    st->x = mx;
    st->y = my;
    st->buttons = buttons;
    st->dx = 0;
    st->dy = 0;
    if (mouse_dirty) {
        mouse_dirty = 0;
    }
}
