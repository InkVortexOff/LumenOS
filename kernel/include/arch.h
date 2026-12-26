#ifndef LUMEN_ARCH_H
#define LUMEN_ARCH_H

#include "types.h"

typedef struct {
    u64 r15, r14, r13, r12, r11, r10, r9, r8;
    u64 rbp, rdi, rsi, rdx, rcx, rbx, rax;
    u64 vector, errcode;
    u64 rip, cs, rflags, rsp, ss;
} Regs;

void gdt_init(void);
void idt_init(void);
void pic_init(void);
void pic_eoi(int irq);
void pic_mask_irq(int irq);
void pic_unmask_irq(int irq);

void pit_init(u32 hz);
void pit_register_irq(void);
u64 pit_ticks(void);
u64 pit_ms(void);
void pit_sleep_ms(u64 ms);
void irq_register(int irq, void (*fn)(void));
void rtc_read_parts(int *year, int *month, int *day, int *hour, int *min, int *sec, int *wday);

void rtc_read(u8 *sec, u8 *min, u8 *hour, u8 *day, u8 *month, u16 *year, u8 *weekday);
u64 rtc_unix_time(void);

void serial_init(void);
void serial_putc(char c);
void serial_write(const char *s);

void *kmalloc(u64 size);
void *kcalloc(u64 n, u64 size);
void *krealloc(void *ptr, u64 size);
void kfree(void *ptr);
u64 kmalloc_used(void);
u64 kmalloc_total(void);

void *arena_alloc(u64 size);
void arena_reset(void);
void arena_swap_frame(void);
u64 arena_used(void);

void heap_init(void);

void klog(const char *fmt, ...);
void kpanic(const char *fmt, ...);

#endif
