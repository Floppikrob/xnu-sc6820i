/* Interface of /dev/fb0 and /dev/touch0, shared with user programs. */
#ifndef _SC6820I_UI_H_
#define _SC6820I_UI_H_

struct sc_fb_info { unsigned int width, height, row_bytes, depth; };

/* Copies w x h pixels from pixels (stride in pixels) into the hidden frame. */
struct sc_fb_blit { unsigned int pixels, stride, x, y, w, h; };

#define FBIOINFO        0x40105301u     /* _IOR('S', 1, struct sc_fb_info) */
#define FBIOBLIT        0x80185302u     /* _IOW('S', 2, struct sc_fb_blit) */
#define FBIOFLIP        0x40045303u     /* _IOR('S', 3, unsigned int): shows the hidden frame, returns flips that timed out */
#define FBIOBACKLIGHT   0x80045304u     /* _IOW('S', 4, unsigned int): 0..255 */
#define FBIOALIVE       0x20005305u     /* _IO('S', 5): postpones the watchdog without drawing */

enum { TOUCH_UP, TOUCH_DOWN, TOUCH_MOVE, TOUCH_KEY_UP, TOUCH_KEY_DOWN };

/* read() returns whole events and waits for the first; key 0 is Menu, key 1 is Back. */
struct sc_touch_event { unsigned int ms; unsigned short kind, id, x, y, width, zero; };

#endif
