/* Host regression test for show-picture: a picture is drawn as large as
 * fits on white, point for point at the panel's size, with transparent
 * parts white, and a file that is no picture is refused. RAM framebuffer,
 * and PNGs and a PGM made here.
 * Usage: show-picture <scratch dir> */
#define _GNU_SOURCE
#define main show_main
#include "../ui/show-picture.c"
#undef main

static unsigned checks;
static void check(int ok, const char *what) {
    ++checks;
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); exit(1); }
}

static void put(const char *path, const char *s) {
    FILE *f = fopen(path, "w");
    if (!f) { perror(path); exit(2); }
    fputs(s, f);
    fclose(f);
}

/* ---- a PNG writer: 8-bit grey (ch 1) or grey with alpha (ch 2), stored ---- */

static unsigned crc(unsigned c, const unsigned char *p, size_t n) {
    c = ~c;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    }
    return ~c;
}
static void be32(unsigned char *p, unsigned v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE *f, const char *type, const unsigned char *data, size_t n) {
    unsigned char b[4];
    be32(b, (unsigned)n);
    fwrite(b, 1, 4, f);
    fwrite(type, 1, 4, f);
    if (n) fwrite(data, 1, n, f);
    be32(b, crc(crc(0, (const unsigned char *)type, 4), data, n));
    fwrite(b, 1, 4, f);
}
static void write_png(const char *path, int w, int h, int ch, const unsigned char *px) {
    size_t row = 1 + (size_t)w * ch, raw_n = row * h, z_n = 0;
    unsigned char *raw = malloc(raw_n), *z = malloc(raw_n + raw_n / 65535 * 5 + 16);
    if (!raw || !z) exit(2);
    for (int y = 0; y < h; y++) {
        raw[y * row] = 0; /* no filter */
        memcpy(raw + y * row + 1, px + (size_t)y * w * ch, (size_t)w * ch);
    }
    z[z_n++] = 0x78; z[z_n++] = 0x01;
    unsigned a = 1, b = 0;
    for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    for (size_t at = 0; at < raw_n;) {
        size_t n = raw_n - at > 65535 ? 65535 : raw_n - at;
        z[z_n++] = at + n == raw_n;
        z[z_n++] = n & 255; z[z_n++] = n >> 8; z[z_n++] = ~n & 255; z[z_n++] = (~n >> 8) & 255;
        memcpy(z + z_n, raw + at, n);
        z_n += n; at += n;
    }
    be32(z + z_n, (b << 16) | a);
    z_n += 4;
    unsigned char hdr[13] = {0};
    be32(hdr, (unsigned)w); be32(hdr + 4, (unsigned)h);
    hdr[8] = 8; hdr[9] = ch == 2 ? 4 : 0;
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    chunk(f, "IHDR", hdr, 13);
    chunk(f, "IDAT", z, z_n);
    chunk(f, "IEND", 0, 0);
    fclose(f);
    free(raw); free(z);
}

static unsigned char at(int x, int y) { return fb[y * PITCH + x]; }
/* 1 when every pixel of the rectangle is v. */
static int all(int x, int y, int w, int h, int v) {
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) if (at(i, j) != v) return 0;
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    char png[600];
    snprintf(png, sizeof png, "%s/a.png", argv[1]);

    W = 16; H = 24; PITCH = 20;
    fb = calloc((size_t)PITCH, H);
    unsigned char px[32 * 48 * 2];

    /* the panel's size: every one of the 16 levels arrives as it was sent */
    for (int i = 0; i < 16 * 24; i++) px[i] = (unsigned char)(i % 16 * 17);
    write_png(png, 16, 24, 1, px);
    check(draw_image(png) == 0, "a PNG is drawn");
    int exact = 1;
    for (int y = 0; y < 24; y++) for (int x = 0; x < 16; x++) exact &= at(x, y) == x * 17;
    check(exact, "a picture of the panel's size is copied point for point");

    /* twice the size: averaged down, the halves stay black and white */
    for (int y = 0; y < 48; y++) for (int x = 0; x < 32; x++) px[y * 32 + x] = x < 16 ? 0 : 255;
    write_png(png, 32, 48, 1, px);
    check(draw_image(png) == 0 && all(0, 0, 8, 24, BLACK) && all(8, 0, 8, 24, WHITE), "a larger picture is scaled down to the page");

    /* a wide picture: as wide as the page, centred, white above and below */
    memset(px, 0, sizeof px);
    write_png(png, 32, 16, 1, px);
    memset(fb, 0x55, (size_t)PITCH * H);
    check(draw_image(png) == 0 && all(0, 0, 16, 8, WHITE) && all(0, 8, 16, 8, BLACK) && all(0, 16, 16, 8, WHITE),
          "a wide picture is centred between white bars");

    /* a tall one: bars left and right */
    write_png(png, 4, 24, 1, px);
    check(draw_image(png) == 0 && all(0, 0, 6, 24, WHITE) && all(6, 0, 4, 24, BLACK) && all(10, 0, 6, 24, WHITE),
          "a narrow picture is centred between white bars");

    /* a small one is enlarged to fit */
    px[0] = 0; px[1] = 255;
    write_png(png, 2, 1, 1, px);
    check(draw_image(png) == 0 && all(0, 8, 8, 8, BLACK) && all(8, 8, 8, 8, WHITE), "a small picture is enlarged");

    /* black that is fully transparent shows white, opaque stays black */
    for (int i = 0; i < 16 * 24; i++) { px[2 * i] = 0; px[2 * i + 1] = i % 16 < 8 ? 0 : 255; }
    write_png(png, 16, 24, 2, px);
    check(draw_image(png) == 0 && all(0, 0, 8, 24, WHITE) && all(8, 0, 8, 24, BLACK), "transparent parts are white");

    /* a PGM, as a script can make one without any library */
    put(png, "P5\n2 1\n255\n");
    FILE *f = fopen(png, "ab");
    if (!f) return 2;
    fputc(255, f); fputc(0, f);
    fclose(f);
    check(draw_image(png) == 0 && all(0, 8, 8, 8, WHITE) && all(8, 8, 8, 8, BLACK), "a PGM is drawn");

    /* Downsampling a large white picture into a single pixel must not
     * overflow the sum of its greys and alpha values. */
    put(png, "P5\n1024 128\n255\n");
    f = fopen(png, "ab");
    if (!f) return 2;
    for (int i = 0; i < 1024 * 128; i++) fputc(255, f);
    fclose(f);
    check(picture_draw(png, 0, 0, 1, 1) == 0 && at(0, 0) == WHITE, "large downsample keeps white");

    put(png, "<html>not a picture</html>");
    check(draw_image(png) == -1, "a file that is no picture is refused");
    check(show_main(2, (char *[]){"show-picture", png, 0}) == 1, "and show-picture says so");
    check(show_main(1, (char *[]){"show-picture", 0}) == 2, "it needs a file");

    free(fb);
    printf("PASS show-picture: %u checks; no physical device validation\n", checks);
    return 0;
}
