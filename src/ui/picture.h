/* picture.h: draws a PNG, JPEG or PNM file into the page, through
 * stb_image, which comes from Alpine's stb package (tools/fetch.sh puts it
 * in the sysroot; the host tests use the system's). For show-picture.
 * Include after ui.h, once. */
#ifndef PICTURE_H
#define PICTURE_H

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNM
#define STBI_NO_THREAD_LOCALS
#define STBI_FAILURE_USERMSG
#define STBI_MAX_DIMENSIONS 4096 /* 32 MB decoded at most; the panel is 1072x1448 */
#include <stb_image.h>

/* The picture's width and height. 1 when the file is a picture. */
static int picture_size(const char *path, int *w, int *h) {
    int n;
    return stbi_info(path, w, h, &n);
}

/* Draws the picture as large as fits in the box, centred on white. A
 * picture of the box's own size is copied point for point; any other is
 * averaged down (or repeated up). Transparent parts show white. Greys are
 * dithered between the panel's 16 levels, as the night sky is. */
static int picture_draw(const char *path, int bx, int by, int bw, int bh) {
    int w, h, n;
    if (bw <= 0 || bh <= 0 || bx < 0 || by < 0 || bx + bw > W || by + bh > H) return -1;
    unsigned char *px = stbi_load(path, &w, &h, &n, 2); /* grey and alpha */
    if (!px) { fprintf(stderr, "%s: %s\n", path, stbi_failure_reason()); return -1; }
    fill(bx, by, bw, bh, WHITE);
    int dw = bw, dh = (int)((long long)h * bw / w);
    if (dh > bh) { dh = bh; dw = (int)((long long)w * bh / h); }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    int ox = bx + (bw - dw) / 2, oy = by + (bh - dh) / 2;
    for (int y = 0; y < dh; y++) {
        int sy0 = (int)((long long)y * h / dh), sy1 = (int)((long long)(y + 1) * h / dh);
        if (sy1 <= sy0) sy1 = sy0 + 1;
        unsigned char *row = fb + (oy + y) * PITCH + ox;
        for (int x = 0; x < dw; x++) {
            int sx0 = (int)((long long)x * w / dw), sx1 = (int)((long long)(x + 1) * w / dw);
            if (sx1 <= sx0) sx1 = sx0 + 1;
            unsigned long long sum = 0;
            for (int sy = sy0; sy < sy1; sy++) {
                const unsigned char *p = px + 2 * ((size_t)sy * w + sx0);
                for (int sx = sx0; sx < sx1; sx++, p += 2) sum += p[0] * p[1] + 255u * (255 - p[1]);
            }
            row[x] = shade(ox + x, oy + y, (int)(sum / (255ull * (unsigned)((sy1 - sy0) * (sx1 - sx0)))));
        }
    }
    stbi_image_free(px);
    return 0;
}

#endif
