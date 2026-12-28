#define _FILE_OFFSET_BITS 64
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
/* at r|w <device> <block of 4096> <file>: one block at any distance */
int main(int n, char **v) {
    static char b[4096]; if (n != 5) return 9;
    int w = v[1][0] == 'w', d = open(v[2], w ? O_RDWR : O_RDONLY), f = open(v[4], w ? O_RDONLY : O_WRONLY | O_CREAT | O_TRUNC, 0600);
    off_t at = (off_t) atoll(v[3]) * 4096;
    if (d < 0 || f < 0) { perror("open"); return 1; }
    if (w) { if (read(f, b, 4096) != 4096 || pwrite(d, b, 4096, at) != 4096 || fsync(d)) { perror("write"); return 2; } }
    else if (pread(d, b, 4096, at) != 4096 || write(f, b, 4096) != 4096) { perror("read"); return 3; }
    puts("ok"); return 0; }
