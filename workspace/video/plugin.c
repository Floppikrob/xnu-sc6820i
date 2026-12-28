/*
 * An H.264 decoder for iOS 6 on a phone without Apple's video chip. VideoToolbox looks for
 * /System/Library/VideoDecoders/H264H4.videodecoder and calls H264H4Register. The shape is that of Apple's
 * own software decoder (Slim.videodecoder); the decoding is libavc's. Pictures go out as BGRA.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <arm_neon.h>
#include "ih264_typedefs.h"
#include "iv.h"
#include "ivd.h"
#include "ih264d.h"
#include "ih264d_structs.h"

typedef const void *Ref;
extern void *malloc(size_t); extern void free(void *);
extern void syslog(int, const char *, ...);
extern uint64_t mach_absolute_time(void);
extern int mach_timebase_info(uint32_t *);
extern Ref const kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms, kCVPixelBufferPixelFormatTypeKey,
    kCVPixelBufferWidthKey, kCVPixelBufferHeightKey;
extern const char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[];
extern Ref CFStringCreateWithCString(Ref, const char *, uint32_t), CFDictionaryGetValue(Ref, Ref), CFNumberCreate(Ref, int, const void *);
extern Ref CFDictionaryCreateMutable(Ref, int, const void *, const void *);
extern void CFDictionarySetValue(Ref, Ref, Ref), CFRelease(Ref);
extern const uint8_t *CFDataGetBytePtr(Ref); extern int CFDataGetLength(Ref);
extern Ref CMFormatDescriptionGetExtension(Ref, Ref);
extern Ref CMSampleBufferGetDataBuffer(Ref); extern size_t CMBlockBufferGetDataLength(Ref);
extern int CMBlockBufferCopyDataBytes(Ref, size_t, size_t, void *);
extern int CMDerivedObjectCreate(Ref, const void *, int, Ref *); extern void *CMBaseObjectGetDerivedStorage(Ref);
extern int FigCreatePixelBufferAttributesWithIOSurfaceSupport(Ref, int, Ref *);
extern int VTVideoDecoderGetClassID(void); extern Ref VTVideoDecoderGetCMBaseObject(Ref);
extern int VTRegisterVideoDecoder(uint32_t, void *), VTDecoderSessionSetPixelBufferAttributes(Ref, Ref);
extern Ref VTDecoderSessionGetPixelBufferPool(Ref);
extern int VTDecoderSessionEmitDecodedFrame(Ref, Ref, int, uint32_t, Ref);
extern int CVPixelBufferPoolCreatePixelBuffer(Ref, Ref, Ref *), CVPixelBufferLockBaseAddress(Ref, int), CVPixelBufferUnlockBaseAddress(Ref, int);
extern void *CVPixelBufferGetBaseAddress(Ref); extern size_t CVPixelBufferGetBytesPerRow(Ref), CVPixelBufferGetWidth(Ref), CVPixelBufferGetHeight(Ref);
extern void CVPixelBufferRelease(Ref);

enum { kUnsupported = -12910, kBadData = -12909, kNoMemory = -12904, kRefs = 32 };

struct decoder {
    Ref session;
    iv_obj_t *codec;
    uint8_t *head, *data;               /* the stream's headers and one picture, with start codes */
    uint32_t headSize, room;
    int nal, width, height;
    uint32_t count, shown, failed, spent, copying, worst;
    Ref waiting[kRefs];
};

/* Where the picture that is being decoded goes, for ih264d_format_convert below. One session decodes at a time in a thread. */
static struct { uint8_t *to; uint32_t row, width, height; int done; uint32_t us; } out;

static uint32_t now_us(void)
{
    static uint32_t base[2];

    if (!base[1])
        mach_timebase_info(base);
    return (uint32_t) (mach_absolute_time() * base[0] / base[1] / 1000);
}

/* Two lines at once: colours are given for each pair. BT.601, 16 to 235. */
static void lines(const uint8_t *y0, const uint8_t *y1, const uint8_t *uv, uint8_t *a, uint8_t *b, uint32_t w)
{
    const uint8x8_t k16 = vdup_n_u8(16), k128 = vdup_n_u8(128);
    uint32_t x;

    for (x = 0; x + 16 <= w; x += 16, y0 += 16, y1 += 16, uv += 16, a += 64, b += 64) {
        uint8x8x2_t c = vld2_u8(uv);
        int16x8_t u = vreinterpretq_s16_u16(vsubl_u8(c.val[0], k128)), v = vreinterpretq_s16_u16(vsubl_u8(c.val[1], k128));
        int16x8x2_t r = vzipq_s16(vmulq_n_s16(v, 102), vmulq_n_s16(v, 102)), bl = vzipq_s16(vmulq_n_s16(u, 129), vmulq_n_s16(u, 129));
        int16x8_t g0 = vmlaq_n_s16(vmulq_n_s16(u, 25), v, 52);
        int16x8x2_t g = vzipq_s16(g0, g0);
        int i;

        for (i = 0; i < 2; i++) {
            uint8x16_t y = vld1q_u8(i ? y1 : y0);
            int16x8_t l = vreinterpretq_s16_u16(vmull_u8(vqsub_u8(vget_low_u8(y), k16), vdup_n_u8(74)));
            int16x8_t h = vreinterpretq_s16_u16(vmull_u8(vqsub_u8(vget_high_u8(y), k16), vdup_n_u8(74)));
            uint8x16x4_t p;

            p.val[0] = vcombine_u8(vqrshrun_n_s16(vqaddq_s16(l, bl.val[0]), 6), vqrshrun_n_s16(vqaddq_s16(h, bl.val[1]), 6));
            p.val[1] = vcombine_u8(vqrshrun_n_s16(vqsubq_s16(l, g.val[0]), 6), vqrshrun_n_s16(vqsubq_s16(h, g.val[1]), 6));
            p.val[2] = vcombine_u8(vqrshrun_n_s16(vqaddq_s16(l, r.val[0]), 6), vqrshrun_n_s16(vqaddq_s16(h, r.val[1]), 6));
            p.val[3] = vdupq_n_u8(255);
            vst4q_u8(i ? b : a, p);
        }
    }
    for (; x < w; x++, y0++, y1++, a += 4, b += 4) {
        int u = uv[(x & 15) & ~1] - 128, v = uv[(x & 15) | 1] - 128, i;

        for (i = 0; i < 2; i++) {
            int l = ((i ? *y1 : *y0) - 16) * 74, c[3] = { l + 129 * u, l - 25 * u - 52 * v, l + 102 * v }, k;
            uint8_t *p = i ? b : a;

            for (k = 0; k < 3; k++)
                p[k] = c[k] < 0 ? 0 : c[k] >> 6 > 255 ? 255 : c[k] >> 6;
            p[3] = 255;
        }
    }
}

/* libavc's own is left out: the picture goes straight from its memory to the one that is shown. */
WORD32 ih264d_format_convert(dec_struct_t *d, ivd_get_display_frame_op_t *op, UWORD32 from, UWORD32 n)
{
    const uint8_t *y = d->s_disp_frame_info.pv_y_buf, *uv = d->s_disp_frame_info.pv_u_buf;
    uint32_t sy = d->s_disp_frame_info.u4_y_strd, su = d->s_disp_frame_info.u4_u_strd, r, t = now_us();
    uint32_t w = d->s_disp_frame_info.u4_y_wd, h = d->s_disp_frame_info.u4_y_ht;

    if (!out.to || out.done)
        return 0;
    w = w < out.width ? w : out.width;
    h = h < out.height ? h : out.height;
    for (r = 0; r < h; r += 2) {
        uint32_t next = r + 1 < h ? 1 : 0;

        lines(y + r * sy, y + (r + next) * sy, uv + r / 2 * su, out.to + r * out.row, out.to + (r + next) * out.row, w);
    }
    out.done = 1;
    out.us += now_us() - t;
    return 0;
}

static void *take(void *x, WORD32 align, WORD32 size)
{
    uint8_t *p = malloc(size + align + 4), *q;

    if (!p)
        return NULL;
    q = (uint8_t *) (((uintptr_t) p + 4 + align - 1) & ~(uintptr_t) (align - 1));
    ((void **) q)[-1] = p;
    return q;
}

static void give(void *x, void *p)
{
    if (p)
        free(((void **) p)[-1]);
}

static int mode(struct decoder *d, IVD_VIDEO_DECODE_MODE_T m)
{
    ih264d_ctl_set_config_ip_t i;
    ih264d_ctl_set_config_op_t o;

    memset(&i, 0, sizeof(i));
    memset(&o, 0, sizeof(o));
    i.s_ivd_ctl_set_config_ip_t.u4_size = sizeof(i);
    o.s_ivd_ctl_set_config_op_t.u4_size = sizeof(o);
    i.s_ivd_ctl_set_config_ip_t.e_cmd = IVD_CMD_VIDEO_CTL;
    i.s_ivd_ctl_set_config_ip_t.e_sub_cmd = IVD_CMD_CTL_SETPARAMS;
    i.s_ivd_ctl_set_config_ip_t.e_vid_dec_mode = m;
    i.s_ivd_ctl_set_config_ip_t.e_frm_skip_mode = IVD_SKIP_NONE;
    i.s_ivd_ctl_set_config_ip_t.e_frm_out_mode = IVD_DECODE_FRAME_OUT;     /* each picture at once, the player sorts them by time */
    return ih264d_api_function(d->codec, &i, &o);
}

static int decode(struct decoder *d, uint8_t *p, uint32_t size, uint32_t id, ih264d_video_decode_op_t *o)
{
    ih264d_video_decode_ip_t i;
    static uint8_t unused[64];
    int r, k;

    memset(&i, 0, sizeof(i));
    memset(o, 0, sizeof(*o));
    i.s_ivd_video_decode_ip_t.u4_size = sizeof(i);
    o->s_ivd_video_decode_op_t.u4_size = sizeof(*o);
    i.s_ivd_video_decode_ip_t.e_cmd = IVD_CMD_VIDEO_DECODE;
    i.s_ivd_video_decode_ip_t.u4_ts = id;
    i.s_ivd_video_decode_ip_t.pv_stream_buffer = p;
    i.s_ivd_video_decode_ip_t.u4_num_Bytes = size;
    i.s_ivd_video_decode_ip_t.s_out_buffer.u4_num_bufs = 2;
    for (k = 0; k < 2; k++) {
        i.s_ivd_video_decode_ip_t.s_out_buffer.pu1_bufs[k] = out.to ? out.to : unused;
        i.s_ivd_video_decode_ip_t.s_out_buffer.u4_min_out_buf_size[k] = 64 << 20;
    }
    r = ih264d_api_function(d->codec, &i, o);
    return r;
}

static int headers(struct decoder *d)
{
    ih264d_video_decode_op_t o;
    uint32_t at = 0;

    mode(d, IVD_DECODE_HEADER);
    out.to = NULL;
    while (at < d->headSize) {
        decode(d, d->head + at, d->headSize - at, 0, &o);
        if (!o.s_ivd_video_decode_op_t.u4_num_bytes_consumed)
            break;
        at += o.s_ivd_video_decode_op_t.u4_num_bytes_consumed;
    }
    return mode(d, IVD_DECODE_FRAME);
}

static void reset(struct decoder *d)
{
    ivd_ctl_reset_ip_t i = { sizeof(i), IVD_CMD_VIDEO_CTL, IVD_CMD_CTL_RESET };
    ivd_ctl_reset_op_t o = { sizeof(o) };

    ih264d_api_function(d->codec, &i, &o);
    headers(d);
}

static int begin(struct decoder *d)
{
    ih264d_create_ip_t i;
    ih264d_create_op_t o;
    ih264d_ctl_set_num_cores_ip_t ci = { sizeof(ci), IVD_CMD_VIDEO_CTL, (IVD_CONTROL_API_COMMAND_TYPE_T) IH264D_CMD_CTL_SET_NUM_CORES, 1 };
    ih264d_ctl_set_num_cores_op_t co = { sizeof(co) };
    ih264d_ctl_set_processor_ip_t pi;
    ih264d_ctl_set_processor_op_t po = { sizeof(po) };

    memset(&i, 0, sizeof(i));
    memset(&o, 0, sizeof(o));
    i.s_ivd_create_ip_t.u4_size = sizeof(i);
    o.s_ivd_create_op_t.u4_size = sizeof(o);
    i.s_ivd_create_ip_t.e_cmd = IVD_CMD_CREATE;
    i.s_ivd_create_ip_t.e_output_format = IV_YUV_420SP_UV;
    i.s_ivd_create_ip_t.pf_aligned_alloc = take;
    i.s_ivd_create_ip_t.pf_aligned_free = give;
    if (ih264d_api_function(NULL, &i, &o) != IV_SUCCESS || !o.s_ivd_create_op_t.pv_handle)
        return o.s_ivd_create_op_t.u4_error_code | 0x40000000;
    d->codec = o.s_ivd_create_op_t.pv_handle;
    d->codec->pv_fxns = (void *) ih264d_api_function;
    d->codec->u4_size = sizeof(iv_obj_t);
    ih264d_api_function(d->codec, &ci, &co);
    memset(&pi, 0, sizeof(pi));
    pi.u4_size = sizeof(pi);
    pi.e_cmd = IVD_CMD_VIDEO_CTL;
    pi.e_sub_cmd = (IVD_CONTROL_API_COMMAND_TYPE_T) IH264D_CMD_CTL_SET_PROCESSOR;
    pi.u4_arch = ARCH_ARM_A9Q;
    pi.u4_soc = SOC_GENERIC;
    ih264d_api_function(d->codec, &pi, &po);
    return headers(d);
}

static void end(struct decoder *d)
{
    ivd_delete_ip_t i = { sizeof(i), IVD_CMD_DELETE };
    ivd_delete_op_t o = { sizeof(o) };

    if (d->codec)
        ih264d_api_function(d->codec, &i, &o);
    d->codec = NULL;
}

static uint8_t *unit(uint8_t *to, const uint8_t *from, uint32_t n)
{
    static const uint8_t code[4] = { 0, 0, 0, 1 };

    memcpy(to, code, 4);
    memcpy(to + 4, from, n);
    return to + 4 + n;
}

/* avcC: version, profile, compatible, level, size of a length - 1, number of SPS, them, number of PPS, them. */
static int read_head(struct decoder *d, const uint8_t *p, int size)
{
    const uint8_t *stop = p + size, *q = p + 5;
    uint8_t *to;
    int part, n;

    if (size < 7 || p[0] != 1 || (p[1] != 66 && p[1] != 77 && p[1] != 88 && p[1] != 100) || !(to = d->head = malloc(size * 3 + 16)))
        return 0;
    d->nal = (p[4] & 3) + 1;
    for (part = 0; part < 2 && q < stop; part++)
        for (n = part ? *q++ : *q++ & 31; n > 0; n--) {
            int k;

            if (stop - q < 2 || stop - q - 2 < (k = q[0] << 8 | q[1]))
                return 0;
            to = unit(to, q + 2, k);
            q += 2 + k;
        }
    d->headSize = to - d->head;
    return d->headSize > 8;
}

static void number(Ref dict, Ref key, int32_t v)
{
    Ref n = CFNumberCreate(NULL, 3, &v);

    CFDictionarySetValue(dict, key, n);
    CFRelease(n);
}

int start_real(Ref me, Ref session, Ref about)
{
    struct decoder *d = CMBaseObjectGetDerivedStorage(VTVideoDecoderGetCMBaseObject(me));
    extern uint64_t CMVideoFormatDescriptionGetDimensions(Ref);
    int32_t size[2];
    Ref atoms = CMFormatDescriptionGetExtension(about, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms), key, data, want, full = NULL;
    int r;

    extern void dimensions(int32_t *, Ref);
    dimensions(size, about);
    d->session = session;
    d->width = size[0];
    d->height = size[1];
    key = CFStringCreateWithCString(NULL, "avcC", 0x0600);
    data = atoms ? CFDictionaryGetValue(atoms, key) : NULL;
    CFRelease(key);
    if (!data || d->width < 16 || d->height < 16 || d->width > 1920 || d->height > 1920 || d->width * d->height > 1920 * 1088 || !read_head(d, CFDataGetBytePtr(data), CFDataGetLength(data))) {
        syslog(3, "star264: %dx%d, no header of a kind known here", d->width, d->height);
        return kUnsupported;
    }
    if ((r = begin(d))) {
        syslog(3, "star264: decoder does not start: %x", r);
        return kNoMemory;
    }
    want = CFDictionaryCreateMutable(NULL, 0, kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks);
    number(want, kCVPixelBufferPixelFormatTypeKey, 'BGRA');
    number(want, kCVPixelBufferWidthKey, d->width);
    number(want, kCVPixelBufferHeightKey, d->height);
    if ((r = FigCreatePixelBufferAttributesWithIOSurfaceSupport(want, 3, &full)) == 0) {
        r = VTDecoderSessionSetPixelBufferAttributes(session, full);
        CFRelease(full);
    }
    CFRelease(want);
    syslog(3, "star264: %dx%d, lengths of %d, headers %d bytes: %d", d->width, d->height, d->nal, d->headSize, r);
    return r;
}

int frame_real(Ref me, Ref frame, Ref sample, uint32_t flags, uint32_t *info)
{
    struct decoder *d = CMBaseObjectGetDerivedStorage(VTVideoDecoderGetCMBaseObject(me));
    Ref block = CMSampleBufferGetDataBuffer(sample), picture = NULL;
    uint32_t size = block ? CMBlockBufferGetDataLength(block) : 0, at, used, t = now_us(), id = d->count++;
    uint8_t *raw;
    ih264d_video_decode_op_t o;
    int r = kBadData, tries, got = 0;

    memset(&out, 0, sizeof(out));
    if (size < 5 || size > (16 << 20))
        goto done;
    /* Lengths of 4 bytes become start codes in their place, shorter ones make it longer. */
    if (d->room < size * 2 + 64) {
        free(d->data);
        d->room = size * 3 + 4096;
        if (!(d->data = malloc(d->room))) {
            d->room = 0;
            r = kNoMemory;
            goto done;
        }
    }
    raw = d->data + d->room - size;
    if (CMBlockBufferCopyDataBytes(block, 0, size, raw))
        goto done;
    if (d->nal == 4)
        memmove(d->data, raw, size), raw = d->data;
    for (at = used = 0; at + d->nal < size;) {
        uint32_t n = 0;
        int k;

        for (k = 0; k < d->nal; k++)
            n = n << 8 | raw[at + k];
        at += d->nal;
        if (n > size - at)
            n = size - at;
        if (used + 4 + n > d->room || (d->nal != 4 && d->data + used + 4 > raw + at))
            goto done;
        d->data[used] = d->data[used + 1] = d->data[used + 2] = 0;
        d->data[used + 3] = 1;
        memmove(d->data + used + 4, raw + at, n);
        used += 4 + n;
        at += n;
    }
    if ((r = CVPixelBufferPoolCreatePixelBuffer(NULL, VTDecoderSessionGetPixelBufferPool(d->session), &picture)) || (r = CVPixelBufferLockBaseAddress(picture, 0)))
        goto done;
    out.to = CVPixelBufferGetBaseAddress(picture);
    out.row = CVPixelBufferGetBytesPerRow(picture);
    out.width = CVPixelBufferGetWidth(picture);
    out.height = CVPixelBufferGetHeight(picture);
    for (tries = 0; tries < 2 && !out.done; tries++) {
        for (at = 0; at < used && !out.done;) {
            r = decode(d, d->data + at, used - at, id, &o);
            got |= o.s_ivd_video_decode_op_t.u4_error_code;
            if ((o.s_ivd_video_decode_op_t.u4_error_code & 0xFF) == IVD_RES_CHANGED || !o.s_ivd_video_decode_op_t.u4_num_bytes_consumed)
                break;
            at += o.s_ivd_video_decode_op_t.u4_num_bytes_consumed;
        }
        if (out.done || (got & 0xFF) != IVD_RES_CHANGED)
            break;
        {
            uint8_t *to = out.to;

            reset(d);
            out.to = to;
        }
    }
    CVPixelBufferUnlockBaseAddress(picture, 0);
    r = out.done ? 0 : kBadData;
done:
    t = now_us() - t;
    d->spent += t;
    d->copying += out.us;
    if (t > d->worst)
        d->worst = t;
    if (r) {
        if (d->failed++ < 20)
            syslog(3, "star264: picture %d of %d bytes: %d, decoder says %x", id, size, r, got);
    } else if (++d->shown == 1 || d->shown % 60 == 0) {
        syslog(3, "star264: %d pictures, %d failed; the last ones %d us each, %d of it for colours, longest %d", d->shown, d->failed,
               d->spent / (d->shown == 1 ? 1 : 60), d->copying / (d->shown == 1 ? 1 : 60), d->worst);
        d->spent = d->copying = d->worst = 0;
    }
    VTDecoderSessionEmitDecodedFrame(d->session, frame, r, info ? *info : 0, r ? NULL : picture);
    if (picture)
        CVPixelBufferRelease(picture);
    out.to = NULL;
    return r;
}

void finish_real(Ref me)
{
    struct decoder *d = CMBaseObjectGetDerivedStorage(me);

    end(d);
    free(d->head);
    free(d->data);
    d->head = d->data = NULL;
}

Ref describe_real(Ref me)
{
    return CFStringCreateWithCString(NULL, "<star264>", 0x0600);
}

/* iOS keeps the stack on 4 bytes, code made for other systems counts on 8 or 16. */
#define ENTRY(name) \
    __attribute__((naked)) void name(void) { __asm__( \
        "push {r4, lr}\n ldr ip, [sp, #8]\n mov r4, sp\n sub sp, #16\n mov lr, sp\n bic lr, lr, #15\n mov sp, lr\n" \
        "str ip, [sp]\n bl " #name "_real\n mov sp, r4\n pop {r4, pc}"); }
ENTRY(start)
ENTRY(frame)
ENTRY(finish)
ENTRY(describe)
ENTRY(create)

/* A structure of 8 bytes comes back in memory: its address goes first. */
__attribute__((naked)) void dimensions(int32_t *to, Ref about) { __asm__("b CMVideoFormatDescriptionGetDimensions"); }

static const void *const base_class[] = { (void *) 1, (void *) sizeof(struct decoder), 0, 0, finish, describe, 0, 0, 0 };
static const void *const decoder_class[] = { (void *) 1, start, frame, 0, 0, 0, 0, 0 };
static const void *const table[] = { 0, base_class, decoder_class, 0 };

int create_real(uint32_t codec, Ref allocator, Ref *to)
{
    Ref d = NULL;
    int r = CMDerivedObjectCreate(allocator, table, VTVideoDecoderGetClassID(), &d);

    if (!r)
        memset(CMBaseObjectGetDerivedStorage(d), 0, sizeof(struct decoder));
    *to = r ? NULL : d;
    return r;
}

__attribute__((visibility("default"))) void H264H4Register(void)
{
    VTRegisterVideoDecoder('avc1', create);
}

#ifdef TEST
#ifndef TESTDIR
#define TESTDIR "/private/var/tmp"
#define MAKE 0x601
#endif
/* Decodes a file of samples in a program of its own: times, and one picture to look at. */
extern int open(const char *, int, ...), close(int); extern long read(int, void *, size_t), write(int, const void *, size_t);
extern void _exit(int);
__attribute__((used)) void test_real(void)
{
    static struct decoder d;
    uint32_t n, i, w, h, best = ~0u, sum = 0, most = 0, bad = 0, conv = 0;
    int f = open(TESTDIR "/test.264", 0), k = -1;
    uint8_t *pic, *raw;
    ih264d_video_decode_op_t o;

    read(f, &w, 4), read(f, &h, 4), read(f, &n, 4);
    raw = malloc(4 << 20);
    read(f, raw, n);
    if (!read_head(&d, raw, n) || (k = begin(&d))) {
        printf("no start %x\n", k);
        fflush(NULL), _exit(1);
    }
    pic = malloc(w * h * 4);
    for (i = 0; read(f, &n, 4) == 4; i++) {
        uint32_t at, t, m;

        read(f, raw, n);
        for (at = 0; at + 4 < n; at += 4 + m) {
            m = raw[at] << 24 | raw[at + 1] << 16 | raw[at + 2] << 8 | raw[at + 3];
            raw[at] = raw[at + 1] = raw[at + 2] = 0, raw[at + 3] = 1;
        }
        memset(&out, 0, sizeof(out));
        out.to = pic, out.row = w * 4, out.width = w, out.height = h;
        t = now_us();
        for (at = 0, k = 0; at < n && !out.done; at += o.s_ivd_video_decode_op_t.u4_num_bytes_consumed) {
            decode(&d, raw + at, n - at, i, &o);
            if (!o.s_ivd_video_decode_op_t.u4_num_bytes_consumed)
                break;
        }
        t = now_us() - t;
        sum += t, conv += out.us;
        most = t > most ? t : most, best = t < best ? t : best;
        if (!out.done || o.s_ivd_video_decode_op_t.u4_ts != i)
            printf("picture %u: %s, error %x, id %u\n", i, out.done ? "there" : "MISSING", (unsigned) o.s_ivd_video_decode_op_t.u4_error_code, (unsigned) o.s_ivd_video_decode_op_t.u4_ts), bad++;
        if (i == 30) {
            int g = open(TESTDIR "/test.bgra", MAKE, 0644);

            write(g, pic, w * h * 4);
            close(g);
        }
    }
    printf("%u pictures %ux%u, %u bad, on average %u us (%u for colours), %u to %u\n", i, w, h, bad, sum / i, conv / i, best, most);
    end(&d);
    fflush(NULL), _exit(0);
}
#ifdef NO_IOS
int main(void) { test_real(); return 0; }
#else
ENTRY(test)
__attribute__((section(".init_array"), used)) static const void *const run_test = test;
#endif
#endif
