/*
 * The page "About" in iOS's settings: rows that iOS leaves empty here because this is no iPhone and there is no driver
 * for the modem. The numbers come from small files on the phone itself, none of them is part of this program.
 */
#include "gl.h"
extern void *dlsym(void *, const char *), *dlopen(const char *, int);
extern int open(const char *, int, ...), close(int); extern int read(int, void *, u32); extern u32 strlen(const char *);
extern void *CFStringCreateWithCString(void *, const char *, u32); extern u8 CFStringGetCString(void *, char *, u32, u32); extern void CFRelease(void *);
extern int strcmp(const char *, const char *);
#define PLACE "/private/var/mobile/Library/sc6820i/"
typedef void add_f(void *, void *, void *, void *, void *, int);
static add_f *was;

static int line(const char *path, u32 no, char *to, u32 room)
{
    char t[160]; int n, fd = open(path, 0); u32 i = 0, k = 0;

    if (fd < 0) return 0;
    n = read(fd, t, sizeof t - 1); close(fd); if (n <= 0) return 0;
    t[n] = 0;
    while (no && t[i]) if (t[i++] == '\n') no--;
    while (t[i] >= ' ' && k + 1 < room) to[k++] = t[i++];
    to[k] = 0;
    return k;
}
static void row(void *me, void *cmd, void *list, const char *key, const char *text)
{
    void *k = CFStringCreateWithCString(0, key, 0x600), *v = CFStringCreateWithCString(0, text, 0x08000100);

    if (k && v) was(me, cmd, k, v, list, 1);
    if (v) CFRelease(v);
    if (k) CFRelease(k);
}
/* 35 123456 789012 3 as iPhones write it */
static void imei(void *me, void *cmd, void *list, u32 no, const char *key)
{
    char t[40], o[48]; u32 i, k = 0;

    if (line(PLACE "imei.txt", no, t, sizeof t) != 15) return;
    for (i = 0; i < 15; i++) { if (i == 2 || i == 8 || i == 14) o[k++] = ' '; o[k++] = t[i]; }
    o[k] = 0; row(me, cmd, list, key, o);
}
static void add(void *me, void *cmd, void *key, void *value, void *list, int copy)
{
    char k[40] = "", v[40] = "";

    if (key) CFStringGetCString(key, k, sizeof k, 0x600);
    if (value) CFStringGetCString(value, v, sizeof v, 0x08000100);
    if (!strcmp(k, "ProductModel") && (!v[0] || !strcmp(v, "N/A"))) { row(me, cmd, list, k, "GT-S7262"); return; }
    was(me, cmd, key, value, list, copy);
    if (!strcmp(k, "BTMACAddress")) {
        imei(me, cmd, list, 0, "ModemIMEI"); imei(me, cmd, list, 1, "IMEI 2");
        if (line(PLACE "modem.txt", 0, v, sizeof v)) row(me, cmd, list, "ModemVersion", v);
    }
}
__attribute__((constructor)) static void install(void)
{
    void *o = dlopen("/usr/lib/libobjc.A.dylib", 2), *(*cls)(const char *) = dlsym(o, "objc_getClass"), *(*sel)(const char *) = dlsym(o, "sel_registerName");
    void *(*gi)(void *, void *) = dlsym(o, "class_getInstanceMethod"), *(*si)(void *, void *) = dlsym(o, "method_setImplementation"), *c = cls("AboutController"), *m;

    if (c && (m = gi(c, sel("_addKey:value:array:isCopyable:")))) was = si(m, (void *) add);
}
__attribute__((visibility("default"), used, retain)) int gl_name(void) { return 1; }
