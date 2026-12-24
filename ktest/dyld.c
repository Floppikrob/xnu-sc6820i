/* A stand-in for /usr/lib/dyld: checks what the kernel hands to it, then starts the program at its LC_MAIN or LC_UNIXTHREAD entry. */
#include "sys.h"
__attribute__((used)) void start_c(u32 *sp)
{
    u32 *h = (u32 *)sp[0], *c = h + 7, i, argc = sp[1], entry = 0;
    char **argv = (char **)(sp + 2), **p = argv + argc + 1;
    puts_("dyld: header "); hex((u32)h); puts_(" arguments "); hex(argc); puts_(" "); puts_(argv[0]); puts_("\n");
    if (h[0] != 0xfeedface) { puts_("dyld: FAILED no program header\n"); exit_(1); }
    while (*p) p++;
    for (p++; *p; p++) { puts_("dyld: apple "); puts_(*p); puts_("\n"); }
    for (i = 0; i < h[4]; i++, c += c[1] / 4) {
        if (c[0] == 0x80000028) entry = (u32)h + c[2];
        if (c[0] == 5) entry = c[4 + 15];
    }
    puts_("dyld: starting "); hex(entry); puts_("\n");
    exit_(((int (*)(int, char **))entry)((int)argc, argv));
}
__asm__(".text\n.arm\n.align 2\n.globl _start\n_start:\n mov r0, sp\n sub sp, sp, #16\n bic sp, sp, #7\n mov r7, #0\n bl _start_c\n b .\n");
