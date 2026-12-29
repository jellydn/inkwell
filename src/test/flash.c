/* Host regression test: when refresh() turns an update into a full flash.
 * Every partial update counts towards the periodic flash, whoever sends it,
 * and only a big grey update becomes the flash. RAM framebuffer, mocked
 * ioctl and display.conf.
 * Usage: flash <pw4 0|1> <expected pages> [conf] [pw4 release 0|1] [log 0|1] */
#define _GNU_SOURCE
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>

static FILE *fixture_fopen(const char *, const char *);
static int fixture_ioctl(int, unsigned long, ...);
#define fopen fixture_fopen
#define ioctl fixture_ioctl
#include "../ui/eink.h"
#undef ioctl
#undef fopen

static const char *conf;
static char log_path[64];
static int sends, flashes;
static struct mxcfb_rect region;

static FILE *fixture_fopen(const char *path, const char *mode) {
    if (!strcmp(path, REFRESH_LOG) && !strcmp(mode, "a")) return fopen(log_path, mode);
    if (!strcmp(path, "/proc/self/comm")) return fopen(path, mode); /* app_name() for the log */
    assert(!strcmp(path, DISPLAY_CONF) && !strcmp(mode, "r"));
    return conf ? fmemopen((void *)conf, strlen(conf), "r") : NULL;
}

static int fixture_ioctl(int fd, unsigned long request, ...) {
    (void)fd;
    va_list args;
    va_start(args, request);
    void *arg = va_arg(args, void *);
    va_end(args);
    if (request == MXCFB_WAIT_FOR_UPDATE_COMPLETE) return 0;
    unsigned wf, mode;
    if (board_pw4()) {
        struct mxcfb_update_data_pw4 *u = arg;
        region = u->region; wf = u->waveform; mode = u->mode;
    } else {
        struct mxcfb_update_data *u = arg;
        region = u->region; wf = u->waveform; mode = u->mode;
    }
    /* GC16 is 2 on both boards. A PW4 partial grey update is REAGL (4),
     * which is sent in full mode but doesn't flash. */
    ++sends;
    flashes += wf == WF_GC16 && mode == 1;
    return 0;
}

static unsigned checks;
static void check(int ok, const char *what) {
    ++checks;
    if (!ok) { fprintf(stderr, "FAIL (%s, every %d): %s\n", board_name(), flash_every(), what); exit(1); }
}

/* Sends one update and says whether it went out as a full-screen flash. */
static int flashed(int x, int y, int w, int h, int wf) {
    int before = flashes;
    refresh(x, y, w, h, wf, 0, 0);
    int full_screen = region.left == 0 && region.top == 0 && region.width == (unsigned)W && region.height == (unsigned)H;
    return flashes > before && full_screen;
}

/* refresh_log is off unless display.conf turns it on, and then has one line
 * per update sent, each with its region and no screen contents. */
static void check_log(int expect_log) {
    FILE *f = fopen(log_path, "r");
    char line[160], first[160] = "";
    int lines = 0;
    while (f && fgets(line, sizeof line, f))
        if (!lines++) strcpy(first, line);
    if (f) fclose(f);
    unlink(log_path);
    if (!expect_log) { check(!f, "refresh_log stays off"); return; }
    check(lines == sends, "refresh_log has a line for each update");
    check(strstr(first, app_name()) && strstr(first, " wf "), "a log line names the app and the waveform");
    check(!advanced_display() || strstr(first, " first-page 1072x1448+0+0 "), "the first page's flash says why");
}

/* A region update that clears a solid dark area flashes that region, with
 * ghost_flash = yes on a PW4 in the PW4 edition.
 * Usage: flash ghost <expected on 0|1> [conf] [pw4 release 0|1] */
static int ghost_test(int on) {
    board_is_pw4 = 1;
    fill(0, 0, W, H, 0xFF);
    check(flashed(0, 0, W, H, WF_GC16) == advanced_display(), "the first page flashes in the PW4 edition");

    int f0 = flashes;
    fill(100, 300, 256, 64, 0x00); /* a button is pressed */
    refresh(100, 300, 256, 64, WF_GC16, 0, 0);
    check(flashes == f0, "a region that turns dark stays partial");

    fill(100, 300, 256, 64, 0xFF); /* and let go */
    refresh(100, 300, 256, 64, WF_GC16, 0, 0);
    int region_flash = flashes == f0 + 1 && region.left == 100 && region.top == 300 && region.width == 256;
    check(on ? region_flash : flashes == f0, on ? "clearing it flashes its own region" : "clearing it stays partial when off");

    /* big type: 3 of every 4 rows dark fills 75% of a tile, under the limit */
    f0 = flashes;
    for (int j = 0; j < 128; j++) if (j % 4) fill(400, 600 + j, 128, 1, 0x00);
    refresh(400, 600, 128, 128, WF_GC16, 0, 0);
    fill(400, 600, 128, 128, 0xFF);
    refresh(400, 600, 128, 128, WF_GC16, 0, 0);
    check(flashes == f0, "clearing big type stays partial");

    /* A2 (typing, drawing) never flashes, even over solid black */
    fill(100, 800, 256, 64, 0x00);
    refresh(100, 800, 256, 64, WF_GC16, 0, 0);
    fill(100, 800, 256, 64, 0xFF);
    refresh(100, 800, 256, 64, WF_A2, 0, 0);
    check(flashes == f0, "an A2 update stays partial");

    /* another app drew a black header straight into the shared framebuffer;
     * taking the screen back copies it, so clearing it flashes */
    f0 = flashes;
    fill(0, 0, W, 120, 0x00);
    screen_taken_back();
    fill(0, 0, W, 120, 0xFF);
    refresh(0, 0, W, 120, WF_GC16, 0, 0);
    check(flashes == f0 + on, "taking the screen back copies the other app's screen");

    FILE *log = fopen(log_path, "r");
    if (log) {
        char line[160];
        int named = 0;
        while (fgets(line, sizeof line, log)) named += strstr(line, " ghost-flash 256x64+100+300 wf 2->2 full") != NULL;
        fclose(log);
        unlink(log_path);
        check(named == on, "refresh_log says which update was a ghost flash");
    }
    free(fb);
    printf("PASS mocked ghost flash %s: %u checks; no physical device validation\n", on ? "on" : "off", checks);
    return 0;
}

int main(int argc, char **argv) {
    assert(argc >= 3);
    if (!strcmp(argv[1], "ghost")) {
        conf = argc > 3 ? argv[3] : NULL;
        pw4_release = argc > 4 ? atoi(argv[4]) : 1;
        snprintf(log_path, sizeof log_path, "/tmp/flash-refresh-%d.log", (int)getpid());
        unlink(log_path);
        W = 1072; H = 1448; PITCH = 1088;
        fb = calloc((size_t)PITCH, H);
        assert(fb);
        return ghost_test(atoi(argv[2]));
    }
    board_is_pw4 = atoi(argv[1]);
    int every = atoi(argv[2]);
    conf = argc > 3 ? argv[3] : NULL;
    pw4_release = argc > 4 ? atoi(argv[4]) : 1;
    int expect_log = argc > 5 && atoi(argv[5]);
    snprintf(log_path, sizeof log_path, "/tmp/flash-refresh-%d.log", (int)getpid());
    unlink(log_path);
    W = 1072; H = 1448; PITCH = 1088;
    fb = calloc((size_t)PITCH, H);
    assert(fb);

    if (!advanced_display()) {
        check(!flashed(0, 100, W, H - 100, WF_GL16), "common release first page stays partial");
        for (int i = 0; i < every * 2; i++)
            check(!flashed(0, 0, W, H, WF_GC16), "direct refresh stays partial");
        for (int i = 1; i < every; i++) { flip(); check(!flashes, "legacy flip stays partial"); }
        flip();
        check(flashes == 1, "legacy flip clears at the original interval");
        check_log(expect_log);
        free(fb);
        printf("PASS common display policy on %s\n", board_name());
        return 0;
    }

    check(flashed(0, 100, W, H - 100, WF_GL16), "an app's first big page flashes the whole screen");
    check(flash_every() == every, "the interval comes from display.conf, or the board default");

    /* Books turns pages with refresh(0, 0, W, H, WF_GC16, 0, 0), not flip() */
    for (int i = 1; i < every; i++) check(!flashed(0, 0, W, H, WF_GC16), "partial pages before the interval stay partial");
    check(flashed(0, 0, W, H, WF_GC16), "a direct full-screen partial update counts towards the flash");

    /* flip() and refresh() share one counter */
    for (int i = 1; i < every; i++) check(!flashed(0, 0, W, H, i % 2 ? WF_GL16 : WF_GC16), "mixed pages before the interval");
    int before = flashes;
    flip();
    check(flashes == before + 1 && region.width == (unsigned)W, "flip() flashes on the same count");

    /* typing: many small A2 updates count, but never flash in the middle */
    int f0 = flashes;
    for (int i = 0; i < 40 * every; i++) refresh(56, 300, W - 112, H / 20, WF_A2, 0, 0);
    check(flashes == f0, "small A2 updates never flash");
    check(flashed(0, 0, W, H, WF_GC16), "the next page after enough small updates flashes");

    /* Quill streams each token as a big DU update */
    for (int i = 0; i < 10 * every; i++) check(!flashed(0, 150, W, H - 400, WF_DU), "big DU updates never flash");
    check(flashed(0, 0, W, H - 250, WF_GL16), "the grey redraw after streaming flashes");

    /* a requested flash resets the count */
    for (int i = 1; i < every; i++) refresh(0, 0, W, H, WF_GC16, 0, 0);
    flip_flash();
    if (every > 1) check(!flashed(0, 0, W, H, WF_GC16), "a flash starts the count again");

    /* back from another app: its first big page flashes again */
    screen_taken_back();
    check(flashed(0, 0, W, H, WF_GC16), "the first page after another app flashes");
    check(every == 1 || !flashed(0, 0, W, H, WF_GC16), "and only the first");

    check_log(expect_log);
    free(fb);
    printf("PASS mocked %s, every %d: %u checks; no physical device validation\n", board_name(), every, checks);
    return 0;
}
