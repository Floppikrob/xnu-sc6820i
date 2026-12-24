/* Runs the graphics without a phone: drives every screen, keeps a picture of each. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned int u32;
#include "../rootfs/sc6820i_ui.h"
#define FONT_ROW(c, y) font[(c) * 16 + (y)]
#define FONT_BIT(x) (0x80 >> (x))
typedef unsigned char u8;
#include "../loader/font.h"
#include "../rootfs/ui.c"
static u32 frame[2][W * H], copy[W * H]; static int hidden, bad, restarts, logs;
#define CHECK(x) do { if (!(x)) { if (bad++ < 20) printf("FAILED line %d: %s (screen %d)\n", __LINE__, #x, screen); } } while (0)
static int host_text(int w, char *to, int size) { static const char *t[] = { "Darwin", "13.0.0", "SC6820i", "400 MB" }; strncpy(to, t[w], (size_t) size); return 0; }
static int host_disk(u32 *e) { static const char *n[] = { "SBL1", "SBL2", "efs", "KERNEL", "RECOVERY", "CSC", "system", "userdata" }; static const u32 s[] = { 4096, 700, 40960, 20480, 20480, 409600, 1839104, 5137919 };
    for (int i = 0; i < 8; i++) { e[i * 32] = 1; e[i * 32 + 8] = 100; e[i * 32 + 10] = 99 + s[i]; for (int j = 0; n[i][j]; j++) ((u8 *) (e + i * 32))[56 + j * 2] = (u8) n[i][j]; } return 4096; }
static void host_restart(void) { restarts++; }
static void host_show_log(void) { logs++; }
static void host_blit(int x, int y, int w, int h) { CHECK(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= W && y + h <= H); for (int j = y; j < y + h; j++) memcpy(&frame[hidden][j * W + x], &px[j * W + x], (size_t) w * 4); }
static void host_flip(void) { hidden ^= 1; }
static u32 t;
/* What is on the glass must equal the drawing, and a partial redraw a full one. */
static void check(void) {
    ui_tick(t += 16); present(); CHECK(!memcmp(frame[hidden ^ 1], px, sizeof px));
    if (screen == PAINT) return;
    memcpy(copy, px, sizeof px); redraw(0, 0, W, H); CHECK(!memcmp(copy, px, sizeof px)); present(); }
static void save(const char *name) { char p[64]; snprintf(p, sizeof p, "uitest/%s.raw", name); FILE *f = fopen(p, "wb"); fwrite(px, 1, sizeof px, f); fclose(f); }
static void tap(int x, int y) { ui_event(TOUCH_DOWN, 0, x, y); check(); ui_event(TOUCH_UP, 0, x, y); check(); }
int main(void) {
    u32 r; for (int i = 0; i < 100000; i++) { u32 a = (u32) rand() * 7919u, b = (u32) rand() >> (i % 30) | 1; if (b >> 31) continue; CHECK(udiv(a, b, &r) == a / b && r == a % b); }
    memset(frame, 0x55, sizeof frame); go(HOME); check(); save("1-home");
    ui_event(TOUCH_DOWN, 0, 80, 150); check(); CHECK(pressed == PAINT); ui_event(TOUCH_MOVE, 0, 300, 700); check(); CHECK(pressed == -1); ui_event(TOUCH_UP, 0, 300, 700); CHECK(screen == HOME);
    tap(80, 150); CHECK(screen == PAINT);
    for (int c = 0; c < 6; c++) { tap(32 + c * 52, 764); CHECK(colour == c); ui_event(TOUCH_DOWN, 0, 40, 120 + c * 90); check(); for (int i = 1; i < 14; i++) { ui_event(TOUCH_MOVE, 0, 40 + i * 30, 120 + c * 90 + (i & 1 ? 60 : 0)); check(); } ui_event(TOUCH_UP, 0, 430, 200); check(); }
    save("2-paint"); tap(420, 764); CHECK(px[300 * W + 200] == 0xFFFFFF); tap(50, 20); CHECK(screen == HOME);
    tap(240, 150); CHECK(screen == BALL); for (int i = 0; i < 400; i++) check(); save("3-balls"); ui_event(TOUCH_KEY_DOWN, 1, 0, 0); CHECK(screen == HOME);
    tap(400, 150); CHECK(screen == TOUCH); ui_event(TOUCH_DOWN, 0, 150, 300); ui_event(TOUCH_DOWN, 1, 340, 520); check(); save("4-touch"); ui_event(TOUCH_UP, 0, 150, 300); ui_event(TOUCH_UP, 1, 340, 520); tap(50, 20);
    tap(80, 330); CHECK(screen == DISK); check(); save("5-disk"); tap(50, 20);
    tap(240, 330); CHECK(screen == SYSTEM); check(); save("6-system"); tap(50, 20);
    tap(400, 330); CHECK(screen == HOME && logs == 1);
    tap(80, 500); CHECK(screen == RESTART); save("7-restart"); tap(200, 480); CHECK(screen == HOME && !restarts); tap(80, 500); tap(200, 380); CHECK(restarts == 1); go(HOME);
    printf("scripted part done, %d failed\n", bad);
    srand(3); for (int i = 0; i < 20000; i++) { int k = rand() % 5, x = rand() % W, y = rand() % H; ui_event(k, rand() % 2, x, y); if (i % 40 == 0) check(); }
    printf(bad ? "%d checks FAILED\n" : "all checks passed\n", bad); return bad != 0;
}
