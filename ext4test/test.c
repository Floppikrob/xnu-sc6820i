/* Usage: test <volume or device> <name> [output]. Reads one file with the kernel's ext4 code. Never writes to the volume. */
#define _FILE_OFFSET_BITS 64
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
static int dev;
static const void *ext4_sector(uint32_t s) { static uint8_t b[512]; return pread(dev, b, 512, (off_t) s * 512) == 512 ? b : NULL; }
#include "sc6820i_ext4.h"
int main(int argc, char **argv)
{
    static struct ext4_run run[512]; static char buf[1 << 16];
    uint32_t sectors, left, total;
    int i, n; FILE *out = argc > 3 ? fopen(argv[3], "wb") : NULL;
    dev = open(argv[1], O_RDONLY); if (dev < 0) { perror(argv[1]); return 1; }
    total = (uint32_t)(lseek(dev, 0, SEEK_END) / 512);
    n = ext4_find(0, total, argv[2], run, 512, &sectors);
    if (n < 0) { printf("%s: %s\n", argv[2], ext4.why); return 2; }
    printf("%s: %d pieces, %u sectors, first at %u\n", argv[2], n, sectors, run[0].disk);
    for (i = 0, left = sectors; out && i < n; i++) {
        uint32_t c = run[i].count < left ? run[i].count : left, at = run[i].disk;
        for (left -= c; c;) { uint32_t k = c > 128 ? 128 : c;
            if (pread(dev, buf, k * 512, (off_t) at * 512) != (int)(k * 512)) return 3;
            fwrite(buf, 512, k, out); at += k; c -= k; }
    }
    return out ? fclose(out) : 0;
}
