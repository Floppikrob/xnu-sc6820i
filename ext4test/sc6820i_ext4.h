/*
 * Finds one file in the top folder of an ext4 volume and lists where its data
 * lies on the disk. Only reads. The includer provides:
 *   const void *ext4_sector(uint32_t sector);   one 512-byte sector of the disk, or NULL
 */
struct ext4_run { uint32_t file, disk, count; };        /* all in sectors of 512 bytes */

static struct {
    uint32_t start, count;          /* the volume, in sectors */
    uint32_t spb;                   /* sectors in a block */
    uint32_t inodes_per_group, inode_size, first_data, groups;
    struct ext4_run *run;
    int runs, max;
    uint32_t next;                  /* the next file sector expected */
    const char *why;
    int recover;                    /* not unmounted cleanly: the journal may still move files */
} ext4;

#define EXT4_FAIL(text) do { ext4.why = (text); return -1; } while (0)

static uint32_t ext4_16(const uint8_t *p) { return p[0] | (uint32_t) p[1] << 8; }
static uint32_t ext4_32(const uint8_t *p) { return ext4_16(p) | ext4_16(p + 2) << 16; }

/* Copies bytes that start `skip` bytes into a block. */
static int ext4_get(uint32_t block, uint32_t skip, uint8_t *to, uint32_t n)
{
    while (n) {
        uint32_t s = skip / 512, o = skip % 512, k = 512 - o;
        const uint8_t *from;

        if (block >= ext4.count / ext4.spb || s >= ext4.spb)
            EXT4_FAIL("a block number is outside the volume");
        if (!(from = ext4_sector(ext4.start + block * ext4.spb + s)))
            EXT4_FAIL("read error");
        if (k > n)
            k = n;
        for (n -= k, skip += k; k; k--)
            *to++ = from[o++];
    }
    return 0;
}

static int ext4_inode(uint32_t ino, uint8_t *to)
{
    uint32_t group, index, table;
    uint8_t d[4];

    if (!ino || (group = (ino - 1) / ext4.inodes_per_group) >= ext4.groups)
        EXT4_FAIL("bad inode number");
    index = (ino - 1) % ext4.inodes_per_group * ext4.inode_size;
    if (ext4_get(ext4.first_data + 1 + group * 32 / (ext4.spb * 512), group * 32 % (ext4.spb * 512) + 8, d, 4))
        return -1;
    table = ext4_32(d);
    return ext4_get(table + index / (ext4.spb * 512), index % (ext4.spb * 512), to, 128);
}

/* One node of the extent tree: 12-byte header, then 12-byte entries. block 0: the node inside the inode. */
static int ext4_extents(const uint8_t *inode, uint32_t block, int depth)
{
    uint8_t h[12], e[12];
    uint32_t i, n;

    if (inode)
        for (i = 0; i < 12; i++)
            h[i] = inode[40 + i];
    else if (ext4_get(block, 0, h, 12))
        return -1;
    n = ext4_16(h + 2);
    if (ext4_16(h) != 0xF30A || n > ext4_16(h + 4) || n > (inode ? 4 : (ext4.spb * 512 - 12) / 12))
        EXT4_FAIL("damaged extent tree");
    if (depth < 0)
        depth = (int) ext4_16(h + 6);
    if (depth > 5 || ext4_16(h + 6) != (uint32_t) depth)
        EXT4_FAIL("damaged extent tree depth");
    for (i = 0; i < n; i++) {
        uint32_t k;

        if (inode)
            for (k = 0; k < 12; k++)
                e[k] = inode[52 + i * 12 + k];
        else if (ext4_get(block, 12 + i * 12, e, 12))
            return -1;
        if (depth) {
            if (ext4_16(e + 8) || ext4_extents(0, ext4_32(e + 4), depth - 1))
                return -1;
        } else {
            uint32_t file = ext4_32(e), len = ext4_16(e + 4), disk = ext4_32(e + 8), blocks = ext4.count / ext4.spb;
            struct ext4_run *r = &ext4.run[ext4.runs - 1];

            if (!len || len > 32768 || ext4_16(e + 6))
                EXT4_FAIL("the file has reserved, unwritten space");
            if (disk >= blocks || len > blocks - disk)
                EXT4_FAIL("an extent is outside the volume");
            if (file * ext4.spb != ext4.next)
                EXT4_FAIL("the file has holes");
            disk = ext4.start + disk * ext4.spb;
            len *= ext4.spb;
            if (ext4.runs && r->disk + r->count == disk)
                r->count += len;
            else {
                if (ext4.runs == ext4.max)
                    EXT4_FAIL("the file is in too many pieces");
                r[1].file = ext4.next;
                r[1].disk = disk;
                r[1].count = len;
                ext4.runs++;
            }
            ext4.next += len;
        }
    }
    return 0;
}

/* Returns the number of runs, or -1 with the reason in ext4.why. *sectors: the file's size, whole sectors only. */
static int ext4_find(uint32_t start, uint32_t count, const char *name, struct ext4_run *run, int max, uint32_t *sectors)
{
    uint8_t s[128], inode[128], d[8], c[1];
    uint32_t i, bs, len = 0, ino = 0;
    int dirs;

    ext4.start = start; ext4.count = count; ext4.spb = 2; ext4.run = run; ext4.max = max;
    ext4.why = "";
    if (count < 64 || ext4_get(1, 0, s, 128))
        EXT4_FAIL("read error");
    if (ext4_16(s + 56) != 0xEF53)
        EXT4_FAIL("not ext4");
    if (ext4_32(s + 24) > 2 || (ext4_32(s + 96) & ~0x246u) || !(ext4_32(s + 96) & 0x40))
        EXT4_FAIL("ext4 features that are not supported");     /* allowed: types, recover, extents, flex_bg */
    ext4.recover = (ext4_32(s + 96) & 4) != 0;
    bs = 1024u << ext4_32(s + 24);
    ext4.spb = bs / 512;
    ext4.first_data = ext4_32(s + 20);
    ext4.inodes_per_group = ext4_32(s + 40);
    ext4.inode_size = ext4_16(s + 88);
    if (!ext4.inodes_per_group || ext4.inode_size < 128 || ext4.inode_size > bs || (ext4.inode_size & (ext4.inode_size - 1)))
        EXT4_FAIL("damaged superblock");
    ext4.groups = ext4_32(s) / ext4.inodes_per_group;
    while (name[len])
        len++;

    /* The top folder is inode 2: use the caller's runs for it first. */
    ext4.runs = 0; ext4.next = 0;
    if (ext4_inode(2, inode))
        return -1;
    if (!(ext4_32(inode + 32) & 0x80000))
        EXT4_FAIL("the top folder has no extents");
    if (ext4_extents(inode, 0, -1))
        return -1;
    dirs = ext4.runs;
    for (i = 0; i < (uint32_t) dirs && !ino; i++) {
        uint32_t b = (run[i].disk - start) / ext4.spb, left = run[i].count / ext4.spb;

        for (; left && !ino; left--, b++) {
            uint32_t o = 0, rec, k;

            while (o + 8 <= bs) {
                if (ext4_get(b, o, d, 8))
                    return -1;
                rec = ext4_16(d + 4);
                if (rec < 8 || (rec & 3) || rec > bs - o)
                    EXT4_FAIL("damaged folder");
                if (ext4_32(d) && d[6] == len && len + 8 <= rec) {
                    for (k = 0; k < len; k++)
                        if (ext4_get(b, o + 8 + k, c, 1) || c[0] != (uint8_t) name[k])
                            break;
                    if (k == len) {
                        ino = ext4_32(d);
                        break;
                    }
                }
                o += rec;
            }
        }
    }
    if (!ino)
        EXT4_FAIL("no such file");
    ext4.runs = 0; ext4.next = 0;
    if (ext4_inode(ino, inode))
        return -1;
    if ((ext4_16(inode) & 0xF000) != 0x8000 || !(ext4_32(inode + 32) & 0x80000) || ext4_32(inode + 108) > 1)
        EXT4_FAIL("not a plain file");
    if (ext4_extents(inode, 0, -1))
        return -1;
    *sectors = ext4_32(inode + 4) / 512 + ext4_32(inode + 108) * (1u << 23);
    if (!*sectors || *sectors > ext4.next)
        EXT4_FAIL("the file is not completely written");
    return ext4.runs;
}
