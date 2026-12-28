/*
 * OpenGL ES for programs on iOS 6, drawn by the Mali-400: takes the place of what Apple's EAGLContext asks a
 * chip's plugin for. Every gl... function of iOS jumps through a table in the current context; the tables made here
 * lead to the Mali's library, or to a w_... function below where iPhone and Mali differ.
 * Pictures for the screen are drawn straight into the IOSurfaces of the program's CAEAGLLayer.
 */
#include "gl.h"
#include "eagl_table.h"
extern void *malloc(u32), *calloc(u32, u32), *realloc(void *, u32); extern void free(void *);
extern int strcmp(const char *, const char *), snprintf(char *, u32, const char *, ...), access(const char *, int);
extern u32 strlen(const char *); extern char *strstr(const char *, const char *), *getenv(const char *);
extern void *memcpy(void *, const void *, u32), *memset(void *, int, u32);
extern void *dlsym(void *, const char *), *dlopen(const char *, int);
extern int pthread_mutex_init(void *, void *), pthread_mutex_lock(void *), pthread_mutex_unlock(void *), pthread_mutexattr_init(void *), pthread_mutexattr_settype(void *, int);
extern void *CFStringCreateWithCString(void *, const char *, u32), *CFRetain(void *); extern void CFRelease(void *);
extern u32 IOSurfaceGetWidth(void *), IOSurfaceGetHeight(void *), IOSurfaceGetBytesPerRow(void *), IOSurfaceGetBytesPerRowOfPlane(void *, u32), IOSurfaceGetPlaneCount(void *); extern int IOSurfaceLock(void *, u32, u32 *), IOSurfaceUnlock(void *, u32, u32 *);
extern void *IOSurfaceGetBaseAddress(void *), *IOSurfaceGetBaseAddressOfPlane(void *, u32);

#define PLACES 330
struct attr { u32 on, size, type, norm, stride, ptr, buf; };
struct vao { u32 id, elem; struct attr a[16]; };
struct buf { struct buf *next; u32 id, size, usage, blank, at, len, by_hand; u8 *copy, *map; };
struct img { void *s; u32 img, h[24], w[32]; struct ump *u; };
struct draw { struct draw *next; struct group *g; u32 rb, wide, high; u32 *win; int keep, cur; struct img im[5]; };
struct group { struct ctx *list; u32 spare[2]; struct buf *bufs[64]; };
struct ctx {
    u32 obj, group_obj, api, flags; u32 *rend;
    u32 table[(CTX_MAGIC_AT - 0x14) / 4], magic; void *v[32];
    u32 fn[PLACES], real[PLACES], ectx, surf; struct group *g; struct ctx *next;
    struct vao v0, *vao, **vaos; u32 vao_n, abuf, fb_read, fb_draw, tex_client;
};
static u32 dpy, cfg[3], lock_all[16], places; static u16 place_at[PLACES]; static const char *place_name[PLACES]; static u32 mali[PLACES][2];
static struct draw *draws; static int trace;
#define HOLD pthread_mutex_lock(lock_all)
#define FREE_ pthread_mutex_unlock(lock_all)
#define NOW ((struct ctx *) tls()[30])
static int seek(const char *n) { u32 i; for (i = 0; i < places; i++) if (!strcmp(place_name[i], n)) return i; return -1; }
/* the Mali's own function behind a place, whatever stands before it */
#define R(n) ({ static int i_ = -1; if (i_ < 0) i_ = seek(#n); (u32 (*)()) NOW->real[i_]; })
#define E(n) ({ static u32 f_; if (!f_) f_ = (u32) gl_find(#n); (u32 (*)()) f_; })
#define F1 0x3F800000u
static u32 get(u32 what) { u32 v[4] = { 0 }; R(glGetIntegerv)(what, v); return v[0]; }

/* ---- the ways in: arguments one place on, and a stack that is even in eights ---- */
extern char gl_door[], gl_door2[], eagl_door[];
void *eagl_imp[32] __attribute__((visibility("hidden")));
__asm__(".text\n.syntax unified\n.thumb\n.fpu neon\n.align 2\n"
    ".thumb_func\n gl_door:\n .set i, 0\n .rept 330\n movw ip, #i\n b.w 1f\n .set i, i + 1\n .endr\n"
    ".thumb_func\n gl_door2:\n .set i, 0\n .rept 330\n movw ip, #i\n b.w 2f\n .set i, i + 1\n .endr\n"
    ".thumb_func\n eagl_door:\n .set i, 0\n .rept 32\n movw ip, #i\n b.w 3f\n .set i, i + 1\n .endr\n"
    ".align 2\n1: push {r4, r5, r7, lr}\n mov r4, sp\n ldr.w lr, [r0, ip, lsl #2]\n add.w ip, r4, #20\n vld1.32 {d0-d3}, [ip]\n"
    " sub.w ip, sp, #32\n bic ip, ip, #7\n mov sp, ip\n vst1.32 {d0-d3}, [ip]\n mov r0, r1\n mov r1, r2\n mov r2, r3\n ldr r3, [r4, #16]\n"
    " blx lr\n mov sp, r4\n pop {r4, r5, r7, pc}\n"
    ".align 2\n2: push {r0, r1, r2, r3}\n push.w {r4, r7, ip, lr}\n mov r4, sp\n mov r0, sp\n bic ip, r4, #7\n mov sp, ip\n bl gl_traced\n"
    " mov sp, r4\n pop.w {r4, r7, ip, lr}\n add sp, #16\n bx lr\n"
    ".align 2\n3: push {r4, r5, r7, lr}\n mov r4, sp\n ldr.w lr, 5f\n4: add lr, pc\n ldr.w lr, [lr, ip, lsl #2]\n add.w ip, r4, #16\n vld1.32 {d0-d3}, [ip]\n"
    " sub.w ip, sp, #32\n bic ip, ip, #7\n mov sp, ip\n vst1.32 {d0-d3}, [ip]\n blx lr\n mov sp, r4\n pop {r4, r5, r7, pc}\n"
    ".align 2\n5: .long eagl_imp - (4b + 4)\n");
static int count_lines;
__attribute__((used)) u32 gl_traced(u32 *f)
{
    u32 *fn = (u32 *) f[4], i = f[2], r, e = 0;

    r = ((u32 (*)()) fn[i])(f[5], f[6], f[7], f[8], f[9], f[10], f[11], f[12], f[13], f[14]);
    if (count_lines < trace) {
        if (strcmp(place_name[i], "glGetError")) e = R(glGetError)();
        if (count_lines < trace || e) gl_say("%x %s %x %x %x %x %x %x %x = %x%s%x", NOW, place_name[i], f[5], f[6], f[7], f[8], f[9], f[10], f[11], r, e ? " ERROR " : " ", e);
        count_lines++;
    }
    return r;
}

/* ---- buffers: a copy is kept where a program may look into them ---- */
static struct buf *buf_of(u32 id, int make)
{
    struct buf **p = &NOW->g->bufs[id & 63], *b;

    if (!id) return 0;
    HOLD; for (b = *p; b && b->id != id; b = b->next) ;
    if (!b && make) { b = calloc(1, sizeof *b); b->id = id; b->next = *p; *p = b; }
    FREE_; return b;
}
static struct buf *bound(u32 t, int make) { struct ctx *c = NOW; return buf_of(t == 0x8893 ? c->vao->elem : c->abuf, make); }
static u8 *copy_of(struct buf *b)
{
    if (!b->copy && b->size) { if (!b->blank) gl_say("the contents of buffer %d are not known", b->id); b->copy = calloc(1, b->size + 4); }
    return b->copy;
}
static void w_glBindBuffer(u32 t, u32 id) { struct ctx *c = NOW; if (t == 0x8893) c->vao->elem = id; else if (t == 0x8892) c->abuf = id; R(glBindBuffer)(t, id); }
static void w_glBufferData(u32 t, u32 n, const void *p, u32 use)
{
    struct buf *b = bound(t, 1);

    R(glBufferData)(t, n, p, use);
    if (!b) return;
    if (b->size != n || !p) { free(b->copy); b->copy = 0; }
    b->size = n; b->usage = use; b->blank = !p; b->map = 0;
    if (p && n && (t == 0x8893 || use != 0x88E4 || b->copy)) { if (!b->copy) b->copy = malloc(n + 4); if (b->copy) memcpy(b->copy, p, n); }
}
static void w_glBufferSubData(u32 t, u32 at, u32 n, const void *p)
{
    struct buf *b = bound(t, 0);

    R(glBufferSubData)(t, at, n, p);
    if (b && at <= b->size && n <= b->size - at && (b->copy || b->blank) && copy_of(b)) memcpy(b->copy + at, p, n);
}
static void *w_glMapBufferRangeEXT(u32 t, u32 at, u32 n, u32 how)
{
    struct buf *b = bound(t, 0);

    if (!b || at > b->size || n > b->size - at || !copy_of(b)) return 0;
    b->at = at; b->len = n; b->by_hand = how & 0x10; return b->map = b->copy + at;
}
static void *w_glMapBuffer(u32 t, u32 how) { struct buf *b = bound(t, 0); return b ? w_glMapBufferRangeEXT(t, 0, b->size, 0) : 0; }
static void w_glFlushMappedBufferRangeEXT(u32 t, u32 at, u32 n) { struct buf *b = bound(t, 0); if (b && b->map) R(glBufferSubData)(t, b->at + at, n, b->map + at); }
static u32 w_glUnmapBuffer(u32 t)
{
    struct buf *b = bound(t, 0);

    if (!b || !b->map) return 0;
    if (!b->by_hand) { if (b->len == b->size) R(glBufferData)(t, b->size, b->copy, b->usage); else R(glBufferSubData)(t, b->at, b->len, b->map); }
    b->map = 0; return 1;
}
static void w_glGetBufferPointerv(u32 t, u32 w, u32 *p) { struct buf *b = bound(t, 0); *p = b ? (u32) b->map : 0; }
static void w_glGetBufferParameteriv(u32 t, u32 w, u32 *p) { struct buf *b = bound(t, 0); if (w == 0x88BC) *p = b && b->map; else if (w == 0x88BB) *p = 0x88B9; else R(glGetBufferParameteriv)(t, w, p); }
static void w_glGetBufferSubData(u32 t, u32 at, u32 n, void *p) { struct buf *b = bound(t, 0); if (b && at + n <= b->size && copy_of(b)) memcpy(p, b->copy + at, n); }
static void w_glDeleteBuffers(int n, const u32 *id)
{
    struct ctx *c = NOW; int i, k;

    R(glDeleteBuffers)(n, id);
    for (i = 0; i < n; i++) if (id[i]) {
        struct buf **p, *b; HOLD;
        for (p = &c->g->bufs[id[i] & 63]; (b = *p) && b->id != id[i]; p = &b->next) ;
        if (b) { *p = b->next; free(b->copy); free(b); }
        FREE_;
        if (c->abuf == id[i]) c->abuf = 0;
        if (c->vao->elem == id[i]) c->vao->elem = 0;
        for (k = 0; k < 16; k++) if (c->vao->a[k].buf == id[i]) c->vao->a[k].buf = c->vao->a[k].ptr = 0;
    }
}

/* ---- where the points come from, and sets of that (vertex arrays) ---- */
static struct attr *old_kind(u32 kind)                  /* OpenGL ES 1 */
{
    struct ctx *c = NOW;
    switch (kind) { case 0x8074: return c->vao->a; case 0x8075: return c->vao->a + 1; case 0x8076: return c->vao->a + 2; case 0x8B9C: return c->vao->a + 3;
        case 0x86AD: return c->vao->a + 4; case 0x8844: return c->vao->a + 5; case 0x8078: return c->vao->a + 6 + (c->tex_client & 7); }
    return 0;
}
static void set(struct attr *a, u32 size, u32 type, u32 norm, u32 stride, u32 p) { if (a) { a->size = size; a->type = type; a->norm = norm; a->stride = stride; a->ptr = p; a->buf = NOW->abuf; } }
static void w_glVertexAttribPointer(u32 i, u32 s, u32 t, u32 n, u32 st, u32 p) { if (i < 16) set(NOW->vao->a + i, s, t, n, st, p); R(glVertexAttribPointer)(i, s, t, n, st, p); }
static void w_glEnableVertexAttribArray(u32 i) { if (i < 16) NOW->vao->a[i].on = 1; R(glEnableVertexAttribArray)(i); }
static void w_glDisableVertexAttribArray(u32 i) { if (i < 16) NOW->vao->a[i].on = 0; R(glDisableVertexAttribArray)(i); }
static void w_glVertexPointer(u32 s, u32 t, u32 st, u32 p) { set(old_kind(0x8074), s, t, 0, st, p); R(glVertexPointer)(s, t, st, p); }
static void w_glNormalPointer(u32 t, u32 st, u32 p) { set(old_kind(0x8075), 3, t, 0, st, p); R(glNormalPointer)(t, st, p); }
static void w_glColorPointer(u32 s, u32 t, u32 st, u32 p) { set(old_kind(0x8076), s, t, 0, st, p); R(glColorPointer)(s, t, st, p); }
static void w_glTexCoordPointer(u32 s, u32 t, u32 st, u32 p) { set(old_kind(0x8078), s, t, 0, st, p); R(glTexCoordPointer)(s, t, st, p); }
static void w_glPointSizePointerOES(u32 t, u32 st, u32 p) { set(old_kind(0x8B9C), 1, t, 0, st, p); R(glPointSizePointerOES)(t, st, p); }
static void w_glWeightPointerOES(u32 s, u32 t, u32 st, u32 p) { set(old_kind(0x86AD), s, t, 0, st, p); R(glWeightPointerOES)(s, t, st, p); }
static void w_glMatrixIndexPointerOES(u32 s, u32 t, u32 st, u32 p) { set(old_kind(0x8844), s, t, 0, st, p); R(glMatrixIndexPointerOES)(s, t, st, p); }
static void w_glEnableClientState(u32 k) { struct attr *a = old_kind(k); if (a) a->on = 1; R(glEnableClientState)(k); }
static void w_glDisableClientState(u32 k) { struct attr *a = old_kind(k); if (a) a->on = 0; R(glDisableClientState)(k); }
static void w_glClientActiveTexture(u32 t) { NOW->tex_client = t - 0x84C0; R(glClientActiveTexture)(t); }
static void vao_use(struct vao *n)
{
    struct ctx *c = NOW; struct vao *o = c->vao; u32 i, b = c->abuf, unit = c->tex_client; static const u16 kind[] = { 0x8074, 0x8075, 0x8076, 0x8B9C, 0x86AD, 0x8844 };

    if (n == o) return;
    for (i = 0; i < (c->api == 2 ? 16 : 14); i++) {
        struct attr *x = n->a + i, *y = o->a + i; u32 k = i < 6 ? kind[i] : 0x8078;

        if (c->api == 1 && i >= 6 && unit != i - 6 && (x->on != y->on || x->size)) { if (i - 6 >= 2 && !x->size && !x->on && !y->on) continue; unit = i - 6; R(glClientActiveTexture)(0x84C0 + unit); }
        if (x->size && (x->size != y->size || x->type != y->type || x->norm != y->norm || x->stride != y->stride || x->ptr != y->ptr || x->buf != y->buf)) {
            if (b != x->buf) R(glBindBuffer)(0x8892, b = x->buf);
            if (c->api == 2) R(glVertexAttribPointer)(i, x->size, x->type, x->norm, x->stride, x->ptr);
            else if (i == 0) R(glVertexPointer)(x->size, x->type, x->stride, x->ptr); else if (i == 1) R(glNormalPointer)(x->type, x->stride, x->ptr);
            else if (i == 2) R(glColorPointer)(x->size, x->type, x->stride, x->ptr); else if (i == 3) R(glPointSizePointerOES)(x->type, x->stride, x->ptr);
            else if (i == 4) R(glWeightPointerOES)(x->size, x->type, x->stride, x->ptr); else if (i == 5) R(glMatrixIndexPointerOES)(x->size, x->type, x->stride, x->ptr);
            else R(glTexCoordPointer)(x->size, x->type, x->stride, x->ptr);
        } else if (!x->size && y->size) { x->size = y->size; x->type = y->type; x->norm = y->norm; x->stride = y->stride; x->ptr = y->ptr; x->buf = y->buf; }   /* what the chip has now */
        if (x->on != y->on) {
            if (c->api == 2) { if (x->on) R(glEnableVertexAttribArray)(i); else R(glDisableVertexAttribArray)(i); }
            else if (x->on) R(glEnableClientState)(k); else R(glDisableClientState)(k);
        }
    }
    if (unit != c->tex_client) R(glClientActiveTexture)(0x84C0 + c->tex_client);
    if (b != c->abuf) R(glBindBuffer)(0x8892, c->abuf);
    if (n->elem != o->elem) R(glBindBuffer)(0x8893, n->elem);
    c->vao = n;
}
static struct vao *vao_of(u32 id) { struct ctx *c = NOW; return !id ? &c->v0 : id < c->vao_n ? c->vaos[id] : 0; }
static void w_glBindVertexArrayOES(u32 id) { struct vao *v = vao_of(id); if (v) vao_use(v); }
static void w_glGenVertexArraysOES(int n, u32 *id)
{
    struct ctx *c = NOW; u32 k = 1;

    while (n-- > 0) {
        while (k < c->vao_n && c->vaos[k]) k++;
        if (k >= c->vao_n) { u32 m = c->vao_n ? c->vao_n * 2 : 32; c->vaos = realloc(c->vaos, m * 4); memset(c->vaos + c->vao_n, 0, (m - c->vao_n) * 4); if (!c->vao_n) c->vaos[0] = &c->v0; c->vao_n = m; }
        c->vaos[k] = calloc(1, sizeof(struct vao)); c->vaos[k]->id = k; *id++ = k;
    }
}
static void w_glDeleteVertexArraysOES(int n, const u32 *id)
{
    struct ctx *c = NOW; struct vao *v;
    for (; n-- > 0; id++) if (*id && (v = vao_of(*id))) { if (c->vao == v) vao_use(&c->v0); c->vaos[*id] = 0; free(v); }
}
static u32 w_glIsVertexArrayOES(u32 id) { return id && vao_of(id); }

/* ---- drawing: the Mali counts points with 16 bits only ---- */
static void w_glDrawElements(u32 mode, u32 n, u32 type, u32 p)
{
    struct ctx *c = NOW; const u32 *s = (void *) p; u16 *t; u32 i, m = 0;

    if (type != 0x1405) { R(glDrawElements)(mode, n, type, p); return; }
    if (c->vao->elem) { struct buf *b = buf_of(c->vao->elem, 0); if (!b || !b->copy || p + n * 4 > b->size) return; s = (void *) (b->copy + p); }
    if (!n || !(t = malloc(n * 2))) return;
    for (i = 0; i < n; i++) { m |= s[i]; t[i] = s[i]; }
    if (m > 65535) { static int said; if (!said++) gl_say("points beyond 65535 are left out"); }
    else { if (c->vao->elem) R(glBindBuffer)(0x8893, 0); R(glDrawElements)(mode, n, 0x1403, t); if (c->vao->elem) R(glBindBuffer)(0x8893, c->vao->elem); }
    free(t);
}
static void w_glDrawRangeElements(u32 m, u32 a, u32 b, u32 n, u32 t, u32 p) { w_glDrawElements(m, n, t, p); }

/* ---- pictures on things ---- */
static u32 plain(u32 f, u32 *fmt, u32 *type)            /* a sized format as format and type */
{
    static const u16 l[][3] = { { 0x8058, 0x1908, 0x1401 }, { 0x8051, 0x1907, 0x1401 }, { 0x8056, 0x1908, 0x8033 }, { 0x8057, 0x1908, 0x8034 }, { 0x8D62, 0x1907, 0x8363 }, { 0x93A1, 0x80E1, 0x1401 },
        { 0x803C, 0x1906, 0x1401 }, { 0x8040, 0x1909, 0x1401 }, { 0x8045, 0x190A, 0x1401 }, { 0x81A5, 0x1902, 0x1403 }, { 0x81A6, 0x1902, 0x1405 }, { 0x81A7, 0x1902, 0x1405 }, { 0x88F0, 0x84F9, 0x84FA }, { 0x8229, 0x1909, 0x1401 }, { 0x822B, 0x190A, 0x1401 } }; u32 i;
    for (i = 0; i < sizeof l / 6; i++) if (l[i][0] == f) { *fmt = l[i][1]; *type = l[i][2]; return 1; }
    return 0;
}
static u32 same(u32 f) { return f == 0x1903 ? 0x1909 : f == 0x8227 ? 0x190A : f; }
static void w_glTexImage2D(u32 t, u32 l, u32 in, u32 w, u32 h, u32 b, u32 f, u32 type, const void *p) { f = same(f); R(glTexImage2D)(t, l, f, w, h, b, f, type, p); }
static void w_glTexSubImage2D(u32 t, u32 l, u32 x, u32 y, u32 w, u32 h, u32 f, u32 type, const void *p) { R(glTexSubImage2D)(t, l, x, y, w, h, same(f), type, p); }
static void w_glTexStorage2DEXT(u32 t, u32 n, u32 in, u32 w, u32 h)
{
    u32 l, f, type, k;
    if (!plain(in, &f, &type)) { gl_say("storage of kind %x is not known", in); return; }
    for (l = 0; l < n; l++) {
        if (t == 0x8513) for (k = 0; k < 6; k++) R(glTexImage2D)(0x8515 + k, l, f, w, h, 0, f, type, 0); else R(glTexImage2D)(t, l, f, w, h, 0, f, type, 0);
        w = w > 1 ? w / 2 : 1; h = h > 1 ? h / 2 : 1;
    }
}
static void *unpacked(u32 in, u32 w, u32 h, const void *p, u32 *f, u32 *type)
{
    u8 *o = malloc(w * h * 4); u32 i; u16 *s = (u16 *) o;

    if (!o || !gl_unpack(p, w, h, in & 1, o)) { free(o); return 0; }
    *f = 0x1908; *type = 0x1401;
    if (in < 0x8C02) { for (i = 0; i < w * h; i++) s[i] = (o[4 * i] & 0xF8) << 8 | (o[4 * i + 1] & 0xFC) << 3 | o[4 * i + 2] >> 3; *f = 0x1907; *type = 0x8363; }      /* no alpha: half the room */
    return o;
}
static void w_glCompressedTexImage2D(u32 t, u32 l, u32 in, u32 w, u32 h, u32 b, u32 n, const void *p)
{
    u32 f, type, a = 4; void *o;

    if (in - 0x8C00 > 3) { R(glCompressedTexImage2D)(t, l, in, w, h, b, n, p); return; }
    if (!(o = p ? unpacked(in, w, h, p, &f, &type) : 0)) return;
    R(glGetIntegerv)(0xCF5, &a); if (a != 1) R(glPixelStorei)(0xCF5, 1);
    R(glTexImage2D)(t, l, f, w, h, 0, f, type, o); if (a != 1) R(glPixelStorei)(0xCF5, a);
    free(o);
}
static void w_glCompressedTexSubImage2D(u32 t, u32 l, u32 x, u32 y, u32 w, u32 h, u32 in, u32 n, const void *p)
{
    u32 f, type, a = 4; void *o;

    if (in - 0x8C00 > 3) { R(glCompressedTexSubImage2D)(t, l, x, y, w, h, in, n, p); return; }
    if (!(o = p ? unpacked(in, w, h, p, &f, &type) : 0)) return;
    R(glGetIntegerv)(0xCF5, &a); if (a != 1) R(glPixelStorei)(0xCF5, 1);
    R(glTexSubImage2D)(t, l, x, y, w, h, f, type, o); if (a != 1) R(glPixelStorei)(0xCF5, a);
    free(o);
}
static int unknown(u32 n) { return n == 0x813D || n == 0x813C || n == 0x84FE || n == 0x85BC; }
static void w_glTexParameteri(u32 t, u32 n, u32 v) { if (!unknown(n)) R(glTexParameteri)(t, n, v); }
static void w_glTexParameterf(u32 t, u32 n, u32 v) { if (!unknown(n)) R(glTexParameterf)(t, n, v); }

/* ---- frames: iPhones know one to read from and one to draw into ---- */
static void w_glBindFramebuffer(u32 t, u32 fb) { struct ctx *c = NOW; if (t != 0x8CA9) c->fb_read = fb; if (t != 0x8CA8) { c->fb_draw = fb; R(glBindFramebuffer)(0x8D40, fb); } }
static int on(u32 t) { struct ctx *c = NOW; if (t != 0x8CA8 || c->fb_read == c->fb_draw) return 0; R(glBindFramebuffer)(0x8D40, c->fb_read); return 1; }
static void off(int o) { if (o) R(glBindFramebuffer)(0x8D40, NOW->fb_draw); }
static void w_glFramebufferRenderbuffer(u32 t, u32 a, u32 k, u32 rb) { int o = on(t); R(glFramebufferRenderbuffer)(0x8D40, a, k, rb); off(o); }
static void w_glFramebufferTexture2D(u32 t, u32 a, u32 k, u32 x, u32 l) { int o = on(t); R(glFramebufferTexture2D)(0x8D40, a, k, x, l); off(o); }
static u32 w_glCheckFramebufferStatus(u32 t) { int o = on(t); u32 r = R(glCheckFramebufferStatus)(0x8D40); off(o); if (r != 0x8CD5) gl_say("frame %d is not whole: %x", o ? NOW->fb_read : NOW->fb_draw, r); return r; }
static void w_glGetFramebufferAttachmentParameteriv(u32 t, u32 a, u32 n, u32 *v) { int o = on(t); R(glGetFramebufferAttachmentParameteriv)(0x8D40, a, n, v); off(o); }
static void w_glDiscardFramebufferEXT(u32 t, u32 n, const u32 *a) { if (t != 0x8CA8 || NOW->fb_read == NOW->fb_draw) R(glDiscardFramebufferEXT)(0x8D40, n, a); }
static void w_glCopyTexImage2D(u32 t, u32 l, u32 in, u32 x, u32 y, u32 w, u32 h, u32 b) { int o = on(0x8CA8); R(glCopyTexImage2D)(t, l, in, x, y, w, h, b); off(o); }
static void w_glCopyTexSubImage2D(u32 t, u32 l, u32 a, u32 b, u32 x, u32 y, u32 w, u32 h) { int o = on(0x8CA8); R(glCopyTexSubImage2D)(t, l, a, b, x, y, w, h); off(o); }
static void w_glReadPixels(u32 x, u32 y, u32 w, u32 h, u32 f, u32 type, u32 *p)
{
    int o = on(0x8CA8); u32 i;

    if (f != 0x80E1) R(glReadPixels)(x, y, w, h, f, type, p);
    else { R(glReadPixels)(x, y, w, h, 0x1908, 0x1401, p); for (i = 0; i < w * h; i++) p[i] = (p[i] & 0xFF00FF00) | (p[i] >> 16 & 255) | (p[i] & 255) << 16; }
    off(o);
}
static void w_glDeleteFramebuffers(int n, const u32 *id) { struct ctx *c = NOW; int i; R(glDeleteFramebuffers)(n, id); for (i = 0; i < n; i++) { if (id[i] == c->fb_read) c->fb_read = 0; if (id[i] == c->fb_draw) c->fb_draw = 0; } }
static void w_glRenderbufferStorage(u32 t, u32 f, u32 w, u32 h)
{
    if (f == 0x81A7) f = 0x81A6;
    R(glRenderbufferStorage)(t, f == 0x1908 ? 0x8058 : f, w, h);
}
static void w_glRenderbufferStorageMultisampleAPPLE(u32 t, u32 n, u32 f, u32 w, u32 h) { w_glRenderbufferStorage(t, f, w, h); }
static struct draw *draw_of(u32 rb) { struct draw *d; struct group *g = NOW->g; HOLD; for (d = draws; d && (d->g != g || d->rb != rb); d = d->next) ; FREE_; return d; }
static void w_glResolveMultisampleFramebufferAPPLE(void)
{
    u32 kind = 0, rb = 0, y, w, h; struct draw *d; static u32 *line; static u32 room;

    R(glGetFramebufferAttachmentParameteriv)(0x8D40, 0x8CE0, 0x8CD0, &kind); R(glGetFramebufferAttachmentParameteriv)(0x8D40, 0x8CE0, 0x8CD1, &rb);
    if (kind != 0x8D41 || !(d = draw_of(rb))) { static int said; if (!said++) gl_say("resolving into %x %d is not known", kind, rb); return; }
    w = d->wide; h = d->high; if (room < w * h * 4) line = realloc(line, room = w * h * 4);
    { u32 a = get(0xD05), p; u8 *at = (u8 *) d->im[d->cur].h[7]; p = d->im[d->cur].w[10] * 4;
      if (a != 4) R(glPixelStorei)(0xD05, 4);
      R(glFinish)(); w_glReadPixels(0, 0, w, h, 0x80E1, 0x1401, line); for (y = 0; y < h; y++) memcpy(at + y * p, line + y * w, w * 4);
      if (a != 4) R(glPixelStorei)(0xD05, a); }
}

/* ---- questions ---- */
static void w_glGetIntegerv(u32 n, u32 *v)
{
    struct ctx *c = NOW;

    switch (n) {
    case 0x85B5: *v = c->vao->id; return;
    case 0x8CAA: *v = c->fb_read; return;
    case 0x8D57: *v = 4; return;
    case 0x8894: *v = c->abuf; return;
    case 0x8895: *v = c->vao->elem; return;
    case 0x86A2: R(glGetIntegerv)(n, v); *v += 4; return;
    case 0x86A3: { u32 k = get(0x86A2), i; R(glGetIntegerv)(n, v); for (i = 0; i < 4; i++) v[k + i] = 0x8C00 + i; return; }
    }
    R(glGetIntegerv)(n, v);
}
static const char *w_glGetString(u32 n)
{
    static char *all[3]; u32 a = NOW->api;

    switch (n) {
    case 0x1F00: return "Imagination Technologies";
    case 0x1F01: return "PowerVR SGX 535";
    case 0x1F02: return a == 1 ? "OpenGL ES-CM 1.1 IMGSGX535-63.24" : "OpenGL ES 2.0 IMGSGX535-63.24";
    case 0x8B8C: return "OpenGL ES GLSL ES 1.00";
    case 0x1F03:
        if (!all[a]) {
            const char *m = (void *) R(glGetString)(n), *e = "GL_IMG_texture_compression_pvrtc GL_IMG_read_format GL_EXT_shader_framebuffer_fetch GL_APPLE_texture_format_BGRA8888 GL_APPLE_framebuffer_multisample GL_APPLE_texture_2D_limited_npot GL_OES_mapbuffer GL_OES_vertex_array_object GL_EXT_map_buffer_range GL_EXT_texture_storage GL_EXT_debug_marker GL_EXT_debug_label ";
            char *s = malloc(strlen(m) + strlen(e) + 8); snprintf(s, strlen(m) + strlen(e) + 2, "%s%s", e, m); all[a] = s;
        }
        return all[a];
    }
    return (void *) R(glGetString)(n);
}

extern int strncmp(const char *, const char *, u32);
/* ---- programs for the chip ---- */
static void w_glCompileShader(u32 s)
{
    u32 ok = 0, kind = 0, n = 0, reads = 0; char *t, l[400] = "", *p; const char *q[2];

    R(glCompileShader)(s); R(glGetShaderiv)(s, 0x8B81, &ok); if (ok) return;
    R(glGetShaderInfoLog)(s, 399, 0, l); gl_say("shader %d: %s", s, l);
    R(glGetShaderiv)(s, 0x8B4F, &kind); R(glGetShaderiv)(s, 0x8B88, &n);
    if (kind != 0x8B30 || !n || !(t = malloc(n + 60))) return;
    R(glGetShaderSource)(s, n, 0, t);
    /* reading the pixel that is there already: the same thing under ARM's name; both new words are shorter */
    for (p = t; (p = strstr(p, "GL_EXT_shader_framebuffer_fetch")); ) {      /* and its line has to be the first one */
        char *l = p; while (l > t && l[-1] != '\n') l--;
        memcpy(p, "GL_ARM_framebuffer_read        ", 31); reads = 1;
        while (*l == ' ' || *l == '\t') l++;
        if (!strncmp(l, "#extension", 10)) while (*l && *l != '\n') *l++ = ' ';
    }
    for (p = t; (p = strstr(p, "gl_LastFragData")); ) {
        char *e = p + 15; while (*e && *e != ']') e++;
        memcpy(p, "gl_FBColor     ", 15); if (*e) memset(p + 15, ' ', (u32) (e + 1 - p - 15));
    }
    if (!strstr(t, "#version")) {               /* the pixel cores have no high precision */
        q[0] = reads ? "#extension GL_ARM_framebuffer_read : enable\n#define highp mediump\n" : "#define highp mediump\n"; q[1] = t; R(glShaderSource)(s, 2, q, 0); R(glCompileShader)(s); R(glGetShaderiv)(s, 0x8B81, &ok); if (!ok) { l[0] = 0; R(glGetShaderInfoLog)(s, 399, 0, l); } gl_say("with medium precision: %d %s", ok, ok ? "" : l);
        if (!ok) for (p = t; *p; ) { char *e = p; while (*e && *e != '\n' && e - p < 300) e++; n = *e; *e = 0; gl_say("| %s", p); *e = n; p = e + (*e == '\n'); }
    }
    free(t);
}
static void w_glLinkProgram(u32 p) { u32 ok = 0; char l[400] = ""; R(glLinkProgram)(p); R(glGetProgramiv)(p, 0x8B82, &ok); if (!ok) { R(glGetProgramInfoLog)(p, 399, 0, l); gl_say("program %d does not join: %s", p, l); } }
static void w_glDeleteShader(u32 h) { if (R(glIsShader)(h)) R(glDeleteShader)(h); else ((u32 (*)()) E(glDeleteProgram))(h); }
#define WITH(p, x) u32 o = get(0x8B8D); if (o != p) R(glUseProgram)(p); x; if (o != p) R(glUseProgram)(o);
#define PU(n) static void w_glProgramUniform##n##EXT(u32 p, u32 a, u32 b, u32 c, u32 d, u32 e) { WITH(p, R(glUniform##n)(a, b, c, d, e)) }
PU(1i) PU(2i) PU(3i) PU(4i) PU(1f) PU(2f) PU(3f) PU(4f) PU(1iv) PU(2iv) PU(3iv) PU(4iv) PU(1fv) PU(2fv) PU(3fv) PU(4fv) PU(Matrix2fv) PU(Matrix3fv) PU(Matrix4fv)

/* ---- waiting: here everything is done at once ---- */
static u32 names = 1;
static void gen(int n, u32 *id) { while (n-- > 0) *id++ = __atomic_fetch_add(&names, 1, __ATOMIC_RELAXED); }
static void nothing(void) { }
static u32 yes(u32 x) { return x != 0; }
static u32 done1(void) { R(glFinish)(); return 1; }
static u32 sync(void) { R(glFlush)(); return __atomic_fetch_add(&names, 1, __ATOMIC_RELAXED); }
static u32 waited(void) { R(glFinish)(); return 0x911A; }
static void sync_get(u32 s, u32 what, u32 n, u32 *len, u32 *v) { if (len) *len = 1; if (n) *v = what == 0x9112 ? 0x9116 : what == 0x9114 ? 0x9119 : what == 0x9113 ? 0x9117 : 0; }
static void query(u32 id, u32 what, u32 *v) { *v = 1; }
static void w_glGetInteger64vAPPLE(u32 n, u32 *v) { v[1] = 0; w_glGetIntegerv(n, v); }

static void w_glDeleteRenderbuffers(int n, const u32 *id);
#define W(n) { #n, w_##n },
static const struct { const char *name; void *at; } own[] = {
    W(glBindBuffer) W(glBufferData) W(glBufferSubData) W(glMapBufferRangeEXT) W(glMapBuffer) W(glFlushMappedBufferRangeEXT) W(glUnmapBuffer) W(glGetBufferPointerv) W(glGetBufferParameteriv)
    W(glGetBufferSubData) W(glDeleteBuffers) W(glVertexAttribPointer) W(glEnableVertexAttribArray) W(glDisableVertexAttribArray) W(glVertexPointer) W(glNormalPointer) W(glColorPointer) W(glTexCoordPointer)
    W(glPointSizePointerOES) W(glWeightPointerOES) W(glMatrixIndexPointerOES) W(glEnableClientState) W(glDisableClientState) W(glClientActiveTexture) W(glBindVertexArrayOES) W(glGenVertexArraysOES)
    W(glDeleteVertexArraysOES) W(glIsVertexArrayOES) W(glDrawElements) W(glDrawRangeElements) W(glTexImage2D) W(glTexSubImage2D) W(glTexStorage2DEXT) W(glCompressedTexImage2D) W(glCompressedTexSubImage2D)
    W(glTexParameteri) W(glTexParameterf) W(glBindFramebuffer) W(glFramebufferRenderbuffer) W(glFramebufferTexture2D) W(glCheckFramebufferStatus) W(glGetFramebufferAttachmentParameteriv) W(glDiscardFramebufferEXT)
    W(glCopyTexImage2D) W(glCopyTexSubImage2D) W(glReadPixels) W(glDeleteFramebuffers) W(glRenderbufferStorage) W(glRenderbufferStorageMultisampleAPPLE) W(glResolveMultisampleFramebufferAPPLE)
    W(glGetIntegerv) W(glGetString) W(glCompileShader) W(glLinkProgram) W(glDeleteShader) W(glDeleteRenderbuffers) W(glGetInteger64vAPPLE)
    W(glProgramUniform1iEXT) W(glProgramUniform2iEXT) W(glProgramUniform3iEXT) W(glProgramUniform4iEXT) W(glProgramUniform1fEXT) W(glProgramUniform2fEXT) W(glProgramUniform3fEXT) W(glProgramUniform4fEXT)
    W(glProgramUniform1ivEXT) W(glProgramUniform2ivEXT) W(glProgramUniform3ivEXT) W(glProgramUniform4ivEXT) W(glProgramUniform1fvEXT) W(glProgramUniform2fvEXT) W(glProgramUniform3fvEXT) W(glProgramUniform4fvEXT)
    W(glProgramUniformMatrix2fvEXT) W(glProgramUniformMatrix3fvEXT) W(glProgramUniformMatrix4fvEXT)
    { "glGenQueriesEXT", gen }, { "glIsQueryEXT", yes }, { "glGetQueryObjectivEXT", query }, { "glGetQueryObjectuivEXT", query }, { "glGenFencesAPPLE", gen }, { "glIsFenceAPPLE", yes },
    { "glTestFenceAPPLE", done1 }, { "glFinishFenceAPPLE", done1 }, { "glTestObjectAPPLE", done1 }, { "glFinishObjectAPPLE", done1 }, { "glFenceSyncAPPLE", sync }, { "glIsSyncAPPLE", yes },
    { "glClientWaitSyncAPPLE", waited }, { "glWaitSyncAPPLE", waited }, { "glGetSyncivAPPLE", sync_get }, { "glGenProgramPipelinesEXT", gen }, { "glIsProgramPipelineEXT", yes },
};

/* ---- start ---- */
static void put_places(void)
{
    u32 i, k, a;

    for (i = 0; i < sizeof gl_places / sizeof gl_places[0]; i++) {
        if (places && place_at[places - 1] == gl_places[i].at) k = places - 1;
        else { k = places++; place_at[k] = gl_places[i].at; }
        a = strlen(gl_places[i].name); a = a > 3 && !strcmp(gl_places[i].name + a - 3, "OES");
        if (!place_name[k] || (!a && strcmp(gl_places[i].name, "glDeleteProgram"))) place_name[k] = gl_places[i].name;
    }
    for (k = 0; k < places; k++) {
        char n[80]; u32 p = (u32) gl_find(place_name[k]), o; snprintf(n, sizeof n, "%sOES", place_name[k]); o = (u32) gl_find(n);
        mali[k][0] = o ? o : p; mali[k][1] = p ? p : o;
    }
}
static int begin(void)
{
    static int state; u32 a = 0, b = 0, n = 0; char at[32];
    static const u32 want[] = { 0x3033, 1, 0x3040, 5, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3025, 16, 0x3038 };

    if (state) return state > 0;
    state = -1; pthread_mutexattr_init(at); pthread_mutexattr_settype(at, 2); pthread_mutex_init(lock_all, at);
    if (!access("/private/var/mobile/gl.trace", 0)) trace = 6000, gl_talk = 1;
    if (!gl_load()) return 0;
    dpy = E(eglGetDisplay)(0);
    if (!E(eglInitialize)(dpy, &a, &b)) { gl_say("the display does not start: %x", E(eglGetError)()); return 0; }
    E(eglBindAPI)(0x30A0);
    if (!E(eglChooseConfig)(dpy, want, cfg, 1, &n) || !n) { gl_say("no configuration: %x", E(eglGetError)()); return 0; }
    put_places(); gl_say("OpenGL ES is ready, %d places", places); state = 1;
    return 1;
}

/* ---- Objective-C ---- */
static void *(*msg)(), *(*sel)(const char *), *(*cls)(const char *); static void *C_ctx, *C_group; static void (*root_gone)(void *, void *);
#define M(o, n, ...) ({ static void *s_; if (!s_) s_ = sel(n); msg(o, s_, ##__VA_ARGS__); })
#define PRIV(o) (((struct ctx **) (o))[1])
static struct group *group_of(u32 *o) { if (!o[1]) o[1] = (u32) calloc(1, sizeof(struct group)); return (struct group *) o[1]; }
static struct ctx *enter(struct ctx *c) { struct ctx *o = NOW; tls()[30] = (u32) c; return o; }

static struct ctx *ctx_make(u32 api, struct group *g)
{
    struct ctx *c = calloc(1, sizeof *c), *o; u32 i, k, share = g->list ? g->list->ectx : g->spare[0];
    const u32 attr[] = { 0x3098, api, 0x3038 }, small[] = { 0x3057, 16, 0x3056, 16, 0x3038 };

    if (!c) return 0;
    c->magic = CTX_MAGIC; c->api = api; c->g = g; c->rend = c->fn; c->vao = &c->v0;
    for (i = 0; i < places; i++) c->real[i] = c->fn[i] = mali[i][api - 1] ? mali[i][api - 1] : (u32) nothing;
    for (i = 0; i < sizeof own / sizeof own[0]; i++) {
        k = seek(own[i].name); if (k == ~0u) { gl_say("no place for %s", own[i].name); continue; }
        c->fn[k] = (u32) own[i].at;
    }
    for (i = 0; i < places; i++) ((u32 *) c)[place_at[i] / 4] = ((u32) (trace ? gl_door2 : gl_door) + 8 * i) | 1;
    memcpy((u8 *) c + 0xE5C, (u8 *) c + 0x14, 0xE48);
    o = enter(c);
    E(eglBindAPI)(0x30A0); c->ectx = E(eglCreateContext)(dpy, cfg[0], share, attr);
    if (c->ectx) c->surf = E(eglCreatePbufferSurface)(dpy, cfg[0], small);
    if (!c->surf || !E(eglMakeCurrent)(dpy, c->surf, c->surf, c->ectx)) {
        gl_say("no context for OpenGL ES %d (shared %x): %x", api, share, E(eglGetError)()); if (c->ectx) E(eglDestroyContext)(dpy, c->ectx); enter(o); free(c); return 0;
    }
    enter(o); c->next = g->list; g->list = c;
    gl_say("context %x, OpenGL ES %d, group %x, %u KB in use", c, api, g, gl_bytes / 1024);
    return c;
}
static void *make(void *self, u32 api, u32 *go)
{
    struct ctx *c = 0;

    if (begin() && (api == 1 || api == 2)) {
        HOLD; if (go) M(go, "retain"); else go = M(C_group, "alloc");
        c = ctx_make(api, group_of(go));
        if (c) { c->obj = (u32) self; c->group_obj = (u32) go; PRIV(self) = c; } else M(go, "release");
        FREE_;
    }
    if (c) return self;
    gl_say("asked for OpenGL ES %d: no", api); M(self, "release"); return 0;
}
static void *i_api(void *s, void *q, u32 api) { return make(s, api, 0); }
static void *i_compute(void *s, void *q, u32 api, int x) { return make(s, api, 0); }
static void *i_share(void *s, void *q, u32 api, u32 *g) { return make(s, api, g); }
static void *i_props(void *s, void *q, u32 api, void *p) { static void *k; if (!k) k = CFStringCreateWithCString(0, "EAGLContextPropertySharegroup", 0x600); return make(s, api, p ? M(p, "objectForKey:", k) : 0); }

static void img_gone(struct img *m) { if (!m->s) return; E(eglDestroyImageKHR)(dpy, m->img); ump_drop(m->u); CFRelease(m->s); memset(m, 0, sizeof *m); }
static void drained(void);
static void images_gone(struct draw *d, int but) { int i; for (i = 0; i < 5; i++) if (i != but) img_gone(d->im + i); }
static void draw_gone(struct draw *d)                   /* inside a context of its group */
{
    struct draw **p; HOLD; for (p = &draws; *p && *p != d; p = &(*p)->next) ; if (*p) *p = d->next; FREE_;
    drained(); R(glFinish)(); images_gone(d, -1); if (d->win) ((void (*)(void *)) d->win[2])(d->win);
    free(d);
}
static void w_glDeleteRenderbuffers(int n, const u32 *id) { int i; struct draw *d; R(glDeleteRenderbuffers)(n, id); for (i = 0; i < n; i++) if (id[i] && (d = draw_of(id[i]))) draw_gone(d); }

static void ctx_gone(struct ctx *c)
{
    struct group *g = c->g; struct ctx **p, *o = enter(c); u32 i;

    HOLD; for (p = &g->list; *p && *p != c; p = &(*p)->next) ; if (*p) *p = c->next;
    drained(); R(glFinish)(); E(eglMakeCurrent)(dpy, 0, 0, 0); E(eglDestroySurface)(dpy, c->surf);
    if (g->list) E(eglDestroyContext)(dpy, c->ectx);
    else { if (g->spare[0]) E(eglDestroyContext)(dpy, g->spare[0]); g->spare[0] = c->ectx; }        /* the group's things live on with it */
    enter(o == c ? 0 : o); FREE_;
    for (i = 1; i < c->vao_n; i++) free(c->vaos[i]);
    free(c->vaos); gl_say("context %x is gone", c); free(c);
}
static void i_gone(void *s, void *q)
{
    struct ctx *c = PRIV(s);
    if (c) { void *g = (void *) c->group_obj; PRIV(s) = 0; ctx_gone(c); M(g, "release"); }
    root_gone(s, q);
}
static void i_group_gone(u32 *s, void *q)
{
    struct group *g = (void *) s[1]; int i; struct buf *b; struct draw *d;

    if (g) {
        drained(); for (HOLD, d = draws; d; ) if (d->g == g) { struct draw *n = d->next, **p; for (p = &draws; *p != d; p = &(*p)->next) ; *p = n; images_gone(d, -1); if (d->win) ((void (*)(void *)) d->win[2])(d->win); free(d); d = n; } else d = d->next;
        FREE_; if (g->spare[0]) E(eglDestroyContext)(dpy, g->spare[0]);
        for (i = 0; i < 64; i++) while ((b = g->bufs[i])) { g->bufs[i] = b->next; free(b->copy); free(b); }
        free(g); s[1] = 0;
    }
    root_gone(s, q);
}
static int i_current(void *k, void *q, void *o)
{
    struct ctx *n = o ? PRIV(o) : 0, *c = NOW;

    if (o && !n) return 0;
    if (c == n) return 1;
    if (o) M(o, "retain");
    if (c) R(glFlush)();
    enter(n); if (c) M((void *) c->obj, "release");
    return 1;
}
static u32 no_turns(void *user, u32 w, u32 h, u32 flags) { return 0; }

/*
 * A finished picture is shown by a thread of its own. The program goes on with the next one while the Mali draws;
 * waiting for the end of each picture cost half of the pictures, as the work and the wait together were a little
 * longer than one turn of the screen. At most one picture is under way: the layer has three, one of them on the
 * screen and one asked for next.
 */
extern int pthread_create(void *, void *, void *(*)(void *), void *), pthread_detach(void *), pthread_cond_init(void *, void *), pthread_cond_wait(void *, void *), pthread_cond_broadcast(void *);
extern int pthread_setschedparam(void *, int, const int *); extern void *pthread_self(void);
static u32 show_lock[16], show_news[16]; static struct { u32 *win, buf, sync; } under_way; static int show_works; static u32 late;
static int can_flip(u32 *win);
/* the library wants a stack that is even in eights, and long numbers in even places */
__attribute__((naked, noinline)) static u32 even_call(u32 (*f)(), u32 a, u32 b, u32 c, u32 d, u32 e, u32 g)
{
    __asm__("push {r4, r5, r7, lr}\n mov r4, sp\n mov ip, r0\n mov r0, r1\n mov r1, r2\n mov r2, r3\n ldr r3, [r4, #16]\n"
            " ldrd r5, lr, [r4, #20]\n sub sp, #24\n mov r7, sp\n bic r7, r7, #7\n mov sp, r7\n strd r5, lr, [sp]\n blx ip\n mov sp, r4\n pop {r4, r5, r7, pc}");
}
static void *shows(void *x)
{
    int how[8] = { 47 }; u32 *win, buf, sync, now;

    pthread_setschedparam(pthread_self(), 1, how);
    pthread_mutex_lock(show_lock);
    for (;;) {
        while (!under_way.win) pthread_cond_wait(show_news, show_lock);
        win = under_way.win; buf = under_way.buf; sync = under_way.sync;
        pthread_mutex_unlock(show_lock);
        if (even_call(E(eglClientWaitSyncKHR), dpy, sync, 0, 0, 300000000, 0) != 0x30F6 && late++ < 10) gl_say("a picture is late: %x", even_call(E(eglGetError), 0, 0, 0, 0, 0, 0));
        even_call(E(eglDestroySyncKHR), dpy, sync, 0, 0, 0, 0);
        pthread_mutex_lock(show_lock);
        now = win[0x4C / 4]; win[0x4C / 4] = buf;       /* the window shows what it takes for the current one */
        ((int (*)(void *, u32)) win[4])(win, can_flip(win));
        win[0x4C / 4] = now;
        M(cls("CATransaction"), "flush");
        under_way.win = 0; pthread_cond_broadcast(show_news);
    }
    return 0;
}
static void drained(void) { if (show_works) { pthread_mutex_lock(show_lock); while (under_way.win) pthread_cond_wait(show_news, show_lock); pthread_mutex_unlock(show_lock); } }

/* The next picture of the layer becomes what the renderbuffer draws into. */
static int next(struct draw *d)
{
    void *s; int i, free_ = -1; struct img *m; u32 size;

    ((u32 (*)(void *)) d->win[6])(d->win); s = ((void *(*)(void *)) d->win[3])(d->win);
    if (!s) { static int said; if (said++ < 5) gl_say("the layer gives no picture"); return 0; }
    for (i = 0; i < 5; i++) { if (d->im[i].s == s) break; if (!d->im[i].s) free_ = i; }
    if (i == 5) {
        if (free_ < 0) { free_ = (d->cur + 1) % 5; R(glFinish)(); img_gone(d->im + free_); }
        m = d->im + (i = free_); IOSurfaceLock(s, 0, 0); m->h[7] = (u32) IOSurfaceGetBaseAddress(s); IOSurfaceUnlock(s, 0, 0);
        d->wide = IOSurfaceGetWidth(s); d->high = IOSurfaceGetHeight(s); size = IOSurfaceGetBytesPerRow(s) * d->high;
        memset((void *) m->h[7], 0, size); m->u = ump_make((void *) m->h[7], size);
        m->h[0] = 12; m->h[1] = 1; m->h[2] = 16; m->h[4] = 0x3141592; m->h[5] = 2; m->h[6] = size; m->h[12] = (u32) m->u;
        m->w[0] = 0x5F626672; m->w[1] = 96; m->w[6] = m->w[7] = (u32) nothing; m->w[8] = d->wide; m->w[9] = d->high; m->w[10] = IOSurfaceGetBytesPerRow(s) / 4; m->w[11] = 5; m->w[12] = 0x300; m->w[15] = (u32) m->h;
        m->img = E(eglCreateImageKHR)(dpy, 0, 0x3140, m->w, 0);
        gl_say("picture %d of the layer: %dx%d, row %d, at %x, image %x", i, d->wide, d->high, m->w[10], m->h[7], m->img);
        if (!m->img) { gl_say("no image: %x", E(eglGetError)()); ump_drop(m->u); memset(m, 0, sizeof *m); return 0; }
        m->s = CFRetain(s);
    }
    if (d->keep && d->cur >= 0 && d->cur != i && d->im[d->cur].s) memcpy((void *) d->im[i].h[7], (void *) d->im[d->cur].h[7], d->im[i].h[6]);
    d->cur = i;
    E(glEGLImageTargetRenderbufferStorageOES)(0x8D41, d->im[i].img);
    return 1;
}
static int i_storage(void *self, void *q, u32 target, void *layer)
{
    struct ctx *c = PRIV(self), *o; struct draw *d, *x; u32 rb, *win, cb[4] = { 0, 0, 0, (u32) no_turns }; int ok = 0, i; void *p; static void *k; struct img old[5];

    if (!c) return 0;
    drained(); o = enter(c); rb = get(0x8CA7);
    if (!rb) { gl_say("no renderbuffer is bound"); goto out; }
    d = draw_of(rb);
    if (!layer) { R(glRenderbufferStorage)(0x8D41, 0x8D62, 1, 1); if (d) draw_gone(d); ok = 1; goto out; }
    win = M(layer, "nativeWindow"); if (!win) { gl_say("the layer has no window"); goto out; }
    for (x = draws; x && x->win != win; x = x->next) ;
    if (x && x != d) { x->win = 0; }                    /* another renderbuffer had this layer */
    if (d && d->win && d->win != win) ((void (*)(void *)) d->win[2])(d->win);
    if (!d) { d = calloc(1, sizeof *d); d->g = c->g; d->rb = rb; HOLD; d->next = draws; draws = d; FREE_; }
    R(glFinish)(); memcpy(old, d->im, sizeof old); memset(d->im, 0, sizeof d->im); d->cur = -1; d->win = win;
    if (!k) k = CFStringCreateWithCString(0, "EAGLDrawablePropertyRetained", 0x600);
    p = M(layer, "drawableProperties"); p = p ? M(p, "objectForKey:", k) : 0; d->keep = p && M(p, "boolValue") && ((u32) M(p, "boolValue") & 255);
    if (!((int (*)(void *, u32, u32 *)) win[1])(win, 0x42475241, cb)) { ((void (*)(void *)) win[2])(win); if (!((int (*)(void *, u32, u32 *)) win[1])(win, 0x42475241, cb)) gl_say("the layer's window does not open"); }
    ok = next(d); gl_say("layer %x is %dx%d, kept %d: %d, error %x", layer, win[0x54 / 4], win[0x58 / 4], d->keep, ok, R(glGetError)());
    for (i = 0; i < 5; i++) img_gone(old + i);
out:
    enter(o); return ok;
}
/*
 * OpenGL's first row is the lowest one. The screen can turn a picture over when it carries the mark 8 ("flipped"), which the
 * layer's window never sets; the mark it sets for a wish of 1, which nobody else has here, is changed to that one.
 */
extern int vm_protect(u32, u32, u32, int, int); extern unsigned mach_task_self_; extern void sys_icache_invalidate(void *, u32), sys_dcache_flush(void *, u32);
static int can_flip(u32 *win)
{
    static int state; u16 *i = (u16 *) ((win[4] & ~1u) + 0x96); u32 page = (u32) i & ~4095u;

    if (state) return state > 0;
    state = -1;
    if (i[0] == 0xF040 && i[1] == 0x0310 && !vm_protect(mach_task_self_, page, 4096, 0, 0x13)) {
        i[1] = 0x0308; sys_dcache_flush(i, 4); sys_icache_invalidate(i, 4); vm_protect(mach_task_self_, page, 4096, 0, 5); state = 1;
    }
    gl_say("pictures can be turned over: %d (%x %x)", state, i[0], i[1]);
    return state > 0;
}
extern u64 mach_absolute_time(void); extern int mach_timebase_info(u32 *);
static u32 us(u64 a) { static u32 t[2]; if (!t[0]) mach_timebase_info(t); return (u32) ((mach_absolute_time() - a) * t[0] / t[1] / 1000); }
static int i_show(void *self, void *q, u32 target)
{
    struct ctx *c = PRIV(self), *o; struct draw *d; int ok = 0;

    if (!c) return 0;
    o = enter(c); d = draw_of(get(0x8CA7));
    if (d && d->win) {
        static u32 n, t_draw, t_wait; static u64 from; u64 t = mach_absolute_time(); u32 sync = 0;
        static int tried; u32 th;
        if (!tried) { tried = 1; pthread_mutex_init(show_lock, 0); pthread_cond_init(show_news, 0); if (access("/private/var/mobile/gl.wait", 0) && !pthread_create(&th, 0, shows, 0)) { pthread_detach((void *) th); show_works = 1; } }
        if (show_works && !d->keep && d->win[0x4C / 4]) sync = E(eglCreateSyncKHR)(dpy, 0x30F9, 0);
        if (sync) {
            R(glFlush)();
            pthread_mutex_lock(show_lock);
            while (under_way.win) pthread_cond_wait(show_news, show_lock);
            t_draw += us(t); t = mach_absolute_time();
            under_way.buf = d->win[0x4C / 4]; under_way.sync = sync; under_way.win = d->win; d->win[0x4C / 4] = 0;
            pthread_cond_broadcast(show_news);
            next(d); pthread_mutex_unlock(show_lock);
        } else {
            drained(); R(glFinish)(); t_draw += us(t); t = mach_absolute_time();
            if (d->win[0x4C / 4]) ((int (*)(void *, u32)) d->win[4])(d->win, can_flip(d->win));
            next(d);
        }
        ok = 1; t_wait += us(t);
        if (!(++n % 300)) { gl_say("300 pictures in %u ms: %u ms for the chip, %u ms for the screen, %u KB", us(from) / 1000, t_draw / 1000, t_wait / 1000, gl_bytes / 1024); t_draw = t_wait = 0; from = mach_absolute_time(); }
        if (n == 1) from = mach_absolute_time();
    } else gl_say("nothing to show");
    enter(o); return ok;
}
static int i_attach(void *s, void *q, u32 a, void *surf, int inv) { gl_say("attachImage is not known"); return 0; }
static int i_teximage(void *self, void *q, void *s, u32 target, u32 in, u32 w, u32 h, u32 f, u32 type, u32 plane, int inv)
{
    struct ctx *c = PRIV(self), *o; u32 row, bytes, y; u8 *p, *t;

    if (!c || !s) return 0;
    o = enter(c); f = same(f); bytes = type != 0x1401 ? 2 : f == 0x1909 || f == 0x1906 ? 1 : f == 0x190A ? 2 : f == 0x1907 ? 3 : 4;
    IOSurfaceLock(s, 1, 0); if (IOSurfaceGetPlaneCount(s)) p = IOSurfaceGetBaseAddressOfPlane(s, plane), row = IOSurfaceGetBytesPerRowOfPlane(s, plane); else p = IOSurfaceGetBaseAddress(s), row = IOSurfaceGetBytesPerRow(s);
    t = p; if (row != w * bytes) { t = malloc(w * h * bytes); for (y = 0; y < h; y++) memcpy(t + y * w * bytes, p + y * row, w * bytes); }
    y = get(0xCF5); if (y != 1) R(glPixelStorei)(0xCF5, 1);
    R(glTexImage2D)(target, 0, f, w, h, 0, f, type, t); if (y != 1) R(glPixelStorei)(0xCF5, y);
    if (t != p) free(t);
    IOSurfaceUnlock(s, 1, 0); enter(o); return 1;
}
static int i_yes(void *s) { return 1; }
static int i_no(void *s) { return 0; }

static void put(void *k, const char *n, void *f, int stat)
{
    static int i; static void *(*gi)(void *, void *), *(*gc)(void *, void *), *(*si)(void *, void *); void *m, *o;

    if (!si) { o = dlopen("/usr/lib/libobjc.A.dylib", 2); gi = dlsym(o, "class_getInstanceMethod"); gc = dlsym(o, "class_getClassMethod"); si = dlsym(o, "method_setImplementation"); }
    m = (stat ? gc : gi)(k, sel(n)); if (!m) { gl_say("no method %s", n); return; }
    eagl_imp[i] = f; si(m, (void *) (((u32) eagl_door + 8 * i++) | 1));
}
extern void *CFBundleGetMainBundle(void), *CFBundleGetIdentifier(void *); extern u8 CFStringGetCString(void *, char *, u32, u32); 
/* Apple's own programs do without OpenGL on this phone and draw as before; only the maps cannot. */
static int wanted(void)
{
    char id[200] = ""; void *b = CFBundleGetMainBundle(), *s = b ? CFBundleGetIdentifier(b) : 0;

    if (getenv("GLHERE")) return 1;
    if (!s || !CFStringGetCString(s, id, sizeof id, 0x600)) return 0;
    return strncmp(id, "com.apple.", 10) || !strcmp(id, "com.apple.Maps");
}
__attribute__((constructor)) static void install(void)
{
    void *o = dlopen("/usr/lib/libobjc.A.dylib", 2), *(*imp)(void *, void *);

    if (!wanted()) return;
    msg = dlsym(o, "objc_msgSend"); sel = dlsym(o, "sel_registerName"); cls = dlsym(o, "objc_getClass"); imp = dlsym(o, "class_getMethodImplementation");
    C_ctx = cls("EAGLContext"); C_group = cls("EAGLSharegroup"); if (!C_ctx || !C_group) return;
    root_gone = imp(cls("NSObject"), sel("dealloc"));
    put(C_ctx, "initWithAPI:", i_api, 0); put(C_ctx, "initWithAPI:sharedWithCompute:", i_compute, 0); put(C_ctx, "initWithAPI:sharegroup:", i_share, 0); put(C_ctx, "initWithAPI:properties:", i_props, 0);
    put(C_ctx, "dealloc", i_gone, 0); put(C_group, "dealloc", i_group_gone, 0); put(C_ctx, "setCurrentContext:", i_current, 1);
    put(C_ctx, "renderbufferStorage:fromDrawable:", i_storage, 0); put(C_ctx, "presentRenderbuffer:", i_show, 0); put(C_ctx, "attachImage:toCoreSurface:invertedRender:", i_attach, 0);
    put(C_ctx, "texImageIOSurface:target:internalFormat:width:height:format:type:plane:invert:", i_teximage, 0);
    put(C_ctx, "setParameter:to:", i_yes, 0); put(C_ctx, "getParameter:to:", i_no, 0); put(C_ctx, "swapNotification:forTransaction:onLayer:", i_yes, 0); put(C_ctx, "sendNotification:forTransaction:onLayer:", i_yes, 0);
}
__attribute__((visibility("default"), used, retain)) int gl_name(void) { return 1; }
