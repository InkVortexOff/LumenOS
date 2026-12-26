#include "bootinfo.h"
#include "arch.h"
#include "lib.h"

BootInfo g_boot;

typedef struct __attribute__((packed)) {
    u32 type;
    u32 size;
} MbTag;

void bootinfo_parse(u32 magic, u32 info_addr) {
    memset(&g_boot, 0, sizeof(g_boot));
    if (magic != 0x36D76289) {
        kpanic("bad multiboot2 magic: %x", magic);
    }
    u8 *info = (u8 *)(u64)info_addr;
    u32 total = *(u32 *)info;
    u8 *p = info + 8;
    u8 *end = info + total;
    while (p < end) {
        MbTag *t = (MbTag *)p;
        if (t->type == 0) break;
        if (t->type == 3) {
            u32 *m = (u32 *)(p + 8);
            g_boot.mod_start = m[0];
            g_boot.mod_end = m[1];
            g_boot.mod_size = m[1] - m[0];
            g_boot.has_module = 1;
            g_boot.cmdline = (const char *)(p + 16);
        } else if (t->type == 8) {
            u8 *f = p + 8;
            g_boot.fb_addr = *(u64 *)(f + 0);
            g_boot.fb_pitch = *(u32 *)(f + 8);
            g_boot.fb_width = *(u32 *)(f + 12);
            g_boot.fb_height = *(u32 *)(f + 16);
            g_boot.fb_bpp = *(u8 *)(f + 20);
            g_boot.has_fb = 1;
        } else if (t->type == 6) {
            u32 esize = *(u32 *)(p + 8);
            if (esize < 24) esize = 24;
            u8 *e = p + 16;
            u8 *eend = p + t->size;
            while (e + esize <= eend) {
                u64 base = *(u64 *)(e + 0);
                u64 len = *(u64 *)(e + 8);
                u32 type = *(u32 *)(e + 16);
                if (type == 1) g_boot.total_ram += len;
                if (type == 1 && base == 0x100000) g_boot.mem_upper = len;
                e += esize;
            }
        } else if (t->type == 14 || t->type == 15) {
            g_boot.acpi_rsdp = 1;
        }
        p += (t->size + 7) & ~7u;
    }
}
