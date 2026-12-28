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

