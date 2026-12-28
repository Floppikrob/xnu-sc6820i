/*
 * What Samsung's OpenGL library for the Mali-400 (libMali.so, made for Android) wants from a system, on iOS 6.
 * The library is loaded as sc6820i_mali.dylib (see convert.py); its calls end here. The chip is reached through the
 * kernel's /dev/gl*: the commands of ARM's driver (interface version 14, GPL) are answered here, in the program itself.
 */
#include "gl.h"
#include "mali_table.h"
extern unsigned mach_task_self_; extern int vm_allocate(u32, u32 *, u32, int), vm_deallocate(u32, u32, u32), mlock(void *, u32), munlock(void *, u32);
extern int open(const char *, int, ...), close(int), ioctl(int, unsigned long, ...); extern int *__error(void);
extern long write(int, const void *, u32);
extern int vsnprintf(char *, u32, const char *, __builtin_va_list), snprintf(char *, u32, const char *, ...);
extern void *dlopen(const char *, int), *dlsym(void *, const char *); extern char *dlerror(void);
extern void *malloc(u32), *calloc(u32, u32); extern void free(void *), abort(void);
extern int strcmp(const char *, const char *); extern u32 strlen(const char *); extern void *memcpy(void *, const void *, u32), *memset(void *, int, u32);
extern char *getenv(const char *), *strstr(const char *, const char *); extern int strncmp(const char *, const char *, u32);
extern int pthread_mutex_init(void *, void *), pthread_mutex_destroy(void *), pthread_mutex_lock(void *), pthread_mutex_unlock(void *), pthread_mutex_trylock(void *);
extern int pthread_mutexattr_init(void *), pthread_mutexattr_settype(void *, int), pthread_mutexattr_destroy(void *);
extern int pthread_cond_init(void *, void *), pthread_cond_destroy(void *), pthread_cond_wait(void *, void *), pthread_cond_timedwait(void *, void *, const void *), pthread_cond_signal(void *), pthread_cond_broadcast(void *);
extern int pthread_create(void *, void *, void *(*)(void *), void *), pthread_detach(void *);

static u32 base;
/* ---- telling ---- */
int gl_talk;
void gl_say(const char *f, ...)
{
    char l[400]; int n; static int count, fd = -2;
    __builtin_va_list a;

    if (count > 400 && !gl_talk) return;
    count++;
    __builtin_va_start(a, f); n = vsnprintf(l, sizeof l - 1, f, a); __builtin_va_end(a);
    if (n > (int) sizeof l - 2) n = sizeof l - 2;
    l[n++] = '\n';
    if (gl_talk) write(2, l, n);
    if (fd == -2) {
        char p[300]; const char *h = getenv("HOME");
        snprintf(p, sizeof p, "%s/Library/Caches/gl.txt", h ? h : "/private/var/mobile");
        fd = open(p, 0x601, 0644);
        if (fd < 0) fd = open("/private/var/tmp/gl.txt", 0x209, 0644);
    }
    if (fd >= 0) write(fd, l, n);
}

/* ---- locks: Android's take 4 bytes, iOS's 44 ---- */
static void *made(u32 *w, int cond)
{
    u32 v = __atomic_load_n(w, __ATOMIC_ACQUIRE), n;

    if (v > 0xFFFF) return (void *) v;
    n = (u32) malloc(64);
    if (cond) pthread_cond_init((void *) n, 0);
    else {
        char a[32]; int kind = v == 0x4000 ? 2 : v == 0x8000 ? 1 : 0;
        pthread_mutexattr_init(a); pthread_mutexattr_settype(a, kind); pthread_mutex_init((void *) n, a); pthread_mutexattr_destroy(a);
    }
    if (__atomic_compare_exchange_n(w, &v, n, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return (void *) n;
    free((void *) n);
    return (void *) v;
}
static int ma_init(u32 *a) { *a = 0; return 0; }
static int ma_type(u32 *a, int t) { *a = t; return 0; }
static int none(void) { return 0; }
static int m_init(u32 *m, u32 *a) { *m = a && *a == 1 ? 0x4000 : a && *a == 2 ? 0x8000 : 0; made(m, 0); return 0; }
static int m_gone(u32 *m) { if (*m > 0xFFFF) { pthread_mutex_destroy((void *) *m); free((void *) *m); } *m = 0; return 0; }
static int m_lock(u32 *m) { return pthread_mutex_lock(made(m, 0)); }
static int m_unlock(u32 *m) { return pthread_mutex_unlock(made(m, 0)); }
static int m_try(u32 *m) { return pthread_mutex_trylock(made(m, 0)); }
static int c_init(u32 *c, void *a) { *c = 0; made(c, 1); return 0; }
static int c_gone(u32 *c) { if (*c > 0xFFFF) { pthread_cond_destroy((void *) *c); free((void *) *c); } *c = 0; return 0; }
static int c_wait(u32 *c, u32 *m) { return pthread_cond_wait(made(c, 1), made(m, 0)); }
static int c_timed(u32 *c, u32 *m, const void *t) { int r = pthread_cond_timedwait(made(c, 1), made(m, 0), t); return r == 60 ? 110 : r; }
static int c_signal(u32 *c) { return pthread_cond_signal(made(c, 1)); }

/* ---- the chip ---- */
struct gl_map { u32 user, at, bytes, flags; };
struct gl_geometry { u32 reg[6], resume, result, heap, events; };
struct gl_pixels { u32 w[74], result, events[2]; };
struct gl_about { u32 geometry, pixels, cores, from, bytes; };
#define IO(d, n, t) ((u32) (d) << 30 | (u32) sizeof(t) << 16 | 'G' << 8 | (n))
#define GL_ABOUT    IO(1, 1, struct gl_about)
#define GL_MAP      IO(2, 2, struct gl_map)
#define GL_UNMAP    IO(2, 3, struct gl_map)
#define GL_GEOMETRY IO(3, 4, struct gl_geometry)
#define GL_PIXELS   IO(3, 5, struct gl_pixels)
#define FD 0x4D41
#define N 64

static int dev = -1, my_errno; static struct gl_about about;
static struct { u32 at, bytes, chip; } part[2048];
static u32 lock_parts[16], lock_jobs[16], new_job[16], new_word[16], new_answer[16];        /* iOS's own kind, room enough */
static struct { u32 w[82]; } pp[N], gp[N]; static u32 pp_in, pp_out, gp_in, gp_out;
static struct { u32 type, w[18]; } word[N]; static u32 word_in, word_out;
static struct { int waits, came; u32 code, a[2]; } heap;
u32 gl_frames, gl_bytes;

static void tell(u32 type, const u32 *w, int n)
{
    pthread_mutex_lock(lock_jobs);
    word[word_in % N].type = type; memcpy(word[word_in % N].w, w, n * 4); word_in++;
    pthread_cond_signal(new_word);
    pthread_mutex_unlock(lock_jobs);
}

static void *do_geometry(void *x)
{
    for (;;) {
        struct gl_geometry g; u32 w[82], a[18]; int r;

        pthread_mutex_lock(lock_jobs);
        while (gp_in == gp_out) pthread_cond_wait(new_job, lock_jobs);
        memcpy(w, gp[gp_out % N].w, sizeof w); gp_out++;
        pthread_mutex_unlock(lock_jobs);
        memset(&g, 0, sizeof g); memcpy(g.reg, w + 3, 24);
        for (;;) {
            r = ioctl(dev, GL_GEOMETRY, &g);
            if (r) { gl_say("geometry: error %d", *__error()); g.result = 1 << 23; break; }
            if (g.result != 1 << 17) break;
            a[0] = w[1]; a[1] = 0; a[2] = 1;
            pthread_mutex_lock(lock_jobs); heap.came = 0; heap.waits = 1; pthread_mutex_unlock(lock_jobs);
            tell(3 << 16 | 0x20, a, 3);                 /* no more room for the lists: the library brings some */
            pthread_mutex_lock(lock_jobs);
            while (!heap.came) pthread_cond_wait(new_answer, lock_jobs);
            heap.waits = 0; g.resume = heap.code == 1 ? 1 : 2; g.reg[4] = heap.a[0]; g.reg[5] = heap.a[1];
            pthread_mutex_unlock(lock_jobs);
        }
        if (g.result != 1 << 16) gl_say("geometry ended with %x, events %x", g.result, g.events);
        a[0] = w[1]; a[1] = g.result; a[2] = g.heap; a[3] = a[4] = 0;
        tell(3 << 16 | 0x10, a, 5);
    }
}
static void *do_pixels(void *x)
{
    for (;;) {
        struct gl_pixels g; u32 a[18]; u32 user;

        pthread_mutex_lock(lock_jobs);
        while (pp_in == pp_out) pthread_cond_wait(new_job, lock_jobs);
        memcpy(g.w, pp[pp_out % N].w + 3, sizeof g.w); user = pp[pp_out % N].w[1]; pp_out++;
        pthread_mutex_unlock(lock_jobs);
        if (!g.w[73] || g.w[73] > 8) g.w[73] = 1;
        if (ioctl(dev, GL_PIXELS, &g)) { gl_say("pixels: error %d", *__error()); g.result = 1 << 23; }
        if (g.result != 1 << 16) gl_say("pixels ended with %x, events %x %x", g.result, g.events[0], g.events[1]);
        gl_frames++;
        memset(a, 0, sizeof a); a[0] = user; a[1] = g.result;
        tell(2 << 16 | 0x10, a, 18);
    }
}

static int chip_map(u32 user, u32 at, u32 bytes)
{
    struct gl_map m = { user, at, bytes, 1 };

    if (!ioctl(dev, GL_MAP, &m)) return 0;
    gl_say("the chip does not take %x bytes of %x at %x: error %d", bytes, user, at, *__error());
    return -1;
}
static void chip_unmap(u32 at, u32 bytes) { struct gl_map m = { 0, at, bytes, 0 }; ioctl(dev, GL_UNMAP, &m); }

static void *a_mmap(void *w, u32 n, int prot, int flags, int fd, u32 off)
{
    u32 a = 0; int i;

    n = (n + 4095) & ~4095;
    if (fd != FD || vm_allocate(mach_task_self_, &a, n, 1)) { my_errno = 12; return (void *) -1; }
    if (mlock((void *) a, n) || chip_map(a, off, n)) {
        gl_say("no %x bytes for the chip at %x (%x are in use)", n, off, gl_bytes);
        vm_deallocate(mach_task_self_, a, n); my_errno = 12; return (void *) -1;
    }
    pthread_mutex_lock(lock_parts);
    for (i = 0; i < 2048 && part[i].bytes; i++) ;
    if (i < 2048) { part[i].at = a; part[i].bytes = n; part[i].chip = off; }
    gl_bytes += n;
    pthread_mutex_unlock(lock_parts);
    return (void *) a;
}
static int a_munmap(u32 a, u32 n)
{
    int i;

    n = (n + 4095) & ~4095;
    pthread_mutex_lock(lock_parts);
    for (i = 0; i < 2048 && part[i].at != a; i++) ;
    if (i < 2048) { chip_unmap(part[i].chip, part[i].bytes); part[i].at = part[i].bytes = 0; gl_bytes -= n; }
    pthread_mutex_unlock(lock_parts);
    munlock((void *) a, n);
    return vm_deallocate(mach_task_self_, a, n) ? -1 : 0;
}

/* ---- memory with a number, for pictures that iOS shows ---- */
static struct ump { int refs; u32 id, at, bytes, on_chip, chip_bytes; } *ump_of[1024];
struct ump *ump_make(void *at, u32 bytes)
{
    struct ump *u = calloc(1, sizeof *u); int i;

    u->refs = 1; u->at = (u32) at; u->bytes = bytes;
    pthread_mutex_lock(lock_parts);
    for (i = 1; i < 1024 && ump_of[i]; i++) ;
    if (i == 1024) { free(u); u = 0; } else { u->id = i; ump_of[i] = u; }
    pthread_mutex_unlock(lock_parts);
    return u;
}
void ump_add(struct ump *u) { __atomic_add_fetch(&u->refs, 1, __ATOMIC_ACQ_REL); }
void ump_drop(struct ump *u)
{
    if (__atomic_sub_fetch(&u->refs, 1, __ATOMIC_ACQ_REL)) return;
    pthread_mutex_lock(lock_parts); ump_of[u->id] = 0; pthread_mutex_unlock(lock_parts);
    free(u);
}
static u32 ump_id(struct ump *u) { return u ? u->id : ~0u; }
static u32 ump_size(struct ump *u) { return u->bytes; }
static void *ump_at(struct ump *u) { return (void *) u->at; }

/* ---- ARM's commands ---- */
static int bad(int e) { my_errno = e; return -1; }
static int start(void)
{
    char p[16]; int i; static int once; void *t;

    if (once) return dev >= 0 ? 0 : -1;
    once = 1;
    for (i = 0; i < 12 && dev < 0; i++) { snprintf(p, sizeof p, "/dev/gl%d", i); dev = open(p, 2); }
    if (dev < 0) { gl_say("no /dev/gl: error %d", *__error()); return -1; }
    ioctl(dev, GL_ABOUT, &about);
    pthread_create(&t, 0, do_geometry, 0); pthread_detach(t);
    pthread_create(&t, 0, do_pixels, 0); pthread_detach(t);
    return 0;
}
static int a_ioctl(int fd, u32 what, u32 *a)
{
    u32 i, k;

    if (fd != FD || dev < 0) return bad(22);
    switch (what & 0xFFFF) {
    case 0x8202: a[1] = 36; return 0;
    case 0x8203: {                              /* one kind of memory, for both sides */
        static const u32 all[9] = { 0, 0, 1, 2, 1 << 30, 0x3F, 30, 0, 0 };
        u32 *t = (u32 *) a[2];

        if (a[1] < 36 || !t) return bad(22);
        memcpy(t, all, 36); t[1] = (a[3] ? a[3] : (u32) t) + 16;
        return 0;
    }
    case 0x8204:
        pthread_mutex_lock(lock_jobs);
        while (word_in == word_out) pthread_cond_wait(new_word, lock_jobs);
        a[1] = word[word_out % N].type;
        memcpy(a + 2, word[word_out % N].w, a[1] == (2 << 16 | 0x10) ? 72 : 20); word_out++;
        pthread_mutex_unlock(lock_jobs);
        return 0;
    case 0x8205: a[1] = 14 << 16 | 14; a[2] = 1; return 0;
    case 0x8206: tell(a[1], a, 0); return 0;
    case 0x8207: a[2] = 0; return 0;
    case 0x8208: memset(a + 1, 0, 44); return 0;
    case 0x8300: a[1] = about.from; a[2] = about.bytes; return 0;
    case 0x8301: return 0;
    case 0x8308: {
        struct ump *u = a[1] < 1024 ? ump_of[a[1]] : 0; u32 n;

        if (!u) return bad(22);
        n = (u->bytes + 4095) & ~4095;
        mlock((void *) u->at, n);
        if (chip_map(u->at, a[3], n)) return bad(12);
        if (a[5] & 1) chip_map(u->at + n - 4096, a[3] + n, 4096), n += 4096;        /* it reads on past the end */
        pthread_mutex_lock(lock_parts);
        for (i = 0; i < 2048 && part[i].bytes; i++) ;
        if (i < 2048) { part[i].at = ~0u; part[i].bytes = n; part[i].chip = a[3]; }
        pthread_mutex_unlock(lock_parts);
        a[6] = i + 1;
        return i < 2048 ? 0 : bad(12);
    }
    case 0x8309:
        i = a[1] - 1;
        if (i >= 2048 || !part[i].bytes) return bad(22);
        pthread_mutex_lock(lock_parts);
        chip_unmap(part[i].chip, part[i].bytes); part[i].at = part[i].bytes = 0;
        pthread_mutex_unlock(lock_parts);
        return 0;
    case 0x8400: case 0x8500:
        pthread_mutex_lock(lock_jobs);
        if (what & 0x100) memcpy(gp[gp_in % N].w, a, 14 * 4), gp_in++; else memcpy(pp[pp_in % N].w, a, 82 * 4), pp_in++;
        if (gp_in - gp_out > N || pp_in - pp_out > N) gl_say("too many jobs wait");
        pthread_cond_broadcast(new_job);
        pthread_mutex_unlock(lock_jobs);
        return 0;
    case 0x8401: a[1] = about.cores; return 0;
    case 0x8501: a[1] = 1; return 0;
    case 0x8402: a[1] = about.pixels; return 0;
    case 0x8502: a[1] = about.geometry; return 0;
    case 0x8403:
        pthread_mutex_lock(lock_jobs);
        for (i = pp_out; i != pp_in; i++)
            if (pp[i % N].w[80] == a[1] && pp[i % N].w[81] == a[2])
                for (k = 0; k < 3; k++) if (a[3] >> k & 1) pp[i % N].w[40 + 12 * k] = 0;
        pthread_mutex_unlock(lock_jobs);
        return 0;
    case 0x8503:
        pthread_mutex_lock(lock_jobs);
        heap.code = a[2]; heap.a[0] = a[3]; heap.a[1] = a[4]; heap.came = 1;
        pthread_cond_broadcast(new_answer);
        pthread_mutex_unlock(lock_jobs);
        return 0;
    }
    if ((what & 0xFF00) != 0x8600 && (what & 0xFF00) != 0x8800) gl_say("command %x is not known", what);
    return (what & 0xFF00) == 0x8800 ? 0 : bad(22);
}

/* ---- small things ---- */
static int a_open(const char *p, int f) { return !strcmp(p, "/dev/mali") ? start() ? bad(2) : FD : bad(2); }
static int a_close(int fd) { return fd == FD ? 0 : close(fd); }
static int a_fstat(int fd, u32 *s) { memset(s, 0, 0x68); s[4] = 0x2000; return 0; }
static int *a_errno(void) { return &my_errno; }
static int a_sysconf(int n) { return n == 39 || n == 40 ? 4096 : 1; }
static int a_property(const char *n, char *v, const char *d) { u32 l = d ? strlen(d) : 0; memcpy(v, d ? d : "", l + 1); return l; }
static int a_say(int p, const char *tag, const char *f, ...)
{
    char l[300]; __builtin_va_list a;

    if (p < 5 && !gl_talk) return 0;
    __builtin_va_start(a, f); vsnprintf(l, sizeof l, f, a); __builtin_va_end(a);
    gl_say("%s: %s", tag ? tag : "mali", l);
    return 0;
}
static int a_printf(const char *f, ...) { char l[300]; __builtin_va_list a; __builtin_va_start(a, f); vsnprintf(l, sizeof l, f, a); __builtin_va_end(a); gl_say("%s", l); return 0; }
static u32 a_sf[3 * 84 / 4 + 40], a_threaded = 1, a_guard = 0x5A5A1234;
extern int fflush(void *), vfprintf(void *, const char *, __builtin_va_list); extern u32 fwrite(const void *, u32, u32, void *);
#define OURS(f) ((u32) (f) - (u32) a_sf < sizeof a_sf)
static int a_vfprintf(void *f, const char *t, u32 *v)
{
    char l[300]; __builtin_va_list a = *(__builtin_va_list *) &v;
    if (!OURS(f)) return vfprintf(f, t, a);
    vsnprintf(l, sizeof l, t, a); gl_say("%s", l); return 0;
}
static int a_fflush(void *f) { return OURS(f) ? 0 : fflush(f); }
static u32 a_fwrite(const void *p, u32 a, u32 b, void *f) { return OURS(f) ? b : fwrite(p, a, b, f); }
static void *a_dlopen(const char *n, int f) { return strstr(n, "ali.so") ? (void *) FD : 0; }       /* itself */
static void *a_dlsym(void *h, const char *n)
{
    void *p = gl_find(strncmp(n, "shim_", 5) ? n : n + 5);
    if (!p) gl_say("the library looks for %s", n);
    return p;
}
static char *a_dlerror(void) { return "none"; }
static void a_smash(void) { gl_say("the library's stack is broken"); abort(); }
static int a_lock(void *m, u32 *h, int use, int l, int t, int w, int hh, void **at) { *at = (void *) h[7]; return 0; }
static int a_unlock(void *m, u32 *h) { return 0; }
static u32 module[40];
static int a_module(const char *n, void **m) { module[0x88 / 4] = (u32) a_lock; module[0x8C / 4] = (u32) a_unlock; *m = module; return 0; }
extern u32 sinf(u32), cosf(u32);
static void a_sincosf(u32 x, u32 *s, u32 *c) { *s = sinf(x); *c = cosf(x); }

/*
 * What the library keeps for a thread belongs to the context instead, as iOS's contexts may go from thread to thread;
 * a thread without a context has places of its own.
 */
extern int pthread_key_create(u32 *, void *), pthread_setspecific(u32, void *); extern void *pthread_getspecific(u32);
static u32 key_own, keys;
static void **values(void)
{
    u32 *c = (u32 *) tls()[30]; void **v;

    if (c && c[CTX_MAGIC_AT / 4] == CTX_MAGIC) return (void **) (c + CTX_MAGIC_AT / 4 + 1);
    if (!(v = pthread_getspecific(key_own))) { v = calloc(32, 4); pthread_setspecific(key_own, v); }
    return v;
}
static int k_create(u32 *k, void *gone) { *k = __atomic_add_fetch(&keys, 1, __ATOMIC_ACQ_REL); if (*k > 31) gl_say("too many keys"); return *k > 31 ? 11 : 0; }
static void *k_get(u32 k) { return k < 32 ? values()[k] : 0; }
static int k_set(u32 k, void *p) { if (k < 32) values()[k] = p; return 0; }

#define D(n) extern void n(void);
#define DIRECT D(atoi) D(sched_yield) D(floorf) D(ceilf) D(sqrtf) D(memcmp) D(fopen) D(fclose) D(strcat) D(strncpy) D(qsort) D(gettimeofday) D(usleep) \
 D(atan2) D(pow) D(expf) D(powf) D(logf) D(fmod) D(realloc) D(setenv) D(lrand48) D(getpid) D(strtoul) D(strtol) D(strtod) D(strdup) D(strncat) \
 D(pthread_self) D(pthread_join) D(remove) D(fread) D(feof) D(fgets) D(strtoll) D(memmove) \
 D(strcpy) D(log) D(floor) D(ceil) D(exp) D(acos) D(asin) D(tan) D(cos) D(sin) D(sqrt) D(read)
DIRECT
extern void __aeabi_idiv(void), __aeabi_uidiv(void), __aeabi_uidivmod(void), __aeabi_idivmod(void), __aeabi_uldivmod(void);
extern int sprintf(char *, const char *, ...);
#undef D
#define D(n) { #n, n, 0 },
#define T(n) { #n, (void *) n, 0 },
static const struct { const char *name; void *at; int stack; } sys[] = {        /* stack: some arguments lie there */
    DIRECT T(strncmp) T(strstr) T(sinf) T(cosf) T(malloc) T(free) T(calloc) T(memcpy) T(memset) T(strcmp) T(strlen) T(vsnprintf) T(getenv)
    T(__aeabi_idiv) T(__aeabi_uidiv) T(__aeabi_uidivmod) T(__aeabi_idivmod) T(__aeabi_uldivmod) T(pthread_create)
    { "snprintf", snprintf, 1 }, { "sprintf", sprintf, 1 }, { "printf", a_printf, 1 }, { "__android_log_print", a_say, 1 }, { "mmap", a_mmap, 1 },
    { "ioctl", a_ioctl }, { "open", a_open }, { "close", a_close }, { "fstat", a_fstat }, { "munmap", a_munmap }, { "__errno", a_errno },
    { "sysconf", a_sysconf }, { "property_get", a_property }, { "hw_get_module", a_module }, { "dlopen", a_dlopen }, { "dlsym", a_dlsym },
    { "dlclose", none }, { "dlerror", a_dlerror }, { "vfprintf", a_vfprintf }, { "fflush", a_fflush }, { "fwrite", a_fwrite }, { "setvbuf", none },
    { "sincosf", a_sincosf }, { "__stack_chk_fail", a_smash }, { "kill", none }, { "abort", abort }, { "__cxa_finalize", none },
    { "__aeabi_unwind_cpp_pr0", none }, { "__aeabi_unwind_cpp_pr1", none },
    { "ump_open", none }, { "ump_close", none }, { "ump_secure_id_get", ump_id }, { "ump_size_get", ump_size }, { "ump_mapped_pointer_get", ump_at },
    { "ump_mapped_pointer_release", none }, { "ump_reference_add", ump_add }, { "ump_reference_release", ump_drop },
    { "pthread_mutexattr_init", ma_init }, { "pthread_mutexattr_settype", ma_type }, { "pthread_mutexattr_destroy", none },
    { "pthread_mutex_init", m_init }, { "pthread_mutex_destroy", m_gone }, { "pthread_mutex_lock", m_lock }, { "pthread_mutex_unlock", m_unlock },
    { "pthread_mutex_trylock", m_try }, { "pthread_cond_init", c_init }, { "pthread_cond_destroy", c_gone }, { "pthread_cond_wait", c_wait },
    { "pthread_key_create", k_create }, { "pthread_getspecific", k_get }, { "pthread_setspecific", k_set },
    { "pthread_cond_timedwait", c_timed }, { "pthread_cond_signal", c_signal },
    { "__sF", a_sf, 2 }, { "__isthreaded", &a_threaded, 2 }, { "__stack_chk_guard", &a_guard, 2 },
};

/*
 * The library believes that a call leaves r9 alone; on iOS every call may change it. So each of its calls goes through
 * one of these, 12 bytes apart: with r9 kept, and in the second row with eight words of arguments copied as well.
 */
#define ASKS (sizeof mali_asks / sizeof mali_asks[0])
void *gl_sys[128] __attribute__((visibility("hidden")));
__asm__(".text\n.syntax unified\n.thumb\n.align 2\n"
    ".thumb_func\n gl_way0:\n .set i, 0\n .rept 128\n push.w {r9, lr}\n movw lr, #i\n b.w 1f\n .set i, i + 1\n .endr\n"
    ".thumb_func\n gl_way1:\n .set i, 0\n .rept 128\n push.w {r4, r5, r9, lr}\n movw lr, #i\n b.w 2f\n .set i, i + 1\n .endr\n"
    ".align 2\n1: ldr.w ip, 3f\n4: add ip, pc\n ldr.w ip, [ip, lr, lsl #2]\n blx ip\n pop.w {r9, pc}\n"
    ".align 2\n2: sub sp, #32\n add.w ip, sp, #48\n ldrd r4, r5, [ip]\n strd r4, r5, [sp]\n ldrd r4, r5, [ip, #8]\n strd r4, r5, [sp, #8]\n"
    " ldrd r4, r5, [ip, #16]\n strd r4, r5, [sp, #16]\n ldrd r4, r5, [ip, #24]\n strd r4, r5, [sp, #24]\n"
    " ldr.w ip, 5f\n6: add ip, pc\n ldr.w ip, [ip, lr, lsl #2]\n blx ip\n add sp, #32\n pop.w {r4, r5, r9, pc}\n"
    ".align 2\n3: .long gl_sys - (4b + 4)\n5: .long gl_sys - (6b + 4)\n");
extern char gl_way0[], gl_way1[];

void *gl_find(const char *name)
{
    int lo = 0, hi = sizeof mali_has / sizeof mali_has[0] - 1;

    while (base && lo <= hi) {
        int m = (lo + hi) / 2, c = strcmp(name, mali_has[m].name);
        if (!c) return (void *) (base + mali_has[m].at);
        if (c < 0) hi = m - 1; else lo = m + 1;
    }
    return 0;
}
int gl_load(void)
{
    static int done; void *h; u32 i, k, miss = 0;

    if (done) return done > 0;
    done = -1;
    if (!(h = dlopen("/usr/lib/sc6820i_mali.dylib", 6)) || !(base = (u32) dlsym(h, "mali_base"))) { gl_say("no library: %s", dlerror()); base = 0; return 0; }
    pthread_key_create(&key_own, 0); pthread_mutex_init(lock_parts, 0); pthread_mutex_init(lock_jobs, 0);
    pthread_cond_init(new_job, 0); pthread_cond_init(new_word, 0); pthread_cond_init(new_answer, 0);
    for (i = 0; i < ASKS; i++) {
        for (k = 0; k < sizeof sys / sizeof sys[0] && strcmp(sys[k].name, mali_asks[i].name); k++) ;
        if (k == sizeof sys / sizeof sys[0]) { gl_say("%s is missing", mali_asks[i].name); miss++; continue; }
        gl_sys[i] = sys[k].at;
        *(u32 *) (base + mali_asks[i].at) = sys[k].stack == 2 ? (u32) sys[k].at : ((u32) (sys[k].stack ? gl_way1 : gl_way0) + i * 12) | 1;
    }
    if (!miss) done = 1;
    return done > 0;
}
