#include "inkfs.h"
#include "arch.h"
#include "lib.h"
#include "fb.h"

#define INK_BLOCK 1024
#define INK_DIRECT 24
#define INK_INODE_SIZE 128
#define INK_INODE_COUNT 1024
#define INK_ROOT 0

typedef struct __attribute__((packed)) {
    char magic[8];
    u32 version;
    u32 block_size;
    u32 total_blocks;
    u32 inode_count;
    u32 inode_table_block;
    u32 bitmap_block;
    u32 bitmap_blocks;
    u32 data_start;
    u32 root_inode;
    u32 mtime;
    u32 reserved;
    char label[32];
    u32 inode_size;
    u32 blocks_used;
} InkSuper;

static u8 *g_img = NULL;
static InkSuper g_sb;
static int g_ok = 0;

static u32 blocks_used_cache = 0;
static u32 inodes_used_cache = 0;

static InkInode *inode_ptr(u32 idx) {
    return (InkInode *)(g_img + (u64)g_sb.inode_table_block * INK_BLOCK + (u64)idx * INK_INODE_SIZE);
}

static int inode_valid(u32 idx) {
    return idx < g_sb.inode_count && inode_ptr(idx)->type != 0;
}

static int bitmap_get(u32 b) {
    u8 *bm = g_img + (u64)g_sb.bitmap_block * INK_BLOCK;
    return (bm[b / 8] >> (b % 8)) & 1;
}

static void bitmap_set(u32 b, int v) {
    u8 *bm = g_img + (u64)g_sb.bitmap_block * INK_BLOCK;
    if (v) bm[b / 8] |= (u8)(1 << (b % 8));
    else bm[b / 8] &= (u8)~(1 << (b % 8));
}

static u16 alloc_block(void) {
    for (u32 b = g_sb.data_start; b < g_sb.total_blocks; b++) {
        if (!bitmap_get(b)) {
            bitmap_set(b, 1);
            blocks_used_cache++;
            g_sb.blocks_used = blocks_used_cache;
            return (u16)b;
        }
    }
    return 0;
}

static void free_block(u32 b) {
    if (b < g_sb.data_start || b >= g_sb.total_blocks) return;
    if (!bitmap_get(b)) return;
    bitmap_set(b, 0);
    blocks_used_cache--;
    g_sb.blocks_used = blocks_used_cache;
}

static u16 file_block(InkInode *in, u32 i) {
    if (i < INK_DIRECT) return in->direct[i];
    if (!in->indirect) return 0;
    u16 *tbl = (u16 *)(g_img + (u64)in->indirect * INK_BLOCK);
    return tbl[i - INK_DIRECT];
}

static void set_file_block(InkInode *in, u32 i, u16 b) {
    if (i < INK_DIRECT) { in->direct[i] = b; return; }
    u16 *tbl = (u16 *)(g_img + (u64)in->indirect * INK_BLOCK);
    tbl[i - INK_DIRECT] = b;
}

static void inode_free_blocks(InkInode *in) {
    if (in->type != INKFS_FILE) return;
    for (u32 i = 0; i < INK_DIRECT; i++) {
        if (in->direct[i]) { free_block(in->direct[i]); in->direct[i] = 0; }
    }
    if (in->indirect) {
        u16 *tbl = (u16 *)(g_img + (u64)in->indirect * INK_BLOCK);
        for (int i = 0; i < 512; i++) {
            if (tbl[i]) free_block(tbl[i]);
        }
        free_block(in->indirect);
        in->indirect = 0;
    }
}

int inkfs_init(void *image, u32 image_size) {
    if (!image || image_size < INK_BLOCK) return INKFS_ERR_INVAL;
    g_img = (u8 *)image;
    memcpy(&g_sb, g_img, sizeof(g_sb));
    if (memcmp(g_sb.magic, "INKFS", 5) != 0) {
        klog("[inkfs] bad magic\n");
        return INKFS_ERR_INVAL;
    }
    if (g_sb.block_size != INK_BLOCK || g_sb.inode_count > INK_INODE_COUNT) {
        klog("[inkfs] unsupported geometry\n");
        return INKFS_ERR_INVAL;
    }
    if ((u64)g_sb.total_blocks * INK_BLOCK > image_size) {
        klog("[inkfs] image truncated: superblock says %u blocks, got %u bytes\n",
             g_sb.total_blocks, image_size);
        g_sb.total_blocks = image_size / INK_BLOCK;
    }
    blocks_used_cache = 0;
    for (u32 b = 0; b < g_sb.total_blocks; b++) if (bitmap_get(b)) blocks_used_cache++;
    inodes_used_cache = 0;
    for (u32 i = 0; i < g_sb.inode_count; i++) if (inode_ptr(i)->type) inodes_used_cache++;
    g_ok = 1;
    klog("[inkfs] mounted '%s': %u blocks (%u KB), %u/%u inodes used, free %u KB\n",
         g_sb.label, g_sb.total_blocks, g_sb.total_blocks,
         inodes_used_cache, g_sb.inode_count,
         (g_sb.total_blocks - blocks_used_cache) * (INK_BLOCK / 1024));
    return INKFS_OK;
}

int inkfs_mounted(void) { return g_ok; }
u64 inkfs_total_bytes(void) { return (u64)g_sb.total_blocks * INK_BLOCK; }
u64 inkfs_free_bytes(void) {
    u32 used = 0;
    for (u32 b = 0; b < g_sb.total_blocks; b++) if (bitmap_get(b)) used++;
    return (u64)(g_sb.total_blocks - used) * INK_BLOCK;
}
u32 inkfs_inodes_used(void) { return inodes_used_cache; }
u32 inkfs_inode_count(void) { return g_sb.inode_count; }

static u32 find_child(u32 dir, const char *name, u32 nlen) {
    for (u32 i = 0; i < g_sb.inode_count; i++) {
        InkInode *in = inode_ptr(i);
        if (in->type == 0 || i == INK_ROOT) continue;
        if (in->parent != dir) continue;
        if (strncmp(in->name, name, nlen) == 0 && in->name[nlen] == 0) return i;
    }
    return (u32)-1;
}

static i64 lookup(const char *path) {
    if (!g_ok || !path || path[0] != '/') return -1;
    u32 cur = g_sb.root_inode;
    const char *p = path;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != '/') p++;
        u32 len = (u32)(p - start);
        if (len == 1 && start[0] == '.') continue;
        if (len == 2 && start[0] == '.' && start[1] == '.') {
            InkInode *in = inode_ptr(cur);
            if (in->parent != 0xFFFF) cur = in->parent;
            continue;
        }
        if (len >= 60) return -1;
        u32 child = find_child(cur, start, len);
        if (child == (u32)-1) return -1;
        if (!inode_valid(cur)) return -1;
        cur = child;
    }
    return (i64)cur;
}

static u32 parent_of_path(const char *path, char *name_out) {
    const char *last = strrchr(path, '/');
    if (!last) return (u32)-1;
    size_t nlen = strlen(last + 1);
    if (nlen == 0 || nlen >= 60) return (u32)-1;
    strncpy(name_out, last + 1, 60);
    if (last == path) return g_sb.root_inode;
    char parent[512];
    size_t plen = (size_t)(last - path);
    if (plen >= sizeof(parent)) return (u32)-1;
    memcpy(parent, path, plen);
    parent[plen] = 0;
    i64 pi = lookup(parent);
    if (pi < 0) return (u32)-1;
    if (inode_ptr((u32)pi)->type != INKFS_DIR) return (u32)-1;
    return (u32)pi;
}

int inkfs_stat(const char *path, InkInode *out) {
    i64 idx = lookup(path);
    if (idx < 0) return INKFS_ERR_NOENT;
    if (out) *out = *inode_ptr((u32)idx);
    return INKFS_OK;
}

int inkfs_exists(const char *path) { return lookup(path) >= 0; }

int inkfs_is_dir(const char *path) {
    i64 idx = lookup(path);
    return idx >= 0 && inode_ptr((u32)idx)->type == INKFS_DIR;
}

int inkfs_read(const char *path, void *buf, u32 max) {
    i64 idx = lookup(path);
    if (idx < 0) return INKFS_ERR_NOENT;
    InkInode *in = inode_ptr((u32)idx);
    if (in->type == INKFS_DIR) return INKFS_ERR_ISDIR;
    u32 n = MIN(in->size, max);
    u32 done = 0;
    while (done < n) {
        u32 bi = done / INK_BLOCK;
        u32 off = done % INK_BLOCK;
        u16 b = file_block(in, bi);
        if (!b) break;
        u32 chunk = MIN(n - done, INK_BLOCK - off);
        memcpy((u8 *)buf + done, g_img + (u64)b * INK_BLOCK + off, chunk);
        done += chunk;
    }
    return (int)done;
}

static i64 create_inode(u32 parent, const char *name, int type) {
    size_t nlen = strlen(name);
    if (nlen == 0 || nlen >= 60) return INKFS_ERR_INVAL;
    if (find_child(parent, name, (u32)nlen) != (u32)-1) return INKFS_ERR_EXIST;
    for (u32 i = 0; i < g_sb.inode_count; i++) {
        InkInode *in = inode_ptr(i);
        if (in->type != 0) continue;
        memset(in, 0, INK_INODE_SIZE);
        in->type = (u8)type;
        in->parent = (u16)parent;
        in->mtime = (u32)rtc_unix_time();
        strncpy(in->name, name, 59);
        inodes_used_cache++;
        return (i64)i;
    }
    return INKFS_ERR_NOSPC;
}

int inkfs_create(const char *path, int type) {
    if (!g_ok) return INKFS_ERR_IO;
    char name[60];
    u32 parent = parent_of_path(path, name);
    if (parent == (u32)-1) return INKFS_ERR_NOENT;
    i64 r = create_inode(parent, name, type);
    return r < 0 ? (int)r : INKFS_OK;
}

int inkfs_mkdir_p(const char *path) {
    if (!g_ok) return INKFS_ERR_IO;
    char cur[512];
    size_t n = strlen(path);
    if (n == 0 || n >= sizeof(cur)) return INKFS_ERR_INVAL;
    strcpy(cur, path);
    cur[n] = 0;
    for (size_t i = 1; i <= n; i++) {
        if (cur[i] == '/' || cur[i] == 0) {
            char saved = cur[i];
            cur[i] = 0;
            if (!inkfs_exists(cur)) {
                char name[60];
                u32 parent = parent_of_path(cur, name);
                if (parent == (u32)-1) return INKFS_ERR_NOENT;
                i64 r = create_inode(parent, name, INKFS_DIR);
                if (r < 0) return (int)r;
            }
            cur[i] = saved;
        }
    }
    return INKFS_OK;
}

int inkfs_write(const char *path, const void *buf, u32 len) {
    if (!g_ok) return INKFS_ERR_IO;
    i64 idx = lookup(path);
    if (idx < 0) {
        int r = inkfs_create(path, INKFS_FILE);
        if (r != INKFS_OK) return r;
        idx = lookup(path);
        if (idx < 0) return INKFS_ERR_IO;
    }
    InkInode *in = inode_ptr((u32)idx);
    if (in->type == INKFS_DIR) return INKFS_ERR_ISDIR;

    u32 need = (len + INK_BLOCK - 1) / INK_BLOCK;
    if (need > INK_DIRECT + 512) return INKFS_ERR_NOSPC;

    u32 old = (in->size + INK_BLOCK - 1) / INK_BLOCK;
    if (need < old) {
        for (u32 bi = need; bi < old; bi++) {
            u16 b = file_block(in, bi);
            if (b) { free_block(b); set_file_block(in, bi, 0); }
        }
    }
    if (need > 0 && need > INK_DIRECT && !in->indirect) {
        u16 ib = alloc_block();
        if (!ib) return INKFS_ERR_NOSPC;
        in->indirect = ib;
    }
    for (u32 bi = 0; bi < need; bi++) {
        u16 b = (bi < old) ? file_block(in, bi) : 0;
        if (!b) {
            b = alloc_block();
            if (!b) { in->size = 0; return INKFS_ERR_NOSPC; }
            set_file_block(in, bi, b);
        }
        u32 off = bi * INK_BLOCK;
        u32 chunk = MIN(len - off, INK_BLOCK);
        memcpy(g_img + (u64)b * INK_BLOCK, (const u8 *)buf + off, chunk);
        if (chunk < INK_BLOCK) memset(g_img + (u64)b * INK_BLOCK + chunk, 0, INK_BLOCK - chunk);
    }
    in->size = need ? len : 0;
    in->mtime = (u32)rtc_unix_time();
    return (int)len;
}

static void unlink_inode(u32 idx) {
    InkInode *in = inode_ptr(idx);
    if (in->type == 0) return;
    if (in->type == INKFS_DIR) {
        for (u32 i = 0; i < g_sb.inode_count; i++) {
            if (i == idx) continue;
            InkInode *c = inode_ptr(i);
            if (c->type != 0 && c->parent == idx) unlink_inode(i);
        }
    } else {
        inode_free_blocks(in);
    }
    memset(in, 0, INK_INODE_SIZE);
    if (inodes_used_cache) inodes_used_cache--;
}

int inkfs_unlink(const char *path) {
    i64 idx = lookup(path);
    if (idx < 0) return INKFS_ERR_NOENT;
    if (idx == (i64)g_sb.root_inode) return INKFS_ERR_INVAL;
    unlink_inode((u32)idx);
    return INKFS_OK;
}

int inkfs_rename(const char *from, const char *to) {
    i64 idx = lookup(from);
    if (idx < 0) return INKFS_ERR_NOENT;
    char name[60];
    u32 parent = parent_of_path(to, name);
    if (parent == (u32)-1) return INKFS_ERR_NOENT;
    size_t nl = strlen(name);
    if (nl == 0 || nl >= 60) return INKFS_ERR_INVAL;
    u32 clash = find_child(parent, name, (u32)nl);
    if (clash != (u32)-1 && clash != (u32)idx) return INKFS_ERR_EXIST;
    InkInode *in = inode_ptr((u32)idx);
    in->parent = (u16)parent;
    memset(in->name, 0, sizeof(in->name));
    strncpy(in->name, name, 59);
    in->mtime = (u32)rtc_unix_time();
    return INKFS_OK;
}

static int entry_cmp(const InkDirEntry *a, const InkDirEntry *b) {
    if (a->type != b->type) return a->type == INKFS_DIR ? -1 : 1;
    return strcmp(a->name, b->name);
}

int inkfs_list(const char *path, InkDirEntry *out, int max) {
    i64 idx = lookup(path);
    if (idx < 0) return INKFS_ERR_NOENT;
    InkInode *dir = inode_ptr((u32)idx);
    if (dir->type != INKFS_DIR) return INKFS_ERR_NOTDIR;
    int n = 0;
    for (u32 i = 0; i < g_sb.inode_count && n < max; i++) {
        InkInode *in = inode_ptr(i);
        if (in->type == 0 || i == (u32)idx) continue;
        if (in->parent != (u32)idx) continue;
        out[n].ino = i;
        out[n].type = in->type;
        out[n].size = in->size;
        strncpy(out[n].name, in->name, 59);
        out[n].name[59] = 0;
        n++;
    }
    for (int i = 1; i < n; i++) {
        InkDirEntry key = out[i];
        int j = i - 1;
        while (j >= 0 && entry_cmp(&out[j], &key) > 0) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = key;
    }
    return n;
}

char *inkfs_readfile(const char *path, u32 *len) {
    InkInode st;
    if (inkfs_stat(path, &st) != INKFS_OK) return NULL;
    if (st.type != INKFS_FILE) return NULL;
    char *buf = (char *)kmalloc(st.size + 1);
    if (!buf) return NULL;
    int r = inkfs_read(path, buf, st.size);
    if (r < 0) { kfree(buf); return NULL; }
    buf[r] = 0;
    if (len) *len = (u32)r;
    return buf;
}
