typedef unsigned int u32; typedef unsigned char u8; typedef unsigned short u16; typedef unsigned long long u64;
struct ump; extern struct ump *ump_make(void *, u32); extern void ump_add(struct ump *), ump_drop(struct ump *);
extern void gl_say(const char *, ...); extern void *gl_find(const char *); extern int gl_load(void); extern int gl_talk; extern u32 gl_frames, gl_bytes;
extern int gl_unpack(const u32 *, u32, u32, int, u8 *);
/* the current context of a thread, where iOS keeps it: pthread's place 30 */
#define CTX_MAGIC_AT 0x1D00
#define CTX_MAGIC 0x6D616C69
static inline u32 *tls(void) { u32 t; __asm__("mrc p15, 0, %0, c13, c0, 3" : "=r"(t)); return (u32 *) (t & ~3u); }
