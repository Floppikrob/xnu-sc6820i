/* Runs the touch driver core against a model of the I2C block and the Zinitix chip. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint64_t now; static uint32_t ctl, last, intr, divider;
static uint16_t mem[0x10000]; static uint16_t ptr; static int phase, count, reading, started, absent, stuck, corrupt, line, bad, stops, starts, badwr;
static uint8_t buf[8];
static uint64_t touch_us(void) { return now += 2; }
static int touch_irq_low(void) { return line; }
static uint8_t chip_byte(int i) {
    uint16_t a = (uint16_t)(ptr + i / 2), v = mem[a];
    if (ptr == 0x16C) { uint16_t s = 0; for (int k = 0; k < mem[0x16A]; k++) s = (uint16_t)(s + mem[0x80 + k]); v = corrupt ? (corrupt--, (uint16_t)(s + 1)) : s; }
    return (uint8_t)(i & 1 ? v >> 8 : v);
}
static void chip_stop(void) {
    stops++;
    if (reading || count < 2) return;
    ptr = (uint16_t)(buf[0] | buf[1] << 8);
    if (count == 2) { if (ptr == 3) line = 0; return; }
    if (count != 4) { bad++; printf("bad write length %d\n", count); return; }
    uint16_t v = (uint16_t)(buf[2] | buf[3] << 8);
    if (ptr >= 0x1D0 && ptr < 0xC000) badwr++;
    if (ptr == 0xC001 && v == 1) { started = 1; mem[0x12C] = 0x55AA; }
    mem[ptr] = v;
}
static uint32_t i2c_rd(uint32_t o) { return o == 0 ? (ctl | intr) : o == 4 ? last : 0; }
static void i2c_wr(uint32_t o, uint32_t v) {
    if (o == 0) ctl = v & 0x18; if (o == 8) divider = v;
    if (o != 4) return;
    if (v & 1) { intr = 0; last = v & 0xFF00; return; }
    if (!(v & 0xC)) { phase = 0; return; }
    if (!(ctl & 0x10) || stuck) return;
    if (intr) { bad++; printf("command before the last one was acknowledged\n"); }
    intr = 1; last = v & 0xFF00;
    if (v & 0x20) { starts++; uint32_t a = v >> 8; if ((a >> 1) != 0x20 || absent) { last |= 0x40; return; } reading = a & 1; count = 0; phase = 1; return; }
    if (!phase) { last |= 0x40; return; }
    if (v & 4) { if (count < 8) buf[count] = (uint8_t)(v >> 8); count++; }
    else { last = (uint32_t) chip_byte(count++) << 8; if (!!(v & 2) != !!(v & 0x10)) { bad++; printf("last byte must be NACKed\n"); } }
    if (v & 0x10) { chip_stop(); phase = 0; }
}
#include "sc6820i_touch_core.h"
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static void report(uint16_t st, int x0, int y0, int e0, int x1, int y1, int e1, uint16_t icon) {
    mem[0x80] = st; mem[0x81] = 1; mem[0x82] = x0; mem[0x83] = y0; mem[0x84] = 20 | e0 << 8; mem[0x85] = x1; mem[0x86] = y1; mem[0x87] = 9 | e1 << 8; mem[0xAA] = icon; line = 1; }
int main(void) {
    struct zt_state s; memset(&s, 0, sizeof s);
    mem[0xCC00] = 0xE200; mem[0x14] = 0x21; mem[0x12] = 2; i2c_setup(64); CHECK(divider == 64);
    absent = 1; CHECK(zt_start(480, 800) == 1); absent = 0; stuck = 1; CHECK(zt_start(480, 800) == 1); stuck = 0;
    mem[0xCC00] = 0x1234; CHECK(zt_start(480, 800) == 3); mem[0xCC00] = 0xE200;
    int e = zt_start(480, 800); printf("start %d chip %04x hw %04x fw %u sum %u\n", e, zt.chip, zt.hw_id, zt.firmware, zt.use_sum);
    CHECK(!e && started && zt.use_sum && mem[0xC0] == 480 && mem[0xC1] == 800 && mem[0xF0] == 0x800F && mem[0x15] == 2);
    CHECK(zt_poll(&s, 480, 800) == 0);
    report(0x0803, 100, 200, 3, 0, 0, 0, 0); CHECK(zt_poll(&s, 480, 800) == 1 && !line && s.finger[0].down && s.finger[0].x == 100 && s.finger[0].y == 200 && s.finger[0].width == 20 && !s.finger[1].down);
    report(0x0805, 480, 800, 5, 7, 8, 3, 0); CHECK(zt_poll(&s, 480, 800) == 1 && s.finger[0].x == 479 && s.finger[0].y == 799 && s.finger[1].down && s.finger[1].x == 7);
    report(0x0804, 5000, 9000, 5, 9, 9, 5, 0); CHECK(zt_poll(&s, 480, 800) == 1 && s.finger[0].x == 479 && s.finger[1].x == 9);
    corrupt = 1; report(0x0804, 50, 60, 5, 9, 9, 5, 0); CHECK(zt_poll(&s, 480, 800) == -4 && line && s.finger[0].x == 479); CHECK(zt_poll(&s, 480, 800) == 1 && s.finger[0].x == 50);
    report(0x0008, 50, 60, 8, 9, 9, 8, 0); CHECK(zt_poll(&s, 480, 800) == 1 && !s.finger[0].down && !s.finger[1].down);
    report(0x8000, 0, 0, 0, 0, 0, 0, 0x0002); CHECK(zt_poll(&s, 480, 800) == 1 && s.buttons == 2);
    report(0x8000, 0, 0, 0, 0, 0, 0, 0x0200); CHECK(zt_poll(&s, 480, 800) == 1 && s.buttons == 0);
    report(0, 0, 0, 0, 0, 0, 0, 0); CHECK(zt_poll(&s, 480, 800) == 0 && !line);
    mem[0x60] = 19; mem[0x61] = 10; CHECK(!zt_set_mode(3, 0) && mem[0x10] == 3 && zt_write(0x10, 7) == -3 && zt.fresh == 2); zt.fresh = 0;
    report(0x0803, 111, 222, 3, 0, 0, 0, 0); CHECK(zt_poll(&s, 480, 800) == 1 && !line && s.finger[0].x == 111 && !zt.maps);
    CHECK(!zt_set_mode(3, 1));
    /* rubbish first: thrown away, answered, and the state stays */
    for (int i = 0; i < 2; i++) { mem[0x200 + 190] = 0xFFFF; line = 1; CHECK(!zt_poll(&s, 480, 800) && !line && s.finger[0].x == 111); }
    line = 1; CHECK(zt_poll(&s, 480, 800) == -5 && !line && s.finger[0].x == 111 && !zt.fresh); zt.maps = 0;
    for (int i = 0; i < 8; i++) mem[0x200 + 190 + i] = mem[0x80 + i]; mem[0x200 + 192] = 333; line = 1;
    CHECK(zt_poll(&s, 480, 800) == 1 && !line && s.finger[0].x == 333 && zt.maps == 1);
    zt.whole = 2; line = 1; mem[0x200 + 192] = 334; CHECK(zt_poll(&s, 480, 800) == 1 && !line && s.finger[0].x == 334);
    zt.whole = 3; line = 1; mem[0x82] = 112; CHECK(zt_poll(&s, 480, 800) == 1 && !line && s.finger[0].x == 112); CHECK(!zt_set_mode(0, 0) && !zt.whole);
    report(0xFFFF, 0, 0, 0, 0, 0, 0, 0); CHECK(zt_poll(&s, 480, 800) == -5);
    line = 1; absent = 1; CHECK(zt_poll(&s, 480, 800) == -2); absent = 0; report(0x0803, 1, 2, 3, 0, 0, 0, 0); CHECK(zt_poll(&s, 480, 800) == 1 && s.finger[0].x == 1);
    int n = starts; uint16_t no[] = {0x0005, 0x0007, 0x0008, 0x000F, 0x01D0, 0x01D1, 0x01D2, 0xC003, 0x0018};
    for (unsigned i = 0; i < sizeof no / 2; i++) { CHECK(zt_write(no[i], 1) == -3); CHECK(zt_command(no[i]) == -3); } CHECK(starts == n && !badwr);
    printf(bad ? "%d checks FAILED\n" : "all checks passed\n", bad); return bad != 0;
}
