/* What libavc wants from a system: threads are not used (one core), so these never run. */
#include <stdint.h>
#include <stddef.h>
unsigned ithread_get_handle_size(void) { return 4; }
unsigned ithread_get_mutex_lock_size(void) { return 4; }
unsigned ithread_get_cond_struct_size(void) { return 4; }
int ithread_get_mutex_struct_size(void) { return 4; }
int ithread_get_sem_struct_size(void) { return 4; }
int ithread_create(void *h, void *a, void *f, void *x) { return -1; }
int ithread_join(void *h, void **v) { return 0; }
void ithread_exit(void *v) { }
int ithread_mutex_init(void *m) { return 0; }
int ithread_mutex_destroy(void *m) { return 0; }
int ithread_mutex_lock(void *m) { return 0; }
int ithread_mutex_unlock(void *m) { return 0; }
int ithread_cond_init(void *c) { return 0; }
int ithread_cond_destroy(void *c) { return 0; }
int ithread_cond_wait(void *c, void *m) { return 0; }
int ithread_cond_broadcast(void *c) { return 0; }
unsigned ithread_get_cond_size(void) { return 4; }
int ithread_cond_signal(void *c) { return 0; }
void ithread_yield(void) { }
void ithread_set_name(char *n) { }
void ithread_usleep(unsigned n) { }
int ithread_set_affinity(int c) { return 0; }

/* Division: the processor has none, iOS brings it under its own names. */
extern unsigned __udivsi3(unsigned, unsigned); extern int __divsi3(int, int); extern uint64_t __udivdi3(uint64_t, uint64_t);
__attribute__((naked)) unsigned __aeabi_uidiv(unsigned a, unsigned b) { __asm__("b __udivsi3"); }
__attribute__((naked)) int __aeabi_idiv(int a, int b) { __asm__("b __divsi3"); }
__attribute__((naked)) void __aeabi_uidivmod(void) { __asm__("push {r0, r1, r4, lr}\n bl __udivsi3\n pop {r1, r2, r4, lr}\n mls r1, r0, r2, r1\n bx lr"); }
__attribute__((naked)) void __aeabi_idivmod(void) { __asm__("push {r0, r1, r4, lr}\n bl __divsi3\n pop {r1, r2, r4, lr}\n mls r1, r0, r2, r1\n bx lr"); }
__attribute__((used)) static uint64_t rest(uint64_t a, uint64_t b, uint64_t *q) { *q = __udivdi3(a, b); return a - *q * b; }
__attribute__((naked)) void __aeabi_uldivmod(void) { __asm__(
    "push {r4, lr}\n sub sp, #16\n add ip, sp, #8\n str ip, [sp]\n bl rest\n mov r2, r0\n mov r3, r1\n ldr r0, [sp, #8]\n ldr r1, [sp, #12]\n add sp, #16\n pop {r4, pc}"); }
extern double __floatundidf(uint64_t); extern uint64_t __fixunsdfdi(double);
__attribute__((naked)) double __aeabi_ul2d(uint64_t a) { __asm__("b __floatundidf"); }
__attribute__((naked)) uint64_t __aeabi_d2ulz(double a) { __asm__("b __fixunsdfdi"); }
