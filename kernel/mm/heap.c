#include "arch.h"
#include "lib.h"

#define BLOCK_MAGIC 0x4C554D42

typedef struct Block {
    u64 size;
    u32 magic;
    u32 used;
    struct Block *next;
    struct Block *prev;
} Block;

static Block *g_head = NULL;
static u64 g_total = 0;
static u64 g_used = 0;

static u8 heap_area[160 * 1024 * 1024] __attribute__((aligned(16)));

void heap_init(void) {
    g_head = (Block *)heap_area;
    g_head->size = sizeof(heap_area) - sizeof(Block);
    g_head->magic = BLOCK_MAGIC;
    g_head->used = 0;
    g_head->next = NULL;
    g_head->prev = NULL;
    g_total = g_head->size;
    g_used = 0;
}

void *kmalloc(u64 size) {
    if (!g_head) heap_init();
    size = ALIGN_UP(size < 16 ? 16 : size, 16);
    Block *b = g_head;
    while (b) {
        if (!b->used && b->size >= size) break;
        b = b->next;
    }
    if (!b) {
        klog("[heap] out of memory (%llu bytes requested)\n", (unsigned long long)size);
        return NULL;
    }
    if (b->size >= size + sizeof(Block) + 32) {
        Block *nb = (Block *)((u8 *)(b + 1) + size);
        nb->size = b->size - size - sizeof(Block);
        nb->magic = BLOCK_MAGIC;
        nb->used = 0;
        nb->next = b->next;
        nb->prev = b;
        if (b->next) b->next->prev = nb;
        b->next = nb;
        b->size = size;
    }
    b->used = 1;
    g_used += b->size;
    return (void *)(b + 1);
}

void *kcalloc(u64 n, u64 size) {
    u64 total = n * size;
    void *p = kmalloc(total);
    if (p) memset(p, 0, total);
    return p;
}

void kfree(void *ptr) {
    if (!ptr) return;
    Block *b = ((Block *)ptr) - 1;
    if (b->magic != BLOCK_MAGIC) {
        klog("[heap] kfree: bad pointer %p\n", ptr);
        return;
    }
    b->used = 0;
    g_used -= b->size;
    if (b->next && !b->next->used) {
        Block *n = b->next;
        b->size += sizeof(Block) + n->size;
        b->next = n->next;
        if (n->next) n->next->prev = b;
    }
    if (b->prev && !b->prev->used) {
        Block *p = b->prev;
        p->size += sizeof(Block) + b->size;
        p->next = b->next;
        if (b->next) b->next->prev = p;
    }
}

void *krealloc(void *ptr, u64 size) {
    if (!ptr) return kmalloc(size);
    Block *b = ((Block *)ptr) - 1;
    if (b->magic != BLOCK_MAGIC) return NULL;
    if (b->size >= size) return ptr;
    void *np = kmalloc(size);
    if (!np) return NULL;
    memcpy(np, ptr, b->size);
    kfree(ptr);
    return np;
}

u64 kmalloc_used(void) { return g_used; }
u64 kmalloc_total(void) { return g_total; }

static u8 frame_arena[24 * 1024 * 1024] __attribute__((aligned(16)));
static u64 arena_pos = 0;

void *arena_alloc(u64 size) {
    size = ALIGN_UP(size < 8 ? 8 : size, 8);
    if (arena_pos + size > sizeof(frame_arena)) {
        klog("[arena] full: need %llu, have %llu\n", (unsigned long long)size,
             (unsigned long long)(sizeof(frame_arena) - arena_pos));
        return NULL;
    }
    void *p = frame_arena + arena_pos;
    arena_pos += size;
    memset(p, 0, size);
    return p;
}

void arena_reset(void) { arena_pos = 0; }
u64 arena_used(void) { return arena_pos; }
