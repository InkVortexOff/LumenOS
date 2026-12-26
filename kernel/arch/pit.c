#include "arch.h"
#include "io.h"

#define PIT_FREQ 1193182
#define PIT_HZ 100

static volatile u64 g_ticks = 0;

static void pit_irq(void) {
    g_ticks++;
}

void pit_init(u32 hz) {
    u32 divisor = PIT_FREQ / hz;
    outb(0x43, 0x36);
    outb(0x40, (u8)(divisor & 0xFF));
    outb(0x40, (u8)((divisor >> 8) & 0xFF));
}

u64 pit_ticks(void) { return g_ticks; }

u64 pit_ms(void) { return g_ticks * (1000 / PIT_HZ); }

void pit_sleep_ms(u64 ms) {
    u64 target = g_ticks + ms / (1000 / PIT_HZ);
    while (g_ticks < target) hlt();
}

void pit_register_irq(void) {
    extern void irq_register(int irq, void (*fn)(void));
    irq_register(0, pit_irq);
}
