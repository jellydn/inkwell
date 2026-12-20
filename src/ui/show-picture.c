/* show-picture: puts a picture on the screen, as large as fits and centred
 * on white, with a full refresh. For sleep screen scripts (see sleep.h and
 * linux/sleep.sh.example) and for trying a picture from the terminal.
 * Usage: show-picture <file>   PNG, JPEG or PNM (such as a .pgm). Exits 0
 *                              when it is on the screen, 1 when the file is
 *                              no such picture. */
#include "ui.h"

#include "picture.h"

/* The whole page. */
static int draw_image(const char *path) { return picture_draw(path, 0, 0, W, H); }

int main(int argc, char **argv) {
    int w, h;
    if (argc != 2) { fprintf(stderr, "usage: show-picture <file>\n"); return 2; }
    if (!picture_size(argv[1], &w, &h)) { fprintf(stderr, "show-picture: %s is no PNG, JPEG or PNM picture\n", argv[1]); return 1; }
    if (fb_open() || draw_image(argv[1])) return 1;
    refresh_all();
    return 0;
}
