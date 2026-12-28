/* Asks iOS itself for an H.264 encoder and gives it 90 pictures; loaded into /bin/ls. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
typedef const void *Ref;
typedef struct { uint32_t w[6]; } Time;
extern int VTCompressionSessionCreate(Ref, int, int, uint32_t, Ref, Ref, Ref, void *, void *, Ref *), VTCompressionSessionEncodeFrame(Ref, Ref, Time, Time, Ref, void *, uint32_t *);
extern int VTCompressionSessionCompleteFrames(Ref, Time), VTSessionSetProperty(Ref, Ref, Ref);
extern Ref VTCompressionSessionGetPixelBufferPool(Ref);
extern int CVPixelBufferPoolCreatePixelBuffer(Ref, Ref, Ref *), CVPixelBufferLockBaseAddress(Ref, int), CVPixelBufferUnlockBaseAddress(Ref, int);
extern void *CVPixelBufferGetBaseAddress(Ref); extern size_t CVPixelBufferGetBytesPerRow(Ref); extern uint32_t CVPixelBufferGetPixelFormatType(Ref);
extern void CVPixelBufferRelease(Ref), CFRelease(Ref), CFShow(Ref);
extern Ref CMSampleBufferGetFormatDescription(Ref); extern size_t CMSampleBufferGetTotalSampleSize(Ref);
extern Ref CFNumberCreate(Ref, int, const void *);
extern Ref const kVTCompressionPropertyKey_AverageBitRate, kVTCompressionPropertyKey_MaxKeyFrameInterval, kVTCompressionPropertyKey_ExpectedFrameRate, kVTCompressionPropertyKey_RealTime, kCFBooleanTrue;
extern const Time kCMTimeInvalid;
extern uint64_t mach_absolute_time(void); extern int mach_timebase_info(uint32_t *); extern void _exit(int);
static int came, bytes;

void got_real(void *a, void *frame, int status, uint32_t flags, Ref s)
{
    if (!came++ || status) {
        printf("picture %d: %d flags %x\n", (int) (intptr_t) frame, status, (unsigned) flags);
        if (s)
            CFShow(s);
    }
    if (s)
        bytes += CMSampleBufferGetTotalSampleSize(s);
}
__attribute__((naked)) void got(void) { __asm__("push {r4, lr}\n mov r4, sp\n ldr ip, [sp, #8]\n sub sp, #16\n mov lr, sp\n bic lr, lr, #15\n mov sp, lr\n str ip, [sp]\n bl got_real\n mov sp, r4\n pop {r4, pc}"); }

static void set(Ref s, Ref key, int v, const char *name)
{
    Ref n = CFNumberCreate(NULL, 3, &v);

    printf("%s: %d\n", name, VTSessionSetProperty(s, key, n));
}

__attribute__((used)) void test_real(void)
{
    Ref s = NULL, p;
    int r, i, x, y;
    uint32_t b[2], flags;
    uint64_t t;

    mach_timebase_info(b);
    r = VTCompressionSessionCreate(NULL, 640, 480, 'avc1', NULL, NULL, NULL, got, NULL, &s);
    printf("create: %d\n", r);
    if (r)
        goto out;
    set(s, kVTCompressionPropertyKey_AverageBitRate, 3500000, "bits");
    set(s, kVTCompressionPropertyKey_ExpectedFrameRate, 30, "rate");
    printf("pool %d\n", VTCompressionSessionGetPixelBufferPool(s) != NULL);
    t = mach_absolute_time();
    for (i = 0; i < 90; i++) {
        Time at = { { i * 20, 0, 600, 1, 0, 0 } }, how = { { 20, 0, 600, 1, 0, 0 } };
        uint8_t *q;
        size_t row;

        if ((r = CVPixelBufferPoolCreatePixelBuffer(NULL, VTCompressionSessionGetPixelBufferPool(s), &p))) {
            printf("no picture: %d\n", r);
            break;
        }
        CVPixelBufferLockBaseAddress(p, 0);
        q = CVPixelBufferGetBaseAddress(p);
        row = CVPixelBufferGetBytesPerRow(p);
        if (!i)
            printf("form %x, rows of %d\n", (unsigned) CVPixelBufferGetPixelFormatType(p), (int) row);
        for (y = 0; y < 480; y += 1)
            for (x = 0; x < 640; x += 2)
                ((uint32_t *) (q + y * row))[x / 2] = 0x80408040 + (((x + i * 2) ^ y) & 127) * 0x00010001;
        CVPixelBufferUnlockBaseAddress(p, 0);
        r = VTCompressionSessionEncodeFrame(s, p, at, how, NULL, (void *) (intptr_t) i, &flags);
        CVPixelBufferRelease(p);
        if (r) {
            printf("encode %d: %d\n", i, r);
            break;
        }
    }
    r = VTCompressionSessionCompleteFrames(s, kCMTimeInvalid);
    printf("complete %d; %d came of %d, %d bytes, %d ms\n", r, came, i, bytes, (int) ((mach_absolute_time() - t) * b[0] / b[1] / 1000000));
    CFRelease(s);
out:
    fflush(NULL);
    _exit(0);
}
__attribute__((naked, visibility("default"))) void enc_test(void) { __asm__("push {r4, lr}\n mov r4, sp\n mov ip, sp\n bic ip, ip, #15\n mov sp, ip\n bl test_real\n mov sp, r4\n pop {r4, pc}"); }
__attribute__((section(".init_array"), used)) static const void *const run_test = enc_test;
