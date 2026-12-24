/*
 * Home screen and small apps drawn by the processor into px[]. Nothing here
 * touches the system: the host_ functions at the top are supplied by init.c on
 * the phone and by repo/uitest on the build server.
 */
typedef unsigned char u8;
typedef unsigned short u16;

#define W 480
#define H 800
#define HEAD 56
#define BALLS 14

static int host_text(int what, char *to, int size);     /* 0 system, 1 release, 2 machine, 3 memory in MB */
static int host_disk(u32 *entries);                     /* 32 partition entries of 128 bytes */
static void host_restart(void);
static void host_show_log(void);

static u32 px[W * H];
static struct rect { int x0, y0, x1, y1; } clip = { 0, 0, W, H }, dirty;

/* The processor has no divide instruction and there is no library. */
static u32 udiv(u32 n, u32 d, u32 *rem)
{
    u32 q = 0, r = 0;
    int i;

    for (i = 31; i >= 0; i--) {
        r = r << 1 | ((n >> i) & 1);
        if (r >= d) {
            r -= d;
            q |= 1u << i;
        }
    }
    if (rem)
        *rem = r;
    return q;
}

static void damage(int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    if (x0 >= x1 || y0 >= y1)
        return;
    if (dirty.x0 >= dirty.x1) {
        dirty.x0 = x0; dirty.y0 = y0; dirty.x1 = x1; dirty.y1 = y1;
        return;
    }
    if (x0 < dirty.x0) dirty.x0 = x0;
    if (y0 < dirty.y0) dirty.y0 = y0;
    if (x1 > dirty.x1) dirty.x1 = x1;
    if (y1 > dirty.y1) dirty.y1 = y1;
}

/* a: 0..256, how much of b */
static u32 mix(u32 a, u32 b, u32 k)
{
    u32 rb = ((a & 0xFF00FF) * (256 - k) + (b & 0xFF00FF) * k) >> 8, g = ((a & 0xFF00) * (256 - k) + (b & 0xFF00) * k) >> 8;

    return (rb & 0xFF00FF) | (g & 0xFF00);
}

static void dot(int x, int y, u32 c, u32 k)
{
    if (x >= clip.x0 && x < clip.x1 && y >= clip.y0 && y < clip.y1)
        px[y * W + x] = k >= 256 ? c : mix(px[y * W + x], c, k);
}

static void fill(int x, int y, int w, int h, u32 c)
{
    int x1 = x + w, y1 = y + h, i;

    if (x < clip.x0) x = clip.x0;
    if (y < clip.y0) y = clip.y0;
    if (x1 > clip.x1) x1 = clip.x1;
    if (y1 > clip.y1) y1 = clip.y1;
    for (; y < y1; y++)
        for (i = x; i < x1; i++)
            px[y * W + i] = c;
}

/* How much of a pixel lies within r of the centre; dx, dy in pixels from it. 0..256 */
static u32 cover(int dx, int dy, int r)
{
    int i, j, n = 0, rr = r * r * 64, a, b;

    a = 8 * dx + 4; b = 8 * dy + 4;
    a = a < 0 ? -a : a; b = b < 0 ? -b : b;
    if ((a + 4) * (a + 4) + (b + 4) * (b + 4) <= rr)
        return 256;
    if (a > 4 && b > 4 && (a - 4) * (a - 4) + (b - 4) * (b - 4) >= rr)
        return 0;
    for (j = 1; j < 8; j += 2)
        for (i = 1; i < 8; i += 2)
            if ((8 * dx + i) * (8 * dx + i) + (8 * dy + j) * (8 * dy + j) <= rr)
                n++;
    return (u32) n * 16;
}

static void disc(int cx, int cy, int r, u32 c)
{
    int x, y;

    for (y = -r; y < r; y++)
        for (x = -r; x < r; x++) {
            u32 k = cover(x, y, r);
            if (k)
                dot(cx + x, cy + y, c, k);
        }
}

/* Rounded rectangle, vertical gradient from a to b, opacity k. */
static void panel(int x, int y, int w, int h, int r, u32 a, u32 b, u32 k)
{
    u32 step = udiv(65536, (u32) h, 0);
    int i, j;

    if (y >= clip.y1 || y + h <= clip.y0 || x >= clip.x1 || x + w <= clip.x0)
        return;
    for (j = 0; j < h; j++) {
        u32 c = mix(a, b, ((u32) j * step) >> 8);
        int dy = j < r ? j - r : j >= h - r ? j - (h - r) : 0;

        if (y + j < clip.y0 || y + j >= clip.y1)
            continue;
        for (i = 0; i < w; i++) {
            u32 m = 256;

            if ((j < r || j >= h - r) && (i < r || i >= w - r))
                m = cover(i < r ? i - r : i - (w - r), dy, r);
            if (m)
                dot(x + i, y + j, c, (m * k) >> 8);
        }
    }
}

static void stroke(int x0, int y0, int x1, int y1, int r, u32 c)
{
    int dx = x1 - x0, dy = y1 - y0, n = dx < 0 ? -dx : dx, m = dy < 0 ? -dy : dy, i, sx, sy;

    if (m > n)
        n = m;
    if (!n)
        n = 1;
    sx = (int) udiv((u32)(dx < 0 ? -dx : dx) << 16, (u32) n, 0) * (dx < 0 ? -1 : 1);
    sy = (int) udiv((u32)(dy < 0 ? -dy : dy) << 16, (u32) n, 0) * (dy < 0 ? -1 : 1);
    for (i = 0; i <= n; i += (r > 3 && i + 2 <= n) ? 2 : 1)
        disc(x0 + ((sx * i + 32768) >> 16), y0 + ((sy * i + 32768) >> 16), r, c);
}

/* 8x16 glyphs; at double size the stair steps of diagonals are filled in. */
static int glyph(int c, int x, int y)
{
    return x >= 0 && x < 8 && y >= 0 && y < 16 && (FONT_ROW(c, y) & FONT_BIT(x));
}

static void text(int x, int y, const char *s, int size, u32 c)
{
    int i, j;

    for (; *s; s++, x += 8 * size) {
        int g = (u8) *s;

        if (g < 32 || g > 126 || x >= clip.x1 || x + 8 * size <= clip.x0 || y >= clip.y1 || y + 16 * size <= clip.y0)
            continue;
        for (j = 0; j < 16; j++)
            for (i = 0; i < 8; i++) {
                if (size == 1) {
                    if (glyph(g, i, j))
                        dot(x + i, y + j, c, 256);
                } else if (glyph(g, i, j)) {
                    int p, q;
                    for (q = 0; q < size; q++)
                        for (p = 0; p < size; p++)
                            dot(x + i * size + p, y + j * size + q, c, 256);
                } else if (size == 2) {
                    int u = glyph(g, i, j - 1), d = glyph(g, i, j + 1), l = glyph(g, i - 1, j), r = glyph(g, i + 1, j);
                    if (u && l && !glyph(g, i - 1, j - 1)) dot(x + i * 2, y + j * 2, c, 190);
                    if (u && r && !glyph(g, i + 1, j - 1)) dot(x + i * 2 + 1, y + j * 2, c, 190);
                    if (d && l && !glyph(g, i - 1, j + 1)) dot(x + i * 2, y + j * 2 + 1, c, 190);
                    if (d && r && !glyph(g, i + 1, j + 1)) dot(x + i * 2 + 1, y + j * 2 + 1, c, 190);
                }
            }
    }
}

static int len(const char *s)
{
    int n = 0;

    while (s[n])
        n++;
    return n;
}

static void centred(int cx, int y, const char *s, int size, u32 c)
{
    text(cx - len(s) * 4 * size, y, s, size, c);
}

static char *put(char *to, const char *s)
{
    while (*s)
        *to++ = *s++;
    *to = 0;
    return to;
}

static char *put_num(char *to, u32 v, int digits)
{
    char b[12];
    int n = 0;
    u32 r;

    do {
        v = udiv(v, 10, &r);
        b[n++] = (char)('0' + r);
    } while (v || n < digits);
    while (n)
        *to++ = b[--n];
    *to = 0;
    return to;
}

/* ---- state ---- */
enum { HOME, PAINT, BALL, TOUCH, DISK, SYSTEM, LOG, RESTART, SCREENS };
static const char *const title[SCREENS] = { "", "Paint", "Balls", "Touch", "Disk", "System", "Log", "Restart" };
static const u32 tint[SCREENS][2] = {
    { 0, 0 }, { 0xFF9A5A, 0xE0483C }, { 0x5AC8FA, 0x2A6FD8 }, { 0x7BE07B, 0x2C9A52 }, { 0xC8A0FF, 0x7446C8 },
    { 0x9AA8BC, 0x4C5A70 }, { 0x5A6478, 0x1E2430 }, { 0xFF7A8C, 0xC02848 },
};
static const u32 palette[7] = { 0x202830, 0xE0483C, 0xFF9A3A, 0x2C9A52, 0x2A6FD8, 0x7446C8, 0xFFFFFF };

static int screen, pressed = -1, colour = 1, shown_second = -1;
static u32 now_ms, frames, fps, fps_ms, ball_ms, late_flips;
static struct { int down, x, y; } finger[2];
static struct { int x, y, vx, vy, r; u32 c; } ball[BALLS];
static u32 entries[32 * 32];

static int hit(int x, int y, int bx, int by, int w, int h) { return x >= bx && x < bx + w && y >= by && y < by + h; }

static void cell(int i, int *x, int *y)
{
    static const u8 col[9] = { 0, 1, 2, 0, 1, 2, 0, 1, 2 }, row[9] = { 0, 0, 0, 1, 1, 1, 2, 2, 2 };

    *x = 24 + col[i] * 160;
    *y = 100 + row[i] * 172;
}

static void background(void)
{
    int y, x;

    for (y = clip.y0; y < clip.y1; y++) {
        u32 c = y < 400 ? mix(0x14284A, 0x2E6C8E, ((u32) y * 164) >> 8) : mix(0x2E6C8E, 0x103040, ((u32)(y - 400) * 164) >> 8);
        for (x = clip.x0; x < clip.x1; x++)
            px[y * W + x] = c;
    }
}

static void icon(int s, int x, int y)
{
    int cx = x + 56, cy = y + 56, i;
    const u32 w = 0xFFFFFF;

    panel(x + 2, y + 6, 112, 112, 24, 0x000000, 0x000000, 70);
    panel(x, y, 112, 112, 24, tint[s][0], tint[s][1], 256);
    panel(x + 4, y + 3, 104, 50, 21, 0xFFFFFF, 0xFFFFFF, 34);
    switch (s) {
    case PAINT:
        stroke(cx - 22, cy + 24, cx + 20, cy - 22, 7, w);
        stroke(cx + 14, cy - 15, cx + 22, cy - 24, 9, 0xFFE0A0);
        disc(cx - 24, cy + 26, 9, palette[4]);
        break;
    case BALL:
        disc(cx - 16, cy + 10, 18, w);
        disc(cx + 20, cy - 14, 13, 0xFFE070);
        disc(cx + 22, cy + 24, 8, 0xFF9A9A);
        break;
    case TOUCH:
        disc(cx, cy, 34, mix(tint[s][1], w, 90));
        disc(cx, cy, 23, mix(tint[s][1], w, 160));
        disc(cx, cy, 12, w);
        break;
    case DISK:
        for (i = 0; i < 3; i++) {
            panel(cx - 30, cy - 32 + i * 23, 60, 18, 7, w, 0xE4DAF6, 256);
            disc(cx + 20, cy - 23 + i * 23, 4, i ? tint[s][1] : 0x30B060);
        }
        break;
    case SYSTEM:
        panel(cx - 21, cy - 34, 42, 68, 8, w, 0xE0E6EE, 256);
        fill(cx - 15, cy - 26, 30, 44, tint[s][1]);
        disc(cx, cy + 26, 4, tint[s][1]);
        break;
    case LOG:
        text(cx - 36, cy - 28, ">_", 3, 0x8CFF9C);
        break;
    case RESTART:
        disc(cx, cy, 30, w);
        disc(cx, cy, 20, mix(tint[s][0], tint[s][1], 128));
        fill(cx - 10, cy - 34, 20, 34, mix(tint[s][0], tint[s][1], 110));
        panel(cx - 4, cy - 36, 8, 34, 4, w, w, 256);
        break;
    }
    if (pressed == s)
        panel(x, y, 112, 112, 24, 0, 0, 100);
    centred(cx, y + 118, title[s], 2, 0xFFFFFF);
}

static void clock_text(char *b)
{
    u32 s, m = udiv(udiv(now_ms, 1000, 0), 60, &s);

    put_num(put(put_num(b, m, 2), ":"), s, 2);
}

static void header(void)
{
    char b[24];

    if (clip.y0 >= HEAD)
        return;
    panel(0, 0, W, HEAD, 0, 0x34465C, 0x1C2838, 256);
    fill(0, HEAD - 1, W, 1, 0x0C1420);
    panel(8, 9, 104, 38, 10, pressed == 100 ? 0x1C2838 : 0x5A7088, pressed == 100 ? 0x1C2838 : 0x3C5068, 256);
    text(28, 12, "Home", 2, 0xFFFFFF);
    centred(W / 2 + 10, 12, title[screen], 2, 0xFFFFFF);
    clock_text(b);
    text(W - 92, 12, b, 2, 0xB8C8D8);
}

static void line(int y, const char *label, const char *value)
{
    fill(24, y + 48, W - 48, 1, 0xD0D6DE);
    text(24, y + 8, label, 2, 0x5A6878);
    text(W - 24 - len(value) * 16, y + 8, value, 2, 0x182430);
}

static void button(int id, int x, int y, int w, int h, const char *s, u32 a, u32 b)
{
    panel(x, y, w, h, 14, pressed == id ? b : a, b, 256);
    centred(x + w / 2, y + h / 2 - 16, s, 2, 0xFFFFFF);
}

static void draw_paint(void)
{
    int i;

    if (clip.y1 <= 728)
        return;
    fill(0, 728, W, 72, 0xD4DAE2);
    fill(0, 728, W, 1, 0xA0A8B4);
    for (i = 0; i < 7; i++) {
        if (i == colour)
            disc(32 + i * 52, 764, 25, 0x182430);
        disc(32 + i * 52, 764, 21, palette[i]);
    }
    button(101, 384, 740, 88, 48, "Clear", 0x7A8898, 0x5A6878);
}

static void draw(void)
{
    char b[64], *p;
    int i, x, y;
    u32 r;

    if (screen == HOME) {
        background();
        fill(0, 0, W, 40, 0x0C1828);
        text(12, 4, "GT-S7262", 2, 0xFFFFFF);
        clock_text(b);
        text(W - 92, 4, b, 2, 0xFFFFFF);
        for (i = PAINT; i < SCREENS; i++) {
            cell(i - 1, &x, &y);
            if (y < clip.y1 && y + 154 > clip.y0)
                icon(i, x, y);
        }
        centred(W / 2, 752, "Darwin on Star Plus", 2, 0x9CC4D8);
        return;
    }
    if (screen != PAINT)
        fill(0, HEAD, W, H - HEAD, screen == BALL ? 0x101C2C : 0xF2F4F7);
    switch (screen) {
    case PAINT:
        draw_paint();
        break;
    case BALL:
        for (i = 0; i < BALLS; i++) {
            disc(ball[i].x >> 8, ball[i].y >> 8, ball[i].r, ball[i].c);
            disc((ball[i].x >> 8) - ball[i].r / 4, (ball[i].y >> 8) - ball[i].r / 4, ball[i].r / 4, mix(ball[i].c, 0xFFFFFF, 150));
        }
        put(put_num(b, fps, 1), " fps");
        text(16, HEAD + 8, b, 2, 0x8CFF9C);
        break;
    case TOUCH:
        for (x = 0; x < W; x += 60)
            fill(x, HEAD, 1, H - HEAD, 0xDCE2EA);
        for (y = HEAD; y < H; y += 60)
            fill(0, y, W, 1, 0xDCE2EA);
        for (i = 0; i < 2; i++) {
            p = put_num(put(b, "Finger "), (u32) i + 1, 1);
            p = put(p, ": ");
            if (finger[i].down) {
                p = put_num(p, (u32) finger[i].x, 1);
                p = put(p, ", ");
                put_num(p, (u32) finger[i].y, 1);
                fill(finger[i].x, HEAD, 1, H - HEAD, palette[1 + i * 3]);
                fill(0, finger[i].y, W, 1, palette[1 + i * 3]);
                disc(finger[i].x, finger[i].y, 34, palette[1 + i * 3]);
            } else
                put(p, "-");
            text(24, HEAD + 16 + i * 40, b, 2, 0x182430);
        }
        break;
    case DISK:
        for (i = 0, y = HEAD + 8; i < 32 && y < H - 50; i++) {
            u32 *e = &entries[i * 32], size;
            char name[20];

            if (!(e[0] | e[1] | e[2] | e[3]))
                continue;
            for (x = 0; x < 18; x++) {
                u8 c = ((u8 *) e)[56 + x * 2];
                name[x] = c > 31 && c < 127 ? (char) c : 0;
                if (!name[x])
                    break;
            }
            name[x] = 0;
            size = e[10] - e[8] + 1;
            if (size >= 2048)
                put(put_num(b, size >> 11, 1), " MB");
            else
                put(put_num(b, size >> 1, 1), " KB");
            line(y, name, b);
            y += 50;
        }
        if (y == HEAD + 8)
            centred(W / 2, 380, "No partition table", 2, 0xC02848);
        break;
    case SYSTEM: {
        static const char *const label[4] = { "System", "Release", "Machine", "Memory" };

        for (i = 0; i < 4; i++) {
            if (host_text(i, b, 24) < 0)
                put(b, "?");
            line(HEAD + 12 + i * 54, label[i], b);
        }
        r = udiv(now_ms, 1000, 0);
        put(put_num(b, r, 1), " s");
        line(HEAD + 12 + 4 * 54, "Running", b);
        put_num(b, late_flips, 1);
        line(HEAD + 12 + 5 * 54, "Late frames", b);
        break;
    }
    case RESTART:
        centred(W / 2, 260, "Return to Android?", 2, 0x182430);
        button(102, 60, 340, 360, 76, "Restart", 0xE85A6C, 0xC02848);
        button(103, 60, 440, 360, 76, "Cancel", 0x7A8898, 0x5A6878);
        break;
    }
    header();
}

/* Draws again what lies in the rectangle. */
static void redraw(int x0, int y0, int x1, int y1)
{
    clip.x0 = x0 < 0 ? 0 : x0; clip.y0 = y0 < 0 ? 0 : y0;
    clip.x1 = x1 > W ? W : x1; clip.y1 = y1 > H ? H : y1;
    if (clip.x0 < clip.x1 && clip.y0 < clip.y1) {
        draw();
        damage(clip.x0, clip.y0, clip.x1, clip.y1);
    }
    clip.x0 = clip.y0 = 0; clip.x1 = W; clip.y1 = H;
}

static void go(int s)
{
    int i;

    pressed = -1;
    if (s == LOG) {
        host_show_log();
        s = HOME;
    }
    screen = s;
    if (s == PAINT)
        fill(0, HEAD, W, 728 - HEAD, 0xFFFFFF);
    if (s == DISK) {
        for (i = 0; i < 32 * 32; i++)
            entries[i] = 0;
        (void) host_disk(entries);
    }
    if (s == BALL) {
        for (i = 0; i < BALLS; i++) {
            ball[i].r = 14 + (i * 7 & 15) + i;
            ball[i].x = (60 + (i * 97 & 255) + (i & 3) * 30) << 8;
            ball[i].y = (HEAD + 60 + (i * 151 & 511)) << 8;
            ball[i].vx = (i & 1 ? -1 : 1) * (300 + i * 43);
            ball[i].vy = (i & 2 ? -1 : 1) * (260 + i * 57);
            ball[i].c = i % 7 == 0 ? 0x5AC8FA : i % 7 == 6 ? 0xFFE070 : palette[i % 7];
        }
        ball_ms = fps_ms = now_ms;
        frames = fps = 0;
    }
    redraw(0, 0, W, H);
}

static int target(int x, int y)
{
    int i, bx, by;

    if (screen == HOME) {
        for (i = PAINT; i < SCREENS; i++) {
            cell(i - 1, &bx, &by);
            if (hit(x, y, bx - 10, by - 10, 132, 164))
                return i;
        }
        return -1;
    }
    if (hit(x, y, 0, 0, 130, HEAD))
        return 100;
    if (screen == PAINT && hit(x, y, 376, 728, 104, 72))
        return 101;
    if (screen == RESTART && hit(x, y, 60, 340, 360, 76))
        return 102;
    if (screen == RESTART && hit(x, y, 60, 440, 360, 76))
        return 103;
    return -1;
}

static void show_target(int id)
{
    int x, y;

    if (id < 0)
        return;
    if (id < 100) {
        cell(id - 1, &x, &y);
        redraw(x, y, x + 114, y + 118);
    } else if (id == 100)
        redraw(0, 0, 130, HEAD);
    else if (id == 101)
        redraw(376, 728, W, H);
    else
        redraw(60, 340, 420, 520);
}

static void ui_event(int kind, int id, int x, int y)
{
    int was = pressed, t, i;

    if (kind == TOUCH_KEY_DOWN && screen != HOME)
        go(HOME);
    if (kind >= TOUCH_KEY_UP || id < 0 || id > 1)
        return;
    if (screen == PAINT && kind != TOUCH_UP) {
        if (kind == TOUCH_DOWN && y >= 728 && x < 376) {
            for (i = 0; i < 7; i++)
                if (hit(x, y, 6 + i * 52, 728, 52, 72))
                    colour = i;
            redraw(0, 728, W, H);
        } else if ((kind == TOUCH_DOWN || finger[id].down) && y >= HEAD) {
            int px0 = kind == TOUCH_DOWN ? x : finger[id].x, py0 = kind == TOUCH_DOWN ? y : finger[id].y;

            if (py0 >= HEAD && py0 < 728) {
                clip.y0 = HEAD; clip.y1 = 728;
                stroke(px0, py0, x, y, 5, palette[colour]);
                damage((px0 < x ? px0 : x) - 6, (py0 < y ? py0 : y) - 6 < HEAD ? HEAD : (py0 < y ? py0 : y) - 6,
                       (px0 > x ? px0 : x) + 6, (py0 > y ? py0 : y) + 6 > 728 ? 728 : (py0 > y ? py0 : y) + 6);
                clip.y0 = 0; clip.y1 = H;
            }
        }
    }
    finger[id].down = kind != TOUCH_UP;
    finger[id].x = x;
    finger[id].y = y;
    if (screen == TOUCH)
        redraw(0, HEAD, W, H);
    if (id)
        return;
    /* A control works when the finger leaves it, and only if it was put down there. */
    t = target(x, y);
    if (kind == TOUCH_DOWN) {
        pressed = t;
        if (was != t)
            show_target(was);
        show_target(t);
    } else if (kind == TOUCH_MOVE && was >= 0 && t != was) {
        pressed = -1;
        show_target(was);
    } else if (kind == TOUCH_UP && was >= 0) {
        pressed = -1;
        if (was < 100)
            go(was);
        else if (was == 100 || was == 103)
            go(HOME);
        else if (was == 101) {
            fill(0, HEAD, W, 728 - HEAD, 0xFFFFFF);
            redraw(0, 0, W, H);
        } else if (was == 102) {
            show_target(was);
            host_restart();
        }
    }
}

/* Returns how long to wait for a touch, in milliseconds. */
static u32 ui_tick(u32 ms)
{
    int s, i;
    u32 dt;

    now_ms = ms;
    s = (int) udiv(ms, 1000, 0);
    if (s != shown_second) {
        shown_second = s;
        redraw(W - 100, 0, W, screen == HOME ? 40 : HEAD);
        if (screen == SYSTEM)
            redraw(0, HEAD, W, 400);
    }
    if (screen != BALL)
        return 250;
    dt = ms - ball_ms;
    ball_ms = ms;
    if (dt > 100)
        dt = 100;
    for (i = 0; i < BALLS; i++) {
        int r = ball[i].r << 8;

        ball[i].x += (ball[i].vx * (int) dt) >> 3;
        ball[i].y += (ball[i].vy * (int) dt) >> 3;
        if (ball[i].x < r) { ball[i].x = r; ball[i].vx = -ball[i].vx; }
        if (ball[i].x > (W << 8) - r) { ball[i].x = (W << 8) - r; ball[i].vx = -ball[i].vx; }
        if (ball[i].y < (HEAD << 8) + r) { ball[i].y = (HEAD << 8) + r; ball[i].vy = -ball[i].vy; }
        if (ball[i].y > (H << 8) - r) { ball[i].y = (H << 8) - r; ball[i].vy = -ball[i].vy; }
    }
    frames++;
    if (ms - fps_ms >= 1000) {
        fps = udiv(frames * 1000, ms - fps_ms, 0);
        fps_ms = ms;
        frames = 0;
    }
    redraw(0, HEAD, W, H);
    return 0;
}

/* Two frames take turns, so each one also needs what changed while it was shown. */
static void host_blit(int x, int y, int w, int h);
static void host_flip(void);

static void present(void)
{
    static struct rect last = { 0, 0, W, H };
    struct rect d = dirty;

    if (d.x0 >= d.x1)
        return;
    dirty.x0 = dirty.x1 = 0;
    damage(d.x0, d.y0, d.x1, d.y1);
    if (last.x0 < last.x1)
        damage(last.x0, last.y0, last.x1, last.y1);
    host_blit(dirty.x0, dirty.y0, dirty.x1 - dirty.x0, dirty.y1 - dirty.y0);
    host_flip();
    last = d;
    dirty.x0 = dirty.x1 = 0;
}
