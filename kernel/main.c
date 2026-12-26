#include "types.h"
#include "arch.h"
#include "lib.h"
#include "io.h"
#include "fb.h"
#include "bootinfo.h"
#include "inkfs.h"
#include "input.h"
#include "dom.h"
#include "shell.h"

void kmain(u32 magic, u32 info_addr) {
    serial_init();
    klog("\n[boot] Lumen OS kernel starting...\n");

    heap_init();
    bootinfo_parse(magic, info_addr);

    klog("[boot] initrd: %p (%u bytes)\n", (void *)g_boot.mod_start, g_boot.mod_size);
    klog("[boot] framebuffer: %p %ux%u bpp=%u\n", (void *)g_boot.fb_addr,
         g_boot.fb_width, g_boot.fb_height, g_boot.fb_bpp);

    idt_init();
    pic_init();
    pit_init(100);
    pit_register_irq();
    pic_unmask_irq(0);
    if (g_boot.has_fb)
        fb_init(g_boot.fb_addr, g_boot.fb_pitch, g_boot.fb_width, g_boot.fb_height, g_boot.fb_bpp);
    keyboard_init();
    mouse_init();
    sti();

    if (g_boot.has_module)
        inkfs_init((void *)g_boot.mod_start, g_boot.mod_size);
    if (!inkfs_mounted())
        kpanic("InkFS not mounted - cannot load HTML/CSS interface");

    klog("[boot] starting shell\n");
    shell_main();
}
