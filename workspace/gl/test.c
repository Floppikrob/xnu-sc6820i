/* The first try: a triangle into memory of our own, looked at dot by dot. GLTEST=1 [GLTALK=1] */
#include "gl.h"
extern char *getenv(const char *); extern int pthread_create(void *, void *, void *(*)(void *), void *), pthread_join(void *, void *); extern void *calloc(u32, u32), exit(int);
extern u64 mach_absolute_time(void); extern int mach_timebase_info(u32 *); extern int vm_allocate(u32, u32 *, u32, int); extern unsigned mach_task_self_; extern int strcmp(const char *, const char *);
#define G(n) ((u32 (*)()) gl_find(#n))
static u32 us(u64 a) { u32 t[2]; mach_timebase_info(t); return (u32) ((mach_absolute_time() - a) * t[0] / t[1] / 1000); }
static u32 shader(u32 kind, const char *s)
{
    u32 h = G(glCreateShader)(kind), ok = 0; char l[500] = "";

    G(glShaderSource)(h, 1, &s, 0); G(glCompileShader)(h); G(glGetShaderiv)(h, 0x8B81, &ok);
    if (!ok) { G(glGetShaderInfoLog)(h, 499, 0, l); gl_say("shader: %s", l); }
    return h;
}
#define F(x) ({ union { float f; u32 u; } v_ = { x }; v_.u; })
static void nothing(void *x) { }
static void *go(void *x)
{
    static const u32 want[] = { 0x3033, 1, 0x3040, 4, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3025, 16, 0x3038 }, two[] = { 0x3098, 2, 0x3038 }, small[] = { 0x3057, 16, 0x3056, 16, 0x3038 };
    u32 d, a = 0, b = 0, c = 0, n = 0, ctx, s, p, v, f, i, size = 320 * 480 * 4, bits = 0, fb = 0, rb = 0, k; u64 t;
    static u32 h[24], w[32]; void *img; u32 *px;

    gl_say("loaded: %d", gl_load());
    d = G(eglGetDisplay)(0); a = G(eglInitialize)(d, &a, &b) ? 1 : 0; gl_say("display %x started %d error %x", d, a, G(eglGetError)());
    if (!a) exit(1);
    gl_say("EGL: %s | %s", G(eglQueryString)(d, 0x3054), G(eglQueryString)(d, 0x3055));
    G(eglBindAPI)(0x30A0); a = G(eglChooseConfig)(d, want, &c, 1, &n); gl_say("config %d %x of %d error %x", a, c, n, G(eglGetError)());
    ctx = G(eglCreateContext)(d, c, 0, two); gl_say("context %x error %x", ctx, G(eglGetError)());
    s = G(eglCreatePbufferSurface)(d, c, small); gl_say("surface %x error %x", s, G(eglGetError)());
    a = G(eglMakeCurrent)(d, s, s, ctx); gl_say("current %d error %x", a, G(eglGetError)());
    if (!a) exit(1);
    gl_say("GL: %s | %s | %s", G(glGetString)(0x1F00), G(glGetString)(0x1F01), G(glGetString)(0x1F02)); gl_say("%s", G(glGetString)(0x1F03));
    G(glClearColor)(F(1.0f), F(0.5f), F(0.25f), F(1.0f)); G(glClear)(0x4000); t = mach_absolute_time(); G(glFinish)(); G(glReadPixels)(0, 0, 1, 1, 0x1908, 0x1401, &a);
    gl_say("cleared: %08x error %x in %u us", a, G(glGetError)(), us(t));
    vm_allocate(mach_task_self_, &bits, size, 1); px = (u32 *) bits;
    h[0] = 12; h[1] = 1; h[2] = 16; h[4] = 0x3141592; h[5] = 2; h[6] = size; h[7] = bits; h[12] = (u32) ump_make((void *) bits, size);
    w[0] = 0x5F626672; w[1] = 96; w[8] = 320; w[9] = 480; w[10] = 320; w[11] = 5; w[12] = 0x300; w[15] = (u32) h;
    w[6] = w[7] = (u32) nothing;            /* somebody holds it, somebody lets it go: nothing to do */
    img = (void *) G(eglCreateImageKHR)(d, 0, 0x3140, w, 0); gl_say("image %x error %x", img, G(eglGetError)());
    G(glGenFramebuffers)(1, &fb); G(glBindFramebuffer)(0x8D40, fb); G(glGenRenderbuffers)(1, &rb); G(glBindRenderbuffer)(0x8D41, rb);
    G(glEGLImageTargetRenderbufferStorageOES)(0x8D41, img); gl_say("renderbuffer error %x", G(glGetError)());
    G(glFramebufferRenderbuffer)(0x8D40, 0x8CE0, 0x8D41, rb); gl_say("framebuffer %x error %x", G(glCheckFramebufferStatus)(0x8D40), G(glGetError)());
    v = shader(0x8B31, "attribute vec4 p; attribute vec4 c; varying vec4 o; void main(){ gl_Position = p; o = c; }");
    f = shader(0x8B30, "precision mediump float; varying vec4 o; void main(){ gl_FragColor = o; }");
    p = G(glCreateProgram)(); G(glAttachShader)(p, v); G(glAttachShader)(p, f); G(glBindAttribLocation)(p, 0, "p"); G(glBindAttribLocation)(p, 1, "c"); G(glLinkProgram)(p);
    a = 0; G(glGetProgramiv)(p, 0x8B82, &a); G(glUseProgram)(p); gl_say("program %d error %x", a, G(glGetError)());
    { static float q[] = { -1, -1, 0, 1, 3, -1, 0, 1, -1, 3, 0, 1 }, z[] = { 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1 };
      for (k = 0; k < 30; k++) {
        t = mach_absolute_time(); G(glViewport)(0, 0, 320, 480); G(glClearColor)(0, 0, 0, F(1.0f)); G(glClear)(0x4000);
        G(glVertexAttribPointer)(0, 4, 0x1406, 0, 0, q); G(glVertexAttribPointer)(1, 4, 0x1406, 0, 0, z); G(glEnableVertexAttribArray)(0); G(glEnableVertexAttribArray)(1);
        G(glDrawArrays)(4, 0, 3); G(glFinish)();
        if (k < 2 || k == 29) gl_say("triangle %u us, error %x, frames %u: corners %08x %08x %08x %08x middle %08x", us(t), G(glGetError)(), gl_frames, px[0], px[319], px[320 * 479], px[320 * 480 - 1], px[320 * 240 + 160]);
      } }
    gl_say("memory for the chip: %u KB", gl_bytes / 1024);
    exit(0); return 0;
}
__attribute__((constructor)) static void test(void)
{
    void *t; if (!getenv("GLTEST")) return;
    gl_talk = 1; pthread_create(&t, 0, go, 0); pthread_join(t, 0);
}
__attribute__((visibility("default"), used, retain)) int gl_name(void) { return 1; }
