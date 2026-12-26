#ifndef LUMEN_INKFS_H
#define LUMEN_INKFS_H

#include "types.h"

#define INKFS_FILE 1
#define INKFS_DIR 2

#define INKFS_OK 0
#define INKFS_ERR_NOENT -1
#define INKFS_ERR_EXIST -2
#define INKFS_ERR_NOSPC -3
#define INKFS_ERR_INVAL -4
#define INKFS_ERR_NOTDIR -5
#define INKFS_ERR_ISDIR -6
#define INKFS_ERR_IO -7

typedef struct __attribute__((packed)) {
    u8 type;
    u8 reserved;
    u16 parent;
    u32 size;
    u32 mtime;
    u16 direct[24];
    u16 indirect;
    u32 reserved2;
    char name[60];
    u16 pad;
} InkInode;

typedef struct {
    u32 ino;
    u8 type;
    u32 size;
    char name[60];
} InkDirEntry;

int inkfs_init(void *image, u32 image_size);
int inkfs_mounted(void);
u64 inkfs_total_bytes(void);
u64 inkfs_free_bytes(void);
u32 inkfs_inodes_used(void);
u32 inkfs_inode_count(void);

int inkfs_stat(const char *path, InkInode *out);
int inkfs_read(const char *path, void *buf, u32 max);
int inkfs_write(const char *path, const void *buf, u32 len);
int inkfs_create(const char *path, int type);
int inkfs_mkdir_p(const char *path);
int inkfs_unlink(const char *path);
int inkfs_list(const char *path, InkDirEntry *out, int max);
char *inkfs_readfile(const char *path, u32 *len);
int inkfs_exists(const char *path);
int inkfs_is_dir(const char *path);
int inkfs_rename(const char *from, const char *to);

#endif
