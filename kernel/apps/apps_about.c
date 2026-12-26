#include "shell.h"
#include "arch.h"
#include "lib.h"
#include "fb.h"
#include "inkfs.h"
#include "bootinfo.h"

extern const char *g_tpl_about;

static void cpu_brand(char *out, int n) {
    u32 regs[4];
    char tmp[52];
    for (int i = 0; i < 3; i++) {
        __asm__ volatile("cpuid"
                         : "=a"(regs[0]), "=b"(regs[1]), "=c"(regs[2]), "=d"(regs[3])
                         : "a"(0x80000002u + (u32)i));
        memcpy(tmp + i * 16, &regs[0], 4);
        memcpy(tmp + i * 16 + 4, &regs[1], 4);
        memcpy(tmp + i * 16 + 8, &regs[2], 4);
        memcpy(tmp + i * 16 + 12, &regs[3], 4);
    }
    tmp[48] = 0;
    int s = 0;
    while (tmp[s] == ' ') s++;
    int e = (int)strlen(tmp + s);
    while (e > 0 && tmp[s + e - 1] == ' ') e--;
    int c = e < n - 1 ? e : n - 1;
    memcpy(out, tmp + s, (size_t)c);
    out[c] = 0;
}

void app_about_view(Buf *b, int w, int h) {
    (void)w;
    (void)h;
    char cpu[64];
    cpu_brand(cpu, sizeof(cpu));

    char res[32];
    ksnprintf(res, sizeof(res), "%ux%u · 32 бит", g_fb.width, g_fb.height);

    char ram[32];
    u64 rmb = g_boot.total_ram / (1024 * 1024);
    ksnprintf(ram, sizeof(ram), "%llu МБ", (unsigned long long)(rmb ? rmb : 0));

    u64 ms = pit_ms() - g_shell.boot_ms;
    char up[48];
    if (ms >= 3600000) ksnprintf(up, sizeof(up), "%llu ч %llu мин", (unsigned long long)(ms / 3600000), (unsigned long long)((ms / 60000) % 60));
    else if (ms >= 60000) ksnprintf(up, sizeof(up), "%llu мин %llu с", (unsigned long long)(ms / 60000), (unsigned long long)((ms / 1000) % 60));
    else ksnprintf(up, sizeof(up), "%llu с", (unsigned long long)(ms / 1000));

    char fs[64], freeb[32], inodes[32];
    ksnprintf(fs, sizeof(fs), "%llu КБ", (unsigned long long)(inkfs_total_bytes() / 1024));
    ksnprintf(freeb, sizeof(freeb), "%llu КБ", (unsigned long long)(inkfs_free_bytes() / 1024));
    ksnprintf(inodes, sizeof(inodes), "%u / %u", inkfs_inodes_used(), inkfs_inode_count());

    char heap[64];
    ksnprintf(heap, sizeof(heap), "%llu КБ", (unsigned long long)(kmalloc_used() / 1024));

    char time_buf[16], date_buf[48];
    shell_format_clock(time_buf, sizeof(time_buf), date_buf, sizeof(date_buf));
    char now[80];
    ksnprintf(now, sizeof(now), "%s, %s", date_buf, time_buf);

    TplVar vars[] = {
        {"cpu", cpu},
        {"res", res},
        {"ram", ram},
        {"uptime", up},
        {"fstotal", fs},
        {"fsfree", freeb},
        {"inodes", inodes},
        {"heap", heap},
        {"now", now},
    };
    Buf page;
    buf_init(&page, 24 * 1024);
    tpl_render(&page, g_tpl_about, vars, (int)ARRAY_LEN(vars));
    buf_add(b, buf_cstr(&page));
}

extern void files_on_open(int app, const char *arg);
extern void editor_on_open(int app, const char *arg);
extern void term_on_open(int app, const char *arg);

void app_on_open(int app, const char *arg) {
    switch (app) {
    case APP_FILES: files_on_open(app, arg); break;
    case APP_EDITOR: editor_on_open(app, arg); break;
    case APP_TERMINAL: term_on_open(app, arg); break;
    default: break;
    }
}

void app_action(int app, const char *sub, const char *arg) {
    switch (app) {
    case APP_FILES: app_files_action(sub, arg); break;
    case APP_EDITOR: app_editor_action(sub, arg); break;
    case APP_TERMINAL: app_term_action(sub, arg); break;
    default: break;
    }
}

void app_key(int app, const KeyEvent *ev) {
    switch (app) {
    case APP_FILES: app_files_key(ev); break;
    case APP_EDITOR: app_editor_key(ev); break;
    case APP_TERMINAL: app_term_key(ev); break;
    default: break;
    }
}
