#include "arch.h"
#include "io.h"

void gdt_init(void) {}

static u64 idt[512] __attribute__((aligned(16)));
static u8 idt_ready = 0;

extern u64 isr_stub_table[49];

void idt_set_gate(int n, u64 handler) {
    idt[n * 2 + 0] = (handler & 0xFFFF) | ((u64)0x08 << 16) | ((u64)0x8E << 40) |
                     (((handler >> 16) & 0xFFFF) << 48);
    idt[n * 2 + 1] = (handler >> 32) & 0xFFFFFFFF;
}

void idt_init(void) {
    for (int i = 0; i < 48; i++)
        idt_set_gate(i, isr_stub_table[i]);
    idt_set_gate(255, isr_stub_table[48]);

    static struct __attribute__((packed)) {
        u16 limit;
        u64 base;
    } idtr;
    idtr.limit = sizeof(idt) - 1;
    idtr.base = (u64)idt;
    __asm__ volatile("lidt %0" : : "m"(idtr));
    idt_ready = 1;
}

void pic_init(void) {
    outb(0x20, 0x11);
    io_wait();
    outb(0xA0, 0x11);
    io_wait();
    outb(0x21, 0x20);
    io_wait();
    outb(0xA1, 0x28);
    io_wait();
    outb(0x21, 0x04);
    io_wait();
    outb(0xA1, 0x02);
    io_wait();
    outb(0x21, 0x01);
    io_wait();
    outb(0xA1, 0x01);
    io_wait();
    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);
}

void pic_eoi(int irq) {
    if (irq >= 8)
        outb(0xA0, 0x20);
    outb(0x20, 0x20);
}

void pic_mask_irq(int irq) {
    u16 port = (irq < 8) ? 0x21 : 0xA1;
    u8 bit = (irq < 8) ? (1 << irq) : (1 << (irq - 8));
    outb(port, inb(port) | bit);
}

void pic_unmask_irq(int irq) {
    u16 port = (irq < 8) ? 0x21 : 0xA1;
    u8 bit = (irq < 8) ? (1 << irq) : (1 << (irq - 8));
    outb(port, inb(port) & ~bit);
}

static const char *exc_names[32] = {
    "Divide Error", "Debug", "NMI", "Breakpoint", "Overflow", "Bound Range",
    "Invalid Opcode", "Device Not Available", "Double Fault", "Coprocessor Segment",
    "Invalid TSS", "Segment Not Present", "Stack Fault", "General Protection",
    "Page Fault", "Reserved", "x87 FPU", "Alignment Check", "Machine Check",
    "SIMD FP", "Virtualization", "Control Protection", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved", "Hypervisor Injection",
    "VMM Communication", "Security", "Reserved"
};

typedef void (*irq_fn)(void);
static irq_fn irq_handlers[16];

void irq_register(int irq, irq_fn fn) {
    irq_handlers[irq] = fn;
}

void isr_handler(Regs *r) {
    if (!idt_ready) return;
    if (r->vector < 32) {
        kpanic("EXCEPTION %llu: %s  rip=%p err=%x cr2=%p\n",
               (unsigned long long)r->vector,
               r->vector < 32 ? exc_names[r->vector] : "?",
               (void *)r->rip, (unsigned)r->errcode,
               (void *)({ u64 v; __asm__ volatile("mov %%cr2, %0" : "=r"(v)); v; }));
    }
    if (r->vector >= 32 && r->vector < 256) {
        int irq = (int)r->vector - 32;
        if (irq >= 0 && irq < 16) {
            if (irq == 7 || irq == 15) {
                u8 isr = (irq == 7) ? inb(0x20) : inb(0xA0);
                if (!(isr & 0x80)) {
                    if (irq == 15) outb(0x20, 0x20);
                    return;
                }
            }
            if (irq_handlers[irq]) irq_handlers[irq]();
            pic_eoi(irq);
        }
    }
}
