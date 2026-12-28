/*
 * An H.264 encoder for iOS 6 on a phone without Apple's video chip: VideoToolbox looks for
 * /System/Library/VideoEncoders/H264H4.videoencoder and calls H264H4EncoderRegister. The shape is that of Apple's
 * own software encoder (VCH263.videoencoder); the encoding is libavc's.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <arm_neon.h>
#include "ih264_typedefs.h"
#include "iv2.h"
#include "ive2.h"
#include "ih264e.h"

typedef const void *Ref;
typedef struct { uint32_t w[6]; } Time;                 /* CMTime */
extern void *malloc(size_t); extern void free(void *);
extern void syslog(int, const char *, ...);
extern uint64_t mach_absolute_time(void);
extern int mach_timebase_info(uint32_t *);
extern Ref const kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms, kCMFormatDescriptionExtension_FormatName, kCVPixelBufferPixelFormatTypeKey,
    kCVPixelBufferWidthKey, kCVPixelBufferHeightKey, kCMSampleAttachmentKey_NotSync, kCFBooleanTrue,
    kVTCompressionPropertyKey_AverageBitRate, kVTCompressionPropertyKey_AverageDataRate, kVTCompressionPropertyKey_ExpectedFrameRate,
    kVTCompressionPropertyKey_MaxKeyFrameInterval, kVTCompressionPropertyKey_ProfileLevel, kVTCompressionPropertyKey_AllowTemporalCompression,
    kVTCompressionPropertyKey_AllowFrameReordering, kVTCompressionPropertyKey_RealTime, kVTCompressionPropertyKey_MaxFrameDelayCount,
    kVTCompressionPropertyKey_NumberOfPendingFrames, kVTCompressionPropertyKey_VideoEncoderPixelBufferAttributes, kVTEncodeFrameOptionKey_ForceKeyFrame;
extern const char kCFTypeDictionaryKeyCallBacks[], kCFTypeDictionaryValueCallBacks[], kCFTypeArrayCallBacks[];
extern const Time kCMTimeInvalid;
extern Ref CFStringCreateWithCString(Ref, const char *, uint32_t), CFDictionaryGetValue(Ref, Ref), CFNumberCreate(Ref, int, const void *);
extern Ref CFDictionaryCreateMutable(Ref, int, const void *, const void *), CFArrayCreate(Ref, const void *, int, const void *), CFArrayGetValueAtIndex(Ref, int);
extern Ref CFDataCreate(Ref, const void *, int), CFRetain(Ref);
extern void CFDictionarySetValue(Ref, Ref, Ref), CFRelease(Ref);
extern int CFNumberGetValue(Ref, int, void *), CFEqual(Ref, Ref), CFStringGetCString(Ref, char *, int, uint32_t);
extern unsigned long CFGetTypeID(Ref), CFNumberGetTypeID(void), CFStringGetTypeID(void);
extern int CMBlockBufferCreateWithMemoryBlock(Ref, void *, size_t, Ref, const void *, size_t, size_t, uint32_t, Ref *);
extern int CMBlockBufferReplaceDataBytes(const void *, Ref, size_t, size_t);
extern int CMSampleBufferCreate(Ref, Ref, uint32_t, void *, void *, Ref, int, int, const void *, int, const void *, Ref *);
extern Ref CMSampleBufferGetSampleAttachmentsArray(Ref, uint32_t);
extern int CMDerivedObjectCreate(Ref, const void *, int, Ref *); extern void *CMBaseObjectGetDerivedStorage(Ref);
extern int FigCreatePixelBufferAttributesWithIOSurfaceSupport(Ref, int, Ref *);
extern int VTVideoEncoderGetClassID(void); extern Ref VTVideoEncoderGetCMBaseObject(Ref);
extern int VTRegisterVideoEncoder(uint32_t, void *), VTEncoderSessionSetPixelBufferAttributes(Ref, Ref);
extern int VTEncoderSessionCreateVideoFormatDescription(Ref, uint32_t, int, int, Ref, Ref *);
extern int VTEncoderSessionEmitEncodedFrame(Ref, Ref, int, uint32_t, Ref);
extern int CVPixelBufferLockBaseAddress(Ref, int), CVPixelBufferUnlockBaseAddress(Ref, int);
extern void *CVPixelBufferGetBaseAddress(Ref), *CVPixelBufferGetBaseAddressOfPlane(Ref, int);
extern size_t CVPixelBufferGetBytesPerRow(Ref), CVPixelBufferGetBytesPerRowOfPlane(Ref, int), CVPixelBufferGetWidth(Ref), CVPixelBufferGetHeight(Ref);
extern uint32_t CVPixelBufferGetPixelFormatType(Ref);

enum { kNotSupported = -12900, kNoMemory = -12904, kCannot = -12902, kUTF8 = 0x08000100, kInt = 3, kFloat = 5 };

struct encoder {
    Ref session, about;                                 /* the format that goes with every picture */
    iv_obj_t *codec;
    iv_mem_rec_t *parts;
    void *taken[64];                                    /* what was asked for them */
    uint32_t looked, lately;
    int least;                                          /* the finest step allowed now */
    int count, width, height, wide, high, rate, bits, keys, begun;
    uint8_t *picture, *stream;
    uint32_t room, number, key, failed, spent, copying, worst, bytes;
    uint8_t head[256];                                  /* avcC */
    int headSize;
};

static uint32_t now_us(void)
{
    static uint32_t base[2];

    if (!base[1])
        mach_timebase_info(base);
    return (uint32_t) (mach_absolute_time() * base[0] / base[1] / 1000);
}

/* Light and colour one after the other become a picture of light and one of colour with half as many lines. */
static void unpack(uint8_t *y, uint8_t *c, const uint8_t *from, uint32_t row, uint32_t to, uint32_t w, uint32_t h)
{
    uint32_t i, x;

    for (i = 0; i + 1 < h; i += 2, y += 2 * to, c += to, from += 2 * row) {
        const uint8_t *a = from, *b = from + row;

        for (x = 0; x + 16 <= w; x += 16, a += 32, b += 32) {
            uint8x16x2_t p, q;

            __builtin_prefetch(a + 128);
            __builtin_prefetch(b + 128);
            p = vld2q_u8(a);
            q = vld2q_u8(b);
            vst1q_u8(y + x, p.val[0]);
            vst1q_u8(y + to + x, q.val[0]);
            vst1q_u8(c + x, vrhaddq_u8(p.val[1], q.val[1]));
        }
        for (; x < w; x++, a += 2, b += 2)
            y[x] = a[0], y[to + x] = b[0], c[x] = (uint8_t) ((a[1] + b[1] + 1) >> 1);
    }
}

#define ASK(what, command, ...) do { \
        ih264e_ctl_set_##what##_ip_t i_ = { { .u4_size = sizeof(i_), .e_cmd = IVE_CMD_VIDEO_CTL, .e_sub_cmd = IVE_CMD_CTL_SET_##command, __VA_ARGS__ } }; \
        ih264e_ctl_set_##what##_op_t o_ = { { .u4_size = sizeof(o_) } }; \
        if (ih264e_api_function(e->codec, &i_, &o_) != IV_SUCCESS) { \
            syslog(3, "star264e: setting " #what ": %x", (unsigned) o_.s_ive_op.u4_error_code); \
            return -1; \
        } } while (0)
#define ALWAYS .u4_timestamp_low = ~0u, .u4_timestamp_high = ~0u

enum { kBorder = 4096 };                               /* the encoder reaches a little before and behind its buffers */

static void end(struct encoder *e)
{
    int i;

    if (e->parts)
        for (i = 0; i < e->count; i++)
            free(e->taken[i]);
    memset(e->taken, 0, sizeof(e->taken));
    free(e->parts);
    free(e->picture);
    free(e->stream);
    e->parts = NULL;
    e->picture = e->stream = NULL;
    e->codec = NULL;
}

/* One picture, or with none the headers. The number of bytes, negative: an error. */
static int encode(struct encoder *e, uint8_t *y, uint32_t sy, uint8_t *c, uint32_t sc, uint32_t id, int *type, uint8_t **at)
{
    ih264e_video_encode_ip_t i;
    ih264e_video_encode_op_t o;

    memset(&i, 0, sizeof(i));
    memset(&o, 0, sizeof(o));
    i.s_ive_ip.u4_size = sizeof(i);
    o.s_ive_op.u4_size = sizeof(o);
    i.s_ive_ip.e_cmd = IVE_CMD_VIDEO_ENCODE;
    i.s_ive_ip.s_inp_buf.u4_size = sizeof(i.s_ive_ip.s_inp_buf);
    i.s_ive_ip.s_inp_buf.e_color_fmt = IV_YUV_420SP_UV;
    i.s_ive_ip.s_inp_buf.apv_bufs[0] = y;
    i.s_ive_ip.s_inp_buf.apv_bufs[1] = c;
    i.s_ive_ip.s_inp_buf.au4_wd[0] = i.s_ive_ip.s_inp_buf.au4_wd[1] = e->width;
    i.s_ive_ip.s_inp_buf.au4_ht[0] = e->height;
    i.s_ive_ip.s_inp_buf.au4_ht[1] = e->height / 2;
    i.s_ive_ip.s_inp_buf.au4_strd[0] = sy;
    i.s_ive_ip.s_inp_buf.au4_strd[1] = sc;
    i.s_ive_ip.pv_bufs = y;
    i.s_ive_ip.u4_timestamp_low = id;
    i.s_ive_ip.s_out_buf.u4_size = sizeof(i.s_ive_ip.s_out_buf);
    i.s_ive_ip.s_out_buf.pv_buf = e->stream;
    i.s_ive_ip.s_out_buf.u4_bufsize = e->room;
    if (ih264e_api_function(e->codec, &i, &o) != IV_SUCCESS)
        return -(int) (o.s_ive_op.u4_error_code & 0xFFFFFF) - 1;
    if (type)
        *type = o.s_ive_op.u4_encoded_frame_type;
    *at = o.s_ive_op.s_out_buf.pv_buf;
    return o.s_ive_op.output_present ? o.s_ive_op.s_out_buf.u4_bytes : 0;
}

/* The next part of a stream with start codes. */
static uint8_t *unit(uint8_t *p, uint8_t *stop, uint32_t *n)
{
    uint8_t *q;

    for (; p + 3 < stop && (p[0] || p[1] || p[2] != 1); p++)
        ;
    if (p + 3 >= stop)
        return NULL;
    p += 3;
    for (q = p; q + 2 < stop && (q[0] || q[1] || q[2] > 1); q++)
        ;
    if (q + 2 >= stop)
        q = stop;
    *n = q - p;
    return p;
}

static int describe_stream(struct encoder *e)
{
    uint8_t *p, *first, *stop, *to = e->head;
    uint32_t n;
    int size, want;

    ASK(enc_mode, ENC_MODE, .e_enc_mode = IVE_ENC_MODE_HEADER, ALWAYS);
    size = encode(e, NULL, 0, NULL, 0, 0, NULL, &first);
    ASK(enc_mode, ENC_MODE, .e_enc_mode = IVE_ENC_MODE_PICTURE, ALWAYS);
    if (size <= 0)
        return -1;
    stop = first + size;
    *to++ = 1;
    to += 3;
    *to++ = 0xFF;
    for (want = 7; want < 9; want++)
        for (p = first; (p = unit(p, stop, &n)); p += n)
            if ((p[0] & 31) == want) {
                if (n > 100)
                    return -1;
                if (want == 7)
                    memcpy(e->head + 1, p + 1, 3);
                *to++ = want == 7 ? 0xE1 : 1;
                *to++ = 0;
                *to++ = (uint8_t) n;
                memcpy(to, p, n);
                to += n;
                break;
            }
    e->headSize = to - e->head;
    return e->headSize > 12 ? 0 : -1;
}

/* Below 11 the encoder tries every way of prediction, and in the dark all of it goes into the sensor's noise. */
static int least_qp = 26;
static int half_dots = 0;                               /* looks for movement by half a dot too */
int star264e_calm = 6;                                  /* see patch_avc.py */

/* Colour of a block, 8 rows of 16: hardly any difference? */
int star264e_same(const uint8_t *a, int sa, const uint8_t *b, int sb)
{
    uint16x8_t sum = vdupq_n_u16(0);
    uint8x16_t most = vdupq_n_u8(0);
    uint32x4_t four;
    uint8x8_t m;
    int y;

    for (y = 0; y < 8; y++, a += sa, b += sb) {
        uint8x16_t d = vabdq_u8(vld1q_u8(a), vld1q_u8(b));

        sum = vpadalq_u8(sum, d);
        most = vmaxq_u8(most, d);
    }
    four = vpaddlq_u16(sum);
    m = vmax_u8(vget_low_u8(most), vget_high_u8(most));
    m = vpmax_u8(m, m);
    m = vpmax_u8(m, m);
    m = vpmax_u8(m, m);
    return vgetq_lane_u32(four, 0) + vgetq_lane_u32(four, 1) + vgetq_lane_u32(four, 2) + vgetq_lane_u32(four, 3) <= (uint32_t) star264e_calm * 64 &&
           vget_lane_u8(m, 0) <= star264e_calm * 3;
}

static int quality(struct encoder *e, int least)
{
    int q = least < 28 ? 28 : least;

    ASK(qp, QP, .u4_i_qp = q, .u4_p_qp = q + 2, .u4_b_qp = q + 2, .u4_i_qp_min = least, .u4_i_qp_max = 48, .u4_p_qp_min = least, .u4_p_qp_max = 48,
        .u4_b_qp_min = least, .u4_b_qp_max = 48, ALWAYS);
    e->least = least;
    return 0;
}

/* The more noise, the longer a picture takes: then less of it is kept, so that the film goes on smoothly. */
static void pace(struct encoder *e, uint32_t us)
{
    int least = e->least;

    e->lately += us;
    if (++e->looked < 6)
        return;
    us = e->lately / 6;
    e->lately = e->looked = 0;
    if (us > 46000 && least < 34)
        least += 2;
    else if (us < 30000 && least > least_qp)
        least--;
    if (least != e->least)
        quality(e, least);
}

static int begin(struct encoder *e)
{
    ih264e_num_mem_rec_ip_t ni = { { sizeof(ni), IV_CMD_GET_NUM_MEM_REC } };
    ih264e_num_mem_rec_op_t no = { { sizeof(no) } };
    ih264e_fill_mem_rec_ip_t fi;
    ih264e_fill_mem_rec_op_t fo = { { sizeof(fo) } };
    ih264e_init_ip_t ii;
    ih264e_init_op_t io = { { sizeof(io) } };
    uint32_t mbs = e->wide * e->high / 256, level = mbs <= 396 ? 20 : mbs <= 1620 ? 30 : mbs <= 3600 ? 31 : 40, k;

    if (ih264e_api_function(NULL, &ni, &no) != IV_SUCCESS)
        return -1;
    e->count = no.s_ive_op.u4_num_mem_rec;
    e->parts = e->count <= 64 ? malloc(e->count * sizeof(iv_mem_rec_t)) : NULL;
    if (!e->parts)
        return -2;
    memset(e->parts, 0, e->count * sizeof(iv_mem_rec_t));
    for (k = 0; k < e->count; k++)
        e->parts[k].u4_size = sizeof(iv_mem_rec_t);
    memset(&fi, 0, sizeof(fi));
    fi.s_ive_ip.u4_size = sizeof(fi);
    fi.s_ive_ip.e_cmd = IV_CMD_FILL_NUM_MEM_REC;
    fi.s_ive_ip.ps_mem_rec = e->parts;
    fi.s_ive_ip.u4_num_mem_rec = e->count;
    fi.s_ive_ip.u4_max_wd = e->wide;
    fi.s_ive_ip.u4_max_ht = e->high;
    fi.s_ive_ip.u4_max_level = level;
    fi.s_ive_ip.e_color_format = IV_YUV_420SP_UV;
    fi.s_ive_ip.u4_max_ref_cnt = 1;
    fi.s_ive_ip.u4_max_srch_rng_x = fi.s_ive_ip.u4_max_srch_rng_y = 256;   /* its table of vector lengths is always made for 256 */
    if (ih264e_api_function(NULL, &fi, &fo) != IV_SUCCESS) {
        syslog(3, "star264e: sizes: %x", (unsigned) fo.s_ive_op.u4_error_code);
        return -3;
    }
    for (k = 0; k < e->count; k++) {
        uint32_t a = e->parts[k].u4_mem_alignment < 16 ? 16 : e->parts[k].u4_mem_alignment, n = e->parts[k].u4_mem_size + a + 2 * kBorder;
        uint8_t *p = malloc(n);

        if (!p)
            return -2;
        memset(p, 0xA5, n);
        e->taken[k] = p;
        e->parts[k].pv_base = (void *) (((uintptr_t) p + kBorder + a - 1) & ~(uintptr_t) (a - 1));      /* it reaches a little before and behind */
        memset(e->parts[k].pv_base, 0, e->parts[k].u4_mem_size);
    }
    e->codec = e->parts[0].pv_base;
    e->codec->u4_size = sizeof(iv_obj_t);
    e->codec->pv_fxns = (void *) ih264e_api_function;
    memset(&ii, 0, sizeof(ii));
    ii.s_ive_ip.u4_size = sizeof(ii);
    ii.s_ive_ip.e_cmd = IV_CMD_INIT;
    ii.s_ive_ip.u4_num_mem_rec = e->count;
    ii.s_ive_ip.ps_mem_rec = e->parts;
    ii.s_ive_ip.u4_max_wd = e->wide;
    ii.s_ive_ip.u4_max_ht = e->high;
    ii.s_ive_ip.u4_max_level = level;
    ii.s_ive_ip.u4_max_ref_cnt = 1;
    ii.s_ive_ip.e_inp_color_fmt = ii.s_ive_ip.e_recon_color_fmt = IV_YUV_420SP_UV;
    ii.s_ive_ip.e_rc_mode = IVE_RC_STORAGE;
    ii.s_ive_ip.u4_max_framerate = 120000;
    ii.s_ive_ip.u4_max_bitrate = 20000000;
    ii.s_ive_ip.e_content_type = IV_PROGRESSIVE;
    ii.s_ive_ip.u4_max_srch_rng_x = ii.s_ive_ip.u4_max_srch_rng_y = 256;
    ii.s_ive_ip.e_arch = ARCH_ARM_A9Q;
    ii.s_ive_ip.e_soc = SOC_GENERIC;
    if (ih264e_api_function(e->codec, &ii, &io) != IV_SUCCESS) {
        syslog(3, "star264e: start: %x", (unsigned) io.s_ive_op.u4_error_code);
        return -4;
    }
    ASK(num_cores, NUM_CORES, .u4_num_cores = 1, ALWAYS);
    ASK(dimensions, DIMENSIONS, .u4_wd = e->width, .u4_ht = e->height, ALWAYS);
    ASK(frame_rate, FRAMERATE, .u4_src_frame_rate = e->rate, .u4_tgt_frame_rate = e->rate, ALWAYS);
    ASK(ipe_params, IPE_PARAMS, .u4_enable_intra_4x4 = 0, .u4_enc_speed_preset = IVE_FASTEST, ALWAYS);
    ASK(bitrate, BITRATE, .u4_target_bitrate = e->bits, ALWAYS);
    if (quality(e, least_qp))
        return -1;
    ASK(air_params, AIR_PARAMS, .e_air_mode = IVE_AIR_MODE_NONE, .u4_air_refresh_period = 30, ALWAYS);
    ASK(vbv_params, VBV_PARAMS, .u4_vbv_buffer_delay = 1000, ALWAYS);
    ASK(me_params, ME_PARAMS, .u4_me_speed_preset = 100, .u4_enable_hpel = half_dots, .u4_enable_fast_sad = 1, .u4_srch_rng_x = 16, .u4_srch_rng_y = 16, ALWAYS);
    ASK(gop_params, GOP_PARAMS, .u4_i_frm_interval = e->keys, .u4_idr_frm_interval = e->keys, ALWAYS);
    ASK(deblock_params, DEBLOCK_PARAMS, .u4_disable_deblock_level = 4, ALWAYS);
    ASK(profile_params, PROFILE_PARAMS, .e_profile = IV_PROFILE_BASE, ALWAYS);
    e->room = e->wide * e->high * 3 / 2 + 65536;
    e->stream = malloc(e->room);
    e->picture = malloc(e->wide * e->high * 3 / 2);
    if (!e->stream || !e->picture)
        return -2;
    return describe_stream(e);
}

#ifndef ENC_TEST
static Ref number(int32_t v) { return CFNumberCreate(NULL, kInt, &v); }

static void put(Ref dict, Ref key, Ref v)
{
    CFDictionarySetValue(dict, key, v);
    CFRelease(v);
}

static Ref dictionary(void) { return CFDictionaryCreateMutable(NULL, 0, kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks); }

static struct encoder *mine(Ref me) { return CMBaseObjectGetDerivedStorage(VTVideoEncoderGetCMBaseObject(me)); }

int start_real(Ref me, Ref session, int width, int height, Ref source)
{
    struct encoder *e = mine(me);
    static const int32_t forms[] = { 'yuvs', '420v' };
    Ref want, full = NULL, n[2], list;
    int r;

    e->session = session;
    e->width = width & ~1;
    e->height = height & ~1;
    e->wide = (width + 15) & ~15;
    e->high = (height + 15) & ~15;
    if (width < 64 || height < 64 || width > 1920 || height > 1920 || width * height > 1920 * 1088)
        return kCannot;
    n[0] = number(forms[0]);
    n[1] = number(forms[1]);
    list = CFArrayCreate(NULL, n, 2, kCFTypeArrayCallBacks);
    CFRelease(n[0]);
    CFRelease(n[1]);
    want = dictionary();
    put(want, kCVPixelBufferPixelFormatTypeKey, list);
    put(want, kCVPixelBufferWidthKey, number(width));
    put(want, kCVPixelBufferHeightKey, number(height));
    if ((r = FigCreatePixelBufferAttributesWithIOSurfaceSupport(want, 1, &full)) == 0) {
        r = VTEncoderSessionSetPixelBufferAttributes(session, full);
        CFRelease(full);
    }
    CFRelease(want);
    syslog(3, "star264e: %dx%d: %d", width, height, r);
    return r;
}

/* With the first picture, when all the wishes are known. */
static int first(struct encoder *e)
{
    Ref key, atoms, extra;
    int r;

    if (!e->rate)
        e->rate = 30;
    if (!e->bits)
        e->bits = e->width * e->height * 6;
    if (e->keys < 2)
        e->keys = e->rate;
    r = begin(e);
    if (!r) {
        key = CFStringCreateWithCString(NULL, "avcC", kUTF8);
        atoms = dictionary();
        put(atoms, key, CFDataCreate(NULL, e->head, e->headSize));
        CFRelease(key);
        extra = dictionary();
        put(extra, kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms, atoms);
        put(extra, kCMFormatDescriptionExtension_FormatName, CFStringCreateWithCString(NULL, "H.264", kUTF8));
        r = VTEncoderSessionCreateVideoFormatDescription(e->session, 'avc1', e->width, e->height, extra, &e->about);
        CFRelease(extra);
    }
    syslog(3, "star264e: begins %dx%d, %d a second, %d bits, a key every %d, header %d bytes: %d", e->width, e->height, e->rate, e->bits, e->keys, e->headSize, r);
    return r;
}

int frame_real(Ref me, Ref frame, Ref picture, Time at, Time length, Ref wishes, uint32_t *info)
{
    struct encoder *e = mine(me);
    uint32_t t = now_us(), copied = 0, form, n, total = 0, size;
    uint8_t *y, *c, *p, *stop, *found;
    uint32_t sy, sc;
    Ref block = NULL, sample = NULL;
    int r = 0, type = 0, got = 0, key = 0;
    struct { Time length, at, decode; } when = { length, at, kCMTimeInvalid };

    if (!e->begun) {
        e->begun = 1;
        if ((r = first(e))) {
            end(e);
            r = kCannot;
        }
    }
    if (!e->codec || !e->about || !picture) {
        r = kCannot;
        goto done;
    }
    if (wishes && CFDictionaryGetValue(wishes, kVTEncodeFrameOptionKey_ForceKeyFrame) == kCFBooleanTrue) {
        ih264e_ctl_set_frame_type_ip_t i = { { .u4_size = sizeof(i), .e_cmd = IVE_CMD_VIDEO_CTL, .e_sub_cmd = IVE_CMD_CTL_SET_FRAMETYPE, .e_frame_type = IV_IDR_FRAME, ALWAYS } };
        ih264e_ctl_set_frame_type_op_t o = { { .u4_size = sizeof(o) } };

        ih264e_api_function(e->codec, &i, &o);
    }
    if ((r = CVPixelBufferLockBaseAddress(picture, 1)))
        goto done;
    form = CVPixelBufferGetPixelFormatType(picture);
    if (CVPixelBufferGetWidth(picture) < e->width || CVPixelBufferGetHeight(picture) < e->height || (form != 'yuvs' && form != 'yuvf' && form != '420v' && form != '420f'))
        r = kCannot;
    else {
        if (form == 'yuvs' || form == 'yuvf') {
            sy = sc = e->wide;
            y = e->picture;
            c = y + e->wide * e->high;
            unpack(y, c, CVPixelBufferGetBaseAddress(picture), CVPixelBufferGetBytesPerRow(picture), sy, e->width, e->height);
        } else {
            y = CVPixelBufferGetBaseAddressOfPlane(picture, 0);
            c = CVPixelBufferGetBaseAddressOfPlane(picture, 1);
            sy = CVPixelBufferGetBytesPerRowOfPlane(picture, 0);
            sc = CVPixelBufferGetBytesPerRowOfPlane(picture, 1);
        }
        copied = now_us() - t;
        got = encode(e, y, sy, c, sc, e->number++, &type, &found);
        if (got <= 0)
            r = kCannot;
    }
    CVPixelBufferUnlockBaseAddress(picture, 1);
    if (r)
        goto done;
    /* Lengths in place of the start codes; headers are in the format already. */
    stop = found + got;
    for (p = found; (p = unit(p, stop, &n)); p += n)
        if ((p[0] & 31) == 1 || (p[0] & 31) == 5)
            total += 4 + n;
    if (!total) {
        r = kCannot;
        goto done;
    }
    if ((r = CMBlockBufferCreateWithMemoryBlock(NULL, NULL, total, NULL, NULL, 0, total, 1, &block)))
        goto done;
    for (p = found, size = 0; !r && (p = unit(p, stop, &n)); p += n)
        if ((p[0] & 31) == 1 || (p[0] & 31) == 5) {
            uint8_t length_[4] = { n >> 24, n >> 16, n >> 8, n };

            key |= (p[0] & 31) == 5;
            r = CMBlockBufferReplaceDataBytes(length_, block, size, 4);
            if (!r)
                r = CMBlockBufferReplaceDataBytes(p, block, size + 4, n);
            size += 4 + n;
        }
    if (!r)
        r = CMSampleBufferCreate(NULL, block, 1, NULL, NULL, e->about, 1, 1, &when, 1, &total, &sample);
    if (!r && !key) {
        Ref list = CMSampleBufferGetSampleAttachmentsArray(sample, 1);

        if (list)
            CFDictionarySetValue(CFArrayGetValueAtIndex(list, 0), kCMSampleAttachmentKey_NotSync, kCFBooleanTrue);
    }
done:
    t = now_us() - t;
    if (!r && e->number > 1)
        pace(e, t);
    e->spent += t;
    e->copying += copied;
    e->bytes += total;
    if (t > e->worst)
        e->worst = t;
    if (r) {
        if (e->failed++ < 20)
            syslog(3, "star264e: picture %d: %d, encoder says %x", (int) e->number, r, -got);
    } else if (e->number == 1 || e->number % 60 == 0) {
        int k = e->number == 1 ? 1 : 60;

        syslog(3, "star264e: %d pictures, %d failed; the last ones %d us each, %d of it for the form, longest %d, %d bytes each, step %d", (int) e->number, (int) e->failed,
               (int) e->spent / k, (int) e->copying / k, (int) e->worst, (int) e->bytes / k, e->least);
        e->spent = e->copying = e->worst = e->bytes = 0;
    }
    VTEncoderSessionEmitEncodedFrame(e->session, frame, r, info ? *info : 0, r ? NULL : sample);
    if (sample)
        CFRelease(sample);
    if (block)
        CFRelease(block);
    return r;
}

int complete_real(Ref me) { return 0; }

static Ref known(int i)
{
    switch (i) {
    case 0: return kVTCompressionPropertyKey_AverageBitRate;
    case 1: return kVTCompressionPropertyKey_ExpectedFrameRate;
    case 2: return kVTCompressionPropertyKey_MaxKeyFrameInterval;
    case 3: return kVTCompressionPropertyKey_AverageDataRate;
    case 4: return kVTCompressionPropertyKey_ProfileLevel;
    case 5: return kVTCompressionPropertyKey_AllowTemporalCompression;
    case 6: return kVTCompressionPropertyKey_AllowFrameReordering;
    case 7: return kVTCompressionPropertyKey_RealTime;
    case 8: return kVTCompressionPropertyKey_MaxFrameDelayCount;
    case 9: return kVTCompressionPropertyKey_NumberOfPendingFrames;
    }
    return NULL;
}

int supported_real(Ref me, Ref *to)
{
    Ref d = dictionary(), k;
    int i;

    for (i = 0; (k = known(i)); i++)
        put(d, k, dictionary());
    *to = d;
    return 0;
}

static void text(Ref v, char *to, int n)
{
    double x = 0;

    to[0] = 0;
    if (!v)
        return;
    if (CFGetTypeID(v) == CFStringGetTypeID())
        CFStringGetCString(v, to, n, kUTF8);
    else if (CFGetTypeID(v) == CFNumberGetTypeID() && CFNumberGetValue(v, 13, &x))
        snprintf(to, n, "%d/1000", (int) (x * 1000));
    else
        snprintf(to, n, "%s", v == kCFBooleanTrue ? "yes" : "something");
}

int set_real(Ref me, Ref key, Ref v)
{
    struct encoder *e = CMBaseObjectGetDerivedStorage(me);
    char name[64], what[64];
    int i;
    float f = 0;
    Ref k;

    text(key, name, sizeof(name));
    text(v, what, sizeof(what));
    for (i = 0; (k = known(i)) && !CFEqual(k, key); i++)
        ;
    syslog(3, "star264e: %s = %s%s", name, what, k ? "" : " (not known here)");
    if (!k)
        return kNotSupported;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID())
        CFNumberGetValue(v, kFloat, &f);
    switch (i) {
    case 0: case 3:
        e->bits = i ? (int) f * 8 : (int) f;
        if (e->bits < 100000 || e->bits > 12000000)
            e->bits = e->bits < 100000 ? 0 : 12000000;
        if (e->codec && e->bits)
            ASK(bitrate, BITRATE, .u4_target_bitrate = e->bits, ALWAYS);
        break;
    case 1:
        e->rate = f < 1 ? 0 : f > 60 ? 60 : (int) (f + 0.5f);
        break;
    case 2:
        e->keys = f < 1 || f > 300 ? 0 : (int) f;
        break;
    }
    return 0;
}

int get_real(Ref me, Ref key, Ref allocator, Ref *to)
{
    struct encoder *e = CMBaseObjectGetDerivedStorage(me);

    *to = NULL;
    if (CFEqual(key, kVTCompressionPropertyKey_NumberOfPendingFrames) || CFEqual(key, kVTCompressionPropertyKey_MaxFrameDelayCount))
        *to = number(0);
    else if (CFEqual(key, kVTCompressionPropertyKey_AverageBitRate))
        *to = number(e->bits);
    else if (CFEqual(key, kVTCompressionPropertyKey_ExpectedFrameRate))
        *to = number(e->rate);
    return *to ? 0 : kNotSupported;
}

void finish_real(Ref me)
{
    struct encoder *e = CMBaseObjectGetDerivedStorage(me);

    if (e->number)
        syslog(3, "star264e: ends after %d pictures, %d failed", (int) e->number, (int) e->failed);
    end(e);
    if (e->about)
        CFRelease(e->about);
    e->about = NULL;
}

Ref describe_real(Ref me)
{
    return CFStringCreateWithCString(NULL, "<star264e>", kUTF8);
}

/* iOS keeps the stack on 4 bytes, code made for other systems counts on 8 or 16. The arguments on it, up to 14 words, are copied. */
#define ENTRY(name) \
    __attribute__((naked)) void name(void) { __asm__( \
        "push {r4, r5, r6, lr}\n mov r4, sp\n sub sp, #64\n mov ip, sp\n bic ip, ip, #15\n mov sp, ip\n" \
        "push {r0, r1, r2, r3}\n add r5, r4, #16\n add r6, sp, #16\n" \
        "vld1.32 {d0-d3}, [r5]!\n vst1.32 {d0-d3}, [r6]!\n vld1.32 {d0-d2}, [r5]\n vst1.32 {d0-d2}, [r6]\n" \
        "pop {r0, r1, r2, r3}\n bl " #name "_real\n mov sp, r4\n pop {r4, r5, r6, pc}"); }
ENTRY(start)
ENTRY(complete)
ENTRY(supported)
ENTRY(finish)
ENTRY(describe)
ENTRY(get)
ENTRY(set)
ENTRY(create)

/*
 * A CMTime begins with 8 bytes that this compiler would put on an even word, iOS does not: here they are words, so
 * at: r3 and 5 on the stack, length: the next 6, wishes and info behind them.
 */
ENTRY(frame)

static const void *const base_class[] = { (void *) 1, (void *) sizeof(struct encoder), 0, 0, finish, describe, get, set, 0 };
static const void *const encoder_class[] = { (void *) 1, start, frame, complete, supported, 0, 0, 0, 0 };
static const void *const table[] = { 0, base_class, encoder_class, 0 };

int create_real(uint32_t codec, Ref allocator, Ref *to)
{
    Ref d = NULL;
    int r = CMDerivedObjectCreate(allocator, table, VTVideoEncoderGetClassID(), &d);

    if (!r)
        memset(CMBaseObjectGetDerivedStorage(d), 0, sizeof(struct encoder));
    *to = r ? NULL : d;
    return r;
}

__attribute__((visibility("default"))) void H264H4EncoderRegister(void)
{
    VTRegisterVideoEncoder('avc1', create);
}

#else
/* As a Linux program in TWRP: a picture that moves is encoded; how long, how big, and the stream to look at. */
#include <stdlib.h>
#include <time.h>
#include <signal.h>
#include <sys/time.h>
#include <ucontext.h>
static uint32_t seen[1 << 16];
static void tick(int n, siginfo_t *i, void *u) { uint32_t pc = ((ucontext_t *) u)->uc_mcontext.arm_pc; seen[(pc >> 5) & 0xFFFF]++; }
int mach_timebase_info(uint32_t *b) { b[0] = b[1] = 1; return 0; }
uint64_t mach_absolute_time(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
void syslog(int l, const char *f, ...) { __builtin_va_list a; __builtin_va_start(a, f); vprintf(f, a); puts(""); __builtin_va_end(a); }

int main(int argc, char **argv)
{
    static struct encoder ee, *e = &ee;
    int w = argc > 1 ? atoi(argv[1]) : 640, h = argc > 2 ? atoi(argv[2]) : 480, i, x, y, r, type, sum = 0, most = 0, bytes = 0, copy = 0, keys = 0;
    uint8_t *big, *at;
    FILE *f = fopen("/tmp/test.h264", "wb");

    e->width = w, e->height = h, e->wide = (w + 15) & ~15, e->high = (h + 15) & ~15;
    e->rate = 30, e->bits = argc > 3 ? atoi(argv[3]) : 3500000, e->keys = 30;
    if (argc > 5)
        least_qp = atoi(argv[5]);
    if (argc > 7)
        half_dots = atoi(argv[6]), star264e_calm = atoi(argv[7]);
    r = begin(e);
    printf("begin %d, header %d\n", r, e->headSize);
    if (r)
        return 1;
    fwrite(e->stream, 1, 0, f);
    {
        static const uint8_t code[4] = { 0, 0, 0, 1 };
        int n = e->head[7], m;
        fwrite(code, 1, 4, f), fwrite(e->head + 8, 1, n, f);
        m = e->head[8 + n + 2];
        fwrite(code, 1, 4, f), fwrite(e->head + 8 + n + 3, 1, m, f);
    }
    /* Clouds and a little noise, twice as wide, as a camera would give them. */
    big = malloc((w + 256) * 2 * (h + 64));
    srand(1);
    for (y = 0; y < h + 64; y++)
        for (x = 0; x < w + 256; x++) {
            uint8_t *p = big + (y * (w + 256) + x) * 2;
            int v = 110 + (((x * 3) ^ (y * 2)) & 63) + ((x / 40 + y / 30) & 1) * 40;

            p[0] = v + rand() % 5;
            p[1] = 128 + ((x / 32) & 3) * 12 - ((y / 32) & 3) * 9;
        }
    if (argc > 4) {                                     /* real pictures, there and back */
        FILE *g = fopen(argv[4], "rb");

        free(big);
        big = malloc(w * h * 2 * 30);
        if (!g || fread(big, w * h * 2, 30, g) != 30)
            return 2;
        fclose(g);
    }
    {
        struct sigaction sa = { .sa_sigaction = tick, .sa_flags = SA_SIGINFO | SA_RESTART };
        struct itimerval it = { { 0, 1000 }, { 0, 1000 } };

        sigaction(SIGPROF, &sa, NULL);
        setitimer(ITIMER_PROF, &it, NULL);
    }
    for (i = 0; i < 90; i++) {
        uint32_t t = now_us(), c;
        int dx = (i * 2) % 250 & ~1, dy = i / 3, k = i % 58;

        if (argc > 4)
            unpack(e->picture, e->picture + e->wide * e->high, big + (k < 30 ? k : 58 - k) * w * h * 2, w * 2, e->wide, w, h);
        else
            unpack(e->picture, e->picture + e->wide * e->high, big + (dy * (w + 256) + dx) * 2, (w + 256) * 2, e->wide, w, h);
        c = now_us() - t;
        r = encode(e, e->picture, e->wide, e->picture + e->wide * e->high, e->wide, i, &type, &at);
        t = now_us() - t;
        if (r <= 0) {
            printf("picture %d: %d\n", i, r);
            continue;
        }
        if (type == IV_IDR_FRAME)
            keys++;
        fwrite(at, 1, r, f);
        if (i && argc > 8)
            pace(e, t);
        sum += t, copy += c, bytes += r, most = t > most ? t : most;
    }
    fclose(f);
    f = fopen("/tmp/prof.txt", "w");
    for (i = 0; i < 1 << 16; i++)
        if (seen[i])
            fprintf(f, "%x %u\n", i << 5, (unsigned) seen[i]);
    fclose(f);
    printf("%dx%d: %d us each, %d for the form, longest %d, %d bytes each, %d keys, step %d\n", w, h, sum / 90, copy / 90, most, bytes / 90, keys, e->least);
    end(e);
    return 0;
}
#endif
