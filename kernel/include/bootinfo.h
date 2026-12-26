#ifndef LUMEN_BOOTINFO_H
#define LUMEN_BOOTINFO_H

#include "types.h"

typedef struct {
    u64 mod_start;
    u64 mod_end;
    u32 mod_size;
    int has_module;
    u64 fb_addr;
    u32 fb_pitch;
    u32 fb_width;
    u32 fb_height;
    u32 fb_bpp;
    int has_fb;
    u64 mem_lower;
    u64 mem_upper;
    u64 total_ram;
    const char *cmdline;
    int acpi_rsdp;
} BootInfo;

extern BootInfo g_boot;

void bootinfo_parse(u32 magic, u32 info_addr);

#endif
