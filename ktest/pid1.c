/* Stands in for launchd in the simulator: takes the first program's place and starts one service. */
#include "sys.h"
__attribute__((used)) void start_c(void)
{
    static char *av[] = { "/sbin/launchd", 0 }, *ev[] = { 0 };
    int pid = 0, r, st = 0, me = S0(20), sid = S0(147);
    puts_("the second program is process "); hex((u32)me); puts_(" session "); hex((u32)sid); puts_("\n");
    r = sys(244, (u32)&pid, (u32)av[0], 0, (u32)av, (u32)ev, 0, 0);
    puts_(me == 1 && !r && pid > 1 ? "PROCESS 1 WAS HANDED OVER\n" : "HANDING OVER FAILED\n");
    for (;;) {
        r = S4(7, -1, &st, 0, 0);
        if (r == pid) { puts_("the service ended "); hex((u32)st); puts_("\n"); }
        if (r < 0) sleep_ms(900);
    }
}
__asm__(".text\n.arm\n.align 2\n.globl _start\n_start:\n sub sp, sp, #16\n bic sp, sp, #7\n mov r7, #0\n bl _start_c\n b .\n");
