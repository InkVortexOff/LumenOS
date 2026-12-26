#!/usr/bin/env python3
"""mkinkfs - build an InkFS filesystem image from a host directory.

InkFS layout (all little-endian, block size 1024):
  block 0                      superblock
  blocks 1 .. inode_table_end  inode table (1024 inodes x 128 bytes)
  next bitmap_blocks           block allocation bitmap (1 bit per block)
  blocks data_start .. end     data blocks
"""
import os
import struct
import sys
import time

BLOCK = 1024
INODE_COUNT = 1024
INODE_SIZE = 128
TOTAL_BLOCKS = 16384
INODE_TABLE_BLOCK = 1
INODE_TABLE_BLOCKS = (INODE_COUNT * INODE_SIZE + BLOCK - 1) // BLOCK
BITMAP_BLOCK = INODE_TABLE_BLOCK + INODE_TABLE_BLOCKS
BITMAP_BLOCKS = (TOTAL_BLOCKS + 8191) // 8192
DATA_START = BITMAP_BLOCK + BITMAP_BLOCKS

TYPE_FREE = 0
TYPE_FILE = 1
TYPE_DIR = 2
DIRECT = 24


class Node:
    def __init__(self, name, parent, is_dir):
        self.name = name
        self.parent = parent
        self.is_dir = is_dir
        self.inode = -1
        self.data = b""
        self.blocks = []


class Builder:
    def __init__(self):
        self.nodes = []
        self.root = Node("/", 0xFFFF, True)
        self.root.inode = 0
        self.nodes.append(self.root)

    def add_child(self, parent, name, is_dir):
        n = Node(name, parent.inode, is_dir)
        n.inode = len(self.nodes)
        self.nodes.append(n)
        return n

    def walk(self, path, parent):
        entries = sorted(os.listdir(path))
        dirs = [e for e in entries if os.path.isdir(os.path.join(path, e))]
        files = [e for e in entries if not os.path.isdir(os.path.join(path, e))]
        for name in dirs:
            n = self.add_child(parent, name, True)
            self.walk(os.path.join(path, name), n)
        for name in files:
            n = self.add_child(parent, name, False)
            p = os.path.join(path, name)
            with open(p, "rb") as f:
                n.data = f.read()

    def assign_blocks(self):
        used = 0
        for n in self.nodes:
            if n.is_dir or not n.data:
                continue
            blocks = (len(n.data) + BLOCK - 1) // BLOCK
            if blocks > DIRECT + 512:
                raise ValueError("file too large for InkFS: " + n.name)
            n.blocks = [DATA_START + used + i for i in range(blocks)]
            used += blocks
            if blocks > DIRECT:
                n.indirect_block = DATA_START + used
                used += 1
            else:
                n.indirect_block = 0
        if DATA_START + used > TOTAL_BLOCKS:
            raise ValueError("image too small: need %d blocks" % (DATA_START + used))

    def render(self):
        img = bytearray(TOTAL_BLOCKS * BLOCK)
        now = int(time.time())
        used_blocks = 0

        def set_used(b):
            nonlocal used_blocks
            img[BITMAP_BLOCK * BLOCK + b // 8] |= 1 << (b % 8)
            used_blocks += 1

        set_used(0)
        for b in range(INODE_TABLE_BLOCK, DATA_START):
            set_used(b)

        for n in self.nodes:
            nb = n.name.encode("utf-8")
            if len(nb) > 59:
                raise ValueError("name too long: " + n.name)
            inode_off = INODE_TABLE_BLOCK * BLOCK + n.inode * INODE_SIZE
            typ = TYPE_DIR if n.is_dir else TYPE_FILE
            direct = [0] * DIRECT
            indirect = 0
            size = len(n.data)
            if not n.is_dir:
                for i, b in enumerate(n.blocks):
                    set_used(b)
                    if i < DIRECT:
                        direct[i] = b
                    else:
                        off = n.indirect_block * BLOCK + (i - DIRECT) * 2
                        struct.pack_into("<H", img, off, b)
                        img[b * BLOCK:b * BLOCK + len(n.data)] = b""
                if n.blocks:
                    for i, b in enumerate(n.blocks):
                        chunk = n.data[i * BLOCK:(i + 1) * BLOCK]
                        img[b * BLOCK:b * BLOCK + len(chunk)] = chunk
                if n.indirect_block:
                    set_used(n.indirect_block)
                    indirect = n.indirect_block
            struct.pack_into("<BBHII", img, inode_off, typ, 0,
                             n.parent & 0xFFFF, size, now)
            struct.pack_into("<%dH" % DIRECT, img, inode_off + 12, *direct)
            struct.pack_into("<H", img, inode_off + 60, indirect)
            struct.pack_into("<I", img, inode_off + 62, 0)
            img[inode_off + 66:inode_off + 66 + len(nb)] = nb

        magic = b"INKFS\0\0\0"
        sb = struct.pack("<8sIIIIIIIIIII32sII",
                         magic, 1, BLOCK, TOTAL_BLOCKS, INODE_COUNT,
                         INODE_TABLE_BLOCK, BITMAP_BLOCK, BITMAP_BLOCKS,
                         DATA_START, 0, now, 0,
                         b"Lumen System".ljust(32, b"\0"),
                         INODE_SIZE, used_blocks)
        img[0:len(sb)] = sb
        return bytes(img)


def main():
    if len(sys.argv) < 3:
        print("usage: mkinkfs.py <rootfs-dir> <out.img>", file=sys.stderr)
        return 1
    src, dst = sys.argv[1], sys.argv[2]
    b = Builder()
    b.walk(src, b.root)
    b.assign_blocks()
    img = b.render()
    with open(dst, "wb") as f:
        f.write(img)
    print("InkFS: %s -> %s (%d bytes, %d nodes)"
          % (src, dst, len(img), len(b.nodes)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
