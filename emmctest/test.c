/* Runs the driver core against a model of the controller and card. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint32_t r[64]; static uint64_t now; static int state, fail_at = -1, reads, written, cmds[64], tries, width = 1, timing, narrow, slowonly, type = 7;
static uint32_t dat[128 * 256], dn, dp, wbuf[128 * 256], wn, wp, wat, wfail, busy; static int wdone;
static int emmc_may_write(uint32_t s, uint32_t n) { return s >= 9000 && s < 9500 && n <= 9500 - s; } enum { IDLE, READY, IDENT, STBY, TRAN };
static uint32_t pat(uint32_t s, uint32_t i) { return s * 2654435761u ^ i * 40503u; }
static uint64_t emmc_us(void) { return now += 3; }
static uint32_t emmc_rd(uint32_t o) {
    if (o == 0x20) { uint32_t v = dat[dp++]; if (dp % 128 == 0 ) { if (dp < dn) r[12] |= 0x20; else r[12] |= 2; } return v; }
    if (o == 0xFC) return 0x00020000u;
    return r[o / 4];
}
static void command(uint32_t v) {
    uint32_t c = v >> 24, a = r[2], i, n = r[1] >> 16; cmds[c]++;
    r[12] |= 1; r[4] = 0x900;
    switch (c) {
    case 0: state = IDLE; break;
    case 1: r[4] = ++tries < 5 ? 0x00FF8080u : 0xC0FF8080u; if (tries >= 5) state = READY; break;
    case 2: if (state != READY) goto bad; state = IDENT; break;
    case 3: if (state != IDENT) goto bad; state = STBY; break;
    case 9: if (state != STBY) goto bad; break;
    case 7: if (state != STBY) goto bad; state = TRAN; r[12] |= 2; break;
    case 12: r[12] |= 2; break;
    case 13: if (busy) { busy--; r[4] = 0xE00; } break;
    case 6: if (state != TRAN || a >> 24 != 3) goto bad;
        if ((a >> 16 & 255) == 183) width = (a >> 8 & 255) == 2 ? 8 : 1; else if ((a >> 16 & 255) == 185) timing = a >> 8 & 255; else goto bad;
        r[12] |= 2; busy = 2; break;
    case 24: case 25:
        if (state != TRAN || (r[1] & 0xFFF) != 0x200 || busy) goto bad;
        if (c == 25 && (v & 0xFFFF) != 0x26) goto bad;
        if (c == 24 && ((v & 0xFFFF) || n != 1)) goto bad;
        if (wfail) { wfail--; r[12] = 0x00208000u; return; }
        wn = n * 128; wp = 0; wat = a; r[12] |= 0x10; break;
    case 8: case 17: case 18:
        if (state != TRAN || (r[1] & 0xFFF) != 0x200) goto bad;
        if (c == 18 && (v & 0xFFFF) != 0x36) goto bad;
        if (c != 18 && n != 1) goto bad;
        if (++reads == fail_at) { r[12] = 0x00208000u; return; }
        dn = n * 128; dp = 0;
        for (i = 0; i < dn; i++) dat[i] = pat(a + i / 128, i % 128);
        if (c == 8) { memset(dat, 0, 512); dat[53] = 7634944; dat[49] = type; dat[46] = timing << 8; }
        if (width != (r[10] & 0x20 ? 8 : 1) || (width == 8 && narrow) || ((r[11] >> 8 & 0xFF) < 8 && (!timing || slowonly))) dat[7] ^= 0x100;
        r[12] |= 0x20; break;
    default: written = 1;
    }
    return;
bad: printf("bad command %u in state %d\n", c, state); r[12] = 0x00018000u;
}
static void emmc_wr(uint32_t o, uint32_t v) {
    if (o == 0x30) { r[12] &= ~v; return; }
    if (o == 0x2C) { v &= ~0x06000000u; if (v & 1) v |= 2; }
    if (o == 0x20) { if (wp >= wn || (wp % 128 == 0 && (r[12] & 0x10))) { printf("data when not ready\n"); written = 1; return; }
        wbuf[wp++] = v; if (wp % 128 == 0) { if (wp < wn) r[12] |= 0x10; else { r[12] |= 2; busy = 3; wdone++; } } return; }
    r[o / 4] = v; if (o == 0x0C) command(v);
}
#include "sc6820i_emmc_core.h"
static uint32_t b[128 * 128]; static int bad;
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static int ok(uint32_t s, uint32_t n) { for (uint32_t i = 0; i < n * 128; i++) if (b[i] != pat(s + i / 128, i % 128)) return 0; return 1; }
int main(void) {
    CHECK(emmc_read(0, 1, b) == -1);
    int e = emmc_init(b); printf("init %d sectors %u\n", e, emmc.sectors); CHECK(e == 0 && emmc.sectors == 7634944 && emmc.sector_addressed);
    CHECK(emmc_read(1, 1, b) == 0 && ok(1, 1)); CHECK(emmc_read(5000, 128, b) == 0 && ok(5000, 128));
    CHECK(emmc_read(7634943, 1, b) == 0); CHECK(emmc_read(7634943, 2, b) == -1); CHECK(emmc_read(0xFFFFFFFF, 2, b) == -1);
    CHECK(emmc_read(0, 129, b) == -1); CHECK(emmc_read(0, 0, b) == -1);
    fail_at = reads + 1; memset(b, 0, sizeof b); CHECK(emmc_read(77, 4, b) == 0 && ok(77, 4)); CHECK(cmds[12] == 1);
    for (uint32_t c = 0; c < 64; c++) { int was = cmds[c]; uint32_t w = EMMC_ALLOWED;
        if (c > 31 || !(w & (1u << c))) { CHECK(emmc_cmd(c, 0, R_1, 0) == -1 && cmds[c] == was); } }
    for (uint32_t i = 0; i < 128 * 128; i++) b[i] = i * 77773u;
    CHECK(emmc_write(9000, 1, b) == 0 && wat == 9000 && wn == 128 && wp == 128 && !memcmp(b, wbuf, 512) && !busy);
    CHECK(emmc_write(9372, 128, b) == 0 && wat == 9372 && wp == 128 * 128 && !memcmp(b, wbuf, sizeof b) && wdone == 2);
    CHECK(emmc_write(8999, 1, b) == -1 && emmc_write(8999, 2, b) == -1 && emmc_write(9499, 2, b) == -1 && emmc_write(9500, 1, b) == -1);
    CHECK(emmc_write(0, 1, b) == -1 && emmc_write(9000, 0, b) == -1 && emmc_write(9000, 129, b) == -1 && cmds[24] == 1 && cmds[25] == 1);
    wfail = 1; CHECK(emmc_write(9100, 4, b) == 0 && wat == 9100 && wp == 512 && wdone == 3);
    wfail = 3; CHECK(emmc_write(9100, 4, b) == -1 && wdone == 3); CHECK(emmc_read(5000, 2, b) == 0 && ok(5000, 2));
    CHECK(emmc_cmd(24, 9000, R_1, 0) == -1 && emmc_cmd(25, 9000, R_1, 0) == -1);
    CHECK(cmds[6] == 0 && emmc_switch(177, 1) == -1 && emmc_switch(183, 1) == -1 && emmc_switch(185, 2) == -1 && emmc_cmd(6, 3u << 24, R_1B, 0) == -1 && cmds[6] == 0);
    narrow = 1; emmc_fast(b); CHECK(emmc.lines == 1 && width == 1 && emmc.mhz == 24 && emmc_read(5000, 2, b) == 0 && ok(5000, 2));
    narrow = 0; slowonly = 1; emmc_fast(b); CHECK(emmc.lines == 8 && width == 8 && emmc.mhz == 24 && !timing && emmc_read(5000, 2, b) == 0 && ok(5000, 2));
    emmc_switch(183, 0); r[10] &= ~0x20u; emmc.lines = 1; slowonly = 0; emmc_fast(b);
    CHECK(emmc.lines == 8 && emmc.mhz == 48 && timing == 1 && (r[11] >> 8 & 0xFF) == 4 && emmc_read(5000, 128, b) == 0 && ok(5000, 128));
    CHECK(!written); int wr[] = {26, 27, 28, 35, 36, 38, 42}; for (int i = 0; i < 7; i++) CHECK(!cmds[wr[i]]);
    printf(bad ? "%d checks FAILED\n" : "all checks passed\n", bad); return bad != 0;
}
