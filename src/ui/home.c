/* home: Inkwell's home screen. A serif clock and date, the apps listed in
 * /etc/own/apps (one "Label|icon|command" per line) as line-art icons, a
 * frontlight slider. The sleep screen lives in sleep.h. An app that exits
 * 10, 11 or 12 (Settings does) asks own-init for the stock Kindle UI, a
 * reboot or power off, so home exits with that code. Dragging an app onto
 * another place moves it there, and the order is saved to /etc/own/apps.
 * When the file changes (inkwell-apps installs or removes an app), home
 * reads it again at the next minute, wake, tap, or app exit.
 * A tap on the clock flashes the screen clean. */
#include "ui.h"
#include <signal.h>
#include <time.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/file.h>
#include <sys/wait.h>


/* Four columns of five rows: more makes the labels touch. */
#define MAX_APPS 20
typedef struct { char label[32], icon[16], cmd[200]; rect r; } app;
static app apps[MAX_APPS];
static int napps;
static char device_name[64] = "Inkwell";

static int read_int(const char *path) {
    FILE *f = fopen(path, "r");
    int v = -1;
    if (f) { if (fscanf(f, "%d", &v) != 1) v = -1; fclose(f); }
    return v;
}
static void read_str(const char *path, char *out, int n) {
    FILE *f = fopen(path, "r");
    out[0] = 0;
    if (f) { if (fgets(out, n, f)) out[strcspn(out, "\n")] = 0; fclose(f); }
}
static void write_int(const char *path, int v) {
    FILE *f = fopen(path, "w");
    if (f) { fprintf(f, "%d\n", v); fclose(f); }
}

static int ip_of(const char *ifname, char *out) {
    struct ifreq r;
    int s = socket(AF_INET, SOCK_DGRAM, 0), ok = -1;
    memset(&r, 0, sizeof r);
    strncpy(r.ifr_name, ifname, IFNAMSIZ - 1);
    if (s >= 0 && ioctl(s, SIOCGIFADDR, &r) == 0) { strcpy(out, inet_ntoa(((struct sockaddr_in *)&r.ifr_addr)->sin_addr)); ok = 0; }
    if (s >= 0) close(s);
    return ok;
}

static int is_app_line(const char *line) {
    const char *a = strchr(line, '|');
    return line[0] != '#' && a && strchr(a + 1, '|');
}

static void load_config(void) {
    char line[300];
    read_str("/etc/own/name", device_name, sizeof device_name);
    if (!device_name[0]) strcpy(device_name, "Inkwell");
    FILE *f = fopen("/etc/own/apps", "r");
    while (f && fgets(line, sizeof line, f) && napps < MAX_APPS) {
        line[strcspn(line, "\n")] = 0;
        if (!is_app_line(line)) continue;
        char *a = strchr(line, '|'), *b = strchr(a + 1, '|');
        *a = *b = 0;
        app *p = &apps[napps++];
        snprintf(p->label, sizeof p->label, "%s", line);
        snprintf(p->icon, sizeof p->icon, "%s", a + 1);
        snprintf(p->cmd, sizeof p->cmd, "%s", b + 1);
    }
    if (f) fclose(f);
}

/* Writes the apps back in their current order, keeping the comment lines,
 * and the apps past MAX_APPS, which are not shown, after them. */
static void save_config(void) {
    char line[300];
    int seen = 0;
    FILE *in = fopen("/etc/own/apps", "r"), *out = fopen("/etc/own/apps.new", "w");
    if (!out) { if (in) fclose(in); return; }
    while (in && fgets(line, sizeof line, in)) if (line[0] == '#') fputs(line, out);
    for (int i = 0; i < napps; i++) fprintf(out, "%s|%s|%s\n", apps[i].label, apps[i].icon, apps[i].cmd);
    if (in) rewind(in);
    while (in && fgets(line, sizeof line, in)) {
        line[strcspn(line, "\n")] = 0;
        if (is_app_line(line) && ++seen > MAX_APPS) fprintf(out, "%s\n", line);
    }
    if (in) fclose(in);
    fclose(out);
    rename("/etc/own/apps.new", "/etc/own/apps");
}

/* ---- layout ------------------------------------------------------------------- */

#define STATUS_Y 34
#define CLOCK_Y 70
#define DATE_Y 318
#define RULE_Y 440
#define GRID_Y 490
#define CELL_H 250
#define GRID_BOTTOM 1262
static int cell_h = CELL_H;
#define SLIDER_Y 1290
#define SLIDER_H 70

static rect slider_r;
static int slider_x0, slider_x1;

static void layout(void) {
    /* Three columns hold nine apps. More than that goes to four columns,
     * which keeps the rows the same height. */
    int ncol = napps > 9 ? 4 : 3, cw = (W - 2 * MARGIN) / ncol;
    /* A fourth row makes the cells shorter, and draw_app scales to them. */
    int nrow = (napps + ncol - 1) / ncol;
    cell_h = nrow * CELL_H > GRID_BOTTOM - GRID_Y ? (GRID_BOTTOM - GRID_Y) / nrow : CELL_H;
    for (int i = 0; i < napps; i++) apps[i].r = (rect){MARGIN + (i % ncol) * cw, GRID_Y + (i / ncol) * cell_h, cw, cell_h};
    slider_x0 = MARGIN + 90;
    slider_x1 = W - MARGIN - 130;
    slider_r = (rect){MARGIN, SLIDER_Y - 20, W - 2 * MARGIN, SLIDER_H + 40};
}

/* The apps file as home last read or wrote it. inkwell-apps replaces the
 * file while home runs, so a changed stamp means the list on screen is old. */
static struct stat apps_seen;

static int apps_changed(void) {
    struct stat s = {0};
    stat("/etc/own/apps", &s);
    int changed = s.st_ino != apps_seen.st_ino || s.st_size != apps_seen.st_size ||
                  s.st_mtim.tv_sec != apps_seen.st_mtim.tv_sec || s.st_mtim.tv_nsec != apps_seen.st_mtim.tv_nsec;
    apps_seen = s;
    return changed;
}

/* Reads the list again if the file changed. Returns 1 when it did. */
static int reload_if_changed(void) {
    if (!apps_changed()) return 0;
    napps = 0;
    load_config();
    layout();
    return 1;
}

/* ---- drawing ------------------------------------------------------------------ */

static void draw_status(void) {
    char buf[64], st[32], ip[32];
    fill(0, STATUS_Y - 10, W, 60, WHITE);
    /* the wordmark, letter-spaced small caps */
    int x = MARGIN;
    for (const char *p = "INKWELL"; *p; p++) {
        char c[2] = {*p, 0};
        x = text(&f_ui_bold, 26, x, STATUS_Y, c, BLACK) + 7;
    }
    int pct = read_int(BATTERY_FILE("capacity"));
    battery_status(st, sizeof st);
    snprintf(buf, sizeof buf, "%d%%", pct);
    int rx = W - MARGIN;
    text_right(&f_ui_bold, 28, rx, STATUS_Y - 2, buf, BLACK);
    rx -= text_width(&f_ui_bold, 28, buf) + 70;
    battery_glyph(rx, STATUS_Y + 2, 26, pct, strcmp(st, "Charging") == 0);
    if (access("/mnt/us/linux/wifi.off", F_OK) != 0 && ip_of("wlan0", ip) == 0) {
        rx -= 50;
        for (int i = 1; i <= 3; i++) arc(rx, STATUS_Y + 30, 9.0f * i, 4, 3.93f, 5.50f, BLACK);
        disc(rx, STATUS_Y + 29, 3.5f, BLACK);
    }
    if (ip_of("usb0", ip) == 0) {
        rx -= 60;
        text(&f_ui_bold, 22, rx - 24, STATUS_Y + 4, "USB", 0x50);
    }
}

static void draw_clock(void) {
    char hm[16], date[64];
    time_t now = time(0);
    struct tm *tm = localtime(&now);
    strftime(hm, sizeof hm, "%H:%M", tm);
    strftime(date, sizeof date, "%A, %-d %B", tm);
    fill(0, CLOCK_Y, W, RULE_Y - 20 - CLOCK_Y, WHITE);
    text(&f_serif_bold, 290, MARGIN - 8, CLOCK_Y - 20, hm, BLACK);
    text(&f_serif_italic, 62, MARGIN, DATE_Y, date, 0x30);
}

static int app_at(int x, int y) {
    for (int i = 0; i < napps; i++) if (hit(apps[i].r, x, y)) return i;
    return -1;
}

/* A dark frame on the place an app is being dragged to. */
static void drop_mark(int i, int on) {
    rect r = apps[i].r;
    if (on) { frame(r.x + 10, r.y + 4, r.w - 20, r.h - 8, 5, BLACK); refresh(r.x, r.y, r.w, r.h, WF_A2, 0, 0); }
}

static void draw_app(const app *a) {
    int cx = a->r.x + a->r.w / 2, cy = a->r.y + 92;
    fill(a->r.x, a->r.y, a->r.w, a->r.h, WHITE);
    float k = cell_h / (float)CELL_H;
    cy = a->r.y + (int)(92 * k);
    ring(cx, cy, 78 * k, 3, 0x40);
    icon(a->icon, cx, cy, 128 * k);
    text_center(&f_ui_bold, k < 1 ? 28 : 32, cx, a->r.y + (int)(186 * k) - (k < 1 ? 4 : 0), a->label, BLACK);
}

#include "frontlight.h"

static int light_level(void) {
    if (light_active) return light_percent(light_applied, light_maximum);
    int b = read_int(LIGHT_FILE("brightness")), m = read_int(LIGHT_FILE("max_brightness"));
    if (m <= 0 || b <= 0) return 0;
    /* the slider is quadratic, which spreads out the dim end where eyes are fussy */
    return (int)(sqrtf((float)b / m) * 100 + 0.5f);
}

static void draw_slider(void) {
    int y = SLIDER_Y + SLIDER_H / 2, pct = light_level();
    fill(slider_r.x, slider_r.y, slider_r.w, slider_r.h, WHITE);
    icon_sun(MARGIN + 34, y, 64, 0x40);
    rrect_fill(slider_x0, y - 5, slider_x1 - slider_x0, 10, 5, 0xC0);
    int kx = slider_x0 + (slider_x1 - slider_x0) * pct / 100;
    rrect_fill(slider_x0, y - 5, kx - slider_x0, 10, 5, BLACK);
    disc(kx, y, 24, BLACK);
    disc(kx, y, 13, WHITE);
    char buf[16];
    snprintf(buf, sizeof buf, "%d%%", pct);
    text_right(&f_ui_bold, 32, W - MARGIN, y - 22, buf, 0x30);
}

enum slider_phase { SLIDER_DOWN, SLIDER_MOVE, SLIDER_UP };

/* The release refresh is not waited for, so a tap returns at once. The next
 * slider frame waits for it before it changes the framebuffer under it. */
static unsigned slider_pending;
static long slider_pending_ms;

static void redraw_slider(enum slider_phase phase) {
    /* Past a second it has long finished (GC16 takes under 800 ms), and the
     * driver may no longer know the marker, so it isn't waited for. */
    if (slider_pending && mono_ms() - slider_pending_ms < 1000) {
        unsigned m[2] = {slider_pending, 0};
        ioctl(fbfd, MXCFB_WAIT_FOR_UPDATE_COMPLETE, m);
    }
    slider_pending = 0;
    draw_slider();
    if (phase != SLIDER_UP) {
        for (int y = slider_r.y; y < slider_r.y + slider_r.h; ++y)
            for (int x = slider_r.x; x < slider_r.x + slider_r.w; ++x)
                fb[y * PITCH + x] = dither(x, y, fb[y * PITCH + x]);
    }
    /* A2 needs a B&W source as well as a B&W target. GC16 enters that
     * preview directly from grayscale; no blank or flashing frame is needed.
     * Wait before changing the framebuffer for the next queued movement. */
    if (phase == SLIDER_UP) {
        last_mk = 0;
        refresh(slider_r.x, slider_r.y, slider_r.w, slider_r.h, WF_GC16, 0, 0);
        slider_pending = last_mk; /* 0 if the driver refused it */
        slider_pending_ms = mono_ms();
        return;
    }
    refresh(slider_r.x, slider_r.y, slider_r.w, slider_r.h,
            phase == SLIDER_MOVE ? WF_A2 : WF_GC16, 0, 1);
}

static const char *const footers[] = {
    "ink on glass, linux underneath",
    "write it down before it fades",
    "nothing in here answers to anyone but you",
    "the page holds still. so can you",
    "turn the page",
    "small machine, quiet mind",
};

static void draw_home(int flash) {
    fill(0, 0, W, H, WHITE);
    draw_status();
    draw_clock();
    ornament(RULE_Y);
    for (int i = 0; i < napps; i++) draw_app(&apps[i]);
    draw_slider();
    time_t now = time(0);
    text_center(&f_hand, 46, W / 2, H - 82, footers[(now / 86400) % (sizeof footers / sizeof *footers)], 0x50);
    if (flash) flip_flash(); else flip();
}

/* ---- actions ----------------------------------------------------------------------- */

/* wifi-auto turns a PW4's Wi-Fi off while nothing uses it. Inkwell's own apps
 * bring it back when they download something. The Browser is about to, so it
 * gets it as it opens. The Terminal and the SSH app, and any app that isn't
 * Inkwell's and may not know of wifi-auto, keep it on while they are open. */
#ifndef WIFI_HOLD
#define WIFI_HOLD "/run/wifi-auto.hold"
#endif
enum { WIFI_NO, WIFI_AT_START, WIFI_WHILE_OPEN };
static int wifi_use(const char *cmd) {
    static const char *const own[] = {"bin/quill", "games/rd-kindle", "games/triking", "bin/doom", "bin/sketch", "bin/notes", "bin/books",
                                      "bin/library", "bin/dashboard", "bin/arxiv", "bin/chess", "bin/settings", "bin/wifi", 0};
    static const char dir[] = "/usr/local/";
    if (strncmp(cmd, dir, sizeof dir - 1)) return WIFI_WHILE_OPEN;
    cmd += sizeof dir - 1;
    size_t n = strcspn(cmd, " ");
    if (n == 11 && !strncmp(cmd, "bin/browser", n)) return WIFI_AT_START;
    for (int i = 0; own[i]; i++) if (strlen(own[i]) == n && !strncmp(cmd, own[i], n)) return WIFI_NO;
    return WIFI_WHILE_OPEN;
}

static int run_app(const app *a) {
    int st = 0;
    wait_last_update(); /* the pressed icon reaches the panel before the app draws */
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        int wifi = power_save() ? wifi_use(a->cmd) : WIFI_NO;
        if (wifi == WIFI_WHILE_OPEN) {
            /* This process becomes the app, so its number says how long. */
            FILE *f = fopen(WIFI_HOLD, "w");
            if (f) { fprintf(f, "%d\n", (int)getpid()); fclose(f); }
        }
        if (wifi && fork() == 0) {
            for (int fd = 3; fd < 256; fd++) close(fd); /* for the daemons it starts */
            execl("/usr/local/bin/wifi-auto", "wifi-auto", "need", (char *)0);
            _exit(127);
        }
        execl("/bin/sh", "sh", "-c", a->cmd, (char *)0);
        _exit(127);
    }
    if (pid > 0) waitpid(pid, &st, 0);
    input_drain();
    screen_taken_back();
    return WIFEXITED(st) ? WEXITSTATUS(st) : 0;
}

int main(int argc, char **argv) {
    signal(SIGCHLD, SIG_DFL);
    if (fb_open() || fonts_load()) return 1;
    /* home --sleep-preview draws the sleep screen without suspending */
    if (argc > 1 && strcmp(argv[1], "--sleep-preview") == 0) { draw_night(); refresh_all(); return 0; }
    input_open();
    apps_changed();
    load_config();
    layout();
    lock_now(-1); /* the passcode, if one is set, before anything shows */
    draw_home(1);
    want_moves = 1; /* to follow an app being dragged */
    int drag = -1, over = -1, slider_dragging = 0, slider_previewed = 0;
    for (;;) {
        time_t now = time(0);
        event e = input_wait((60 - now % 60) * 1000);
        now = time(0);
        if (e.type == EV_NONE) {
            if (drag < 0 && reload_if_changed()) { draw_home(0); continue; }
            draw_status();
            draw_clock();
            refresh(0, 0, W, RULE_Y - 20, WF_GL16, 0, 0);
            continue;
        }
        if (e.type == EV_POWER) {
            if (slider_dragging) light_finish();
            slider_dragging = coalesce_moves = 0;
            drag = over = -1;
            sleep_now(); reload_if_changed(); draw_home(1); continue;
        }
        if (e.type == EV_MOVE) {
            if (slider_dragging) {
                input_read();
                while (evq_head != evq_tail && evq[evq_head].type == EV_MOVE) {
                    e = evq[evq_head];
                    evq_head = (evq_head + 1) % EVQ;
                }
                int changed = light_from_x(e.x);
                /* The black-and-white preview is drawn on the first move, so
                 * a plain tap never waits for it. */
                if (!slider_previewed) { redraw_slider(SLIDER_DOWN); slider_previewed = 1; }
                else if (changed) redraw_slider(SLIDER_MOVE);
                continue;
            }
            int j = drag >= 0 ? app_at(e.x, e.y) : -1;
            if (j != over) {
                if (over >= 0 && over != drag) { draw_app(&apps[over]); refresh(apps[over].r.x, apps[over].r.y, apps[over].r.w, apps[over].r.h, WF_GL16, 0, 0); }
                over = j;
                if (over >= 0 && over != drag) drop_mark(over, 1);
            }
            continue;
        }
        if (e.type == EV_DOWN) {
            drag = over = -1;
            /* A new down also cancels an unfinished gesture after idle sleep. */
            if (slider_dragging) light_finish();
            slider_dragging = coalesce_moves = 0;
            if (hit(slider_r, e.x, e.y)) {
                /* The light changing is the feedback for a touch. Nothing is
                 * drawn until the finger moves or lifts. */
                light_begin();
                slider_dragging = coalesce_moves = 1;
                slider_previewed = 0;
                light_from_x(e.x);
                continue;
            }
            drag = app_at(e.x, e.y);
            for (int i = 0; i < napps; i++)
                if (hit(apps[i].r, e.x, e.y)) {
                    int cx = apps[i].r.x + apps[i].r.w / 2;
                    int r = (int)(84 * cell_h / (float)CELL_H);
                    press_on((rect){cx - r, apps[i].r.y + 6, 2 * r, (int)(172 * cell_h / (float)CELL_H)});
                }
            continue;
        }
        if (e.type != EV_TAP) continue;
        if (slider_dragging) {
            slider_dragging = coalesce_moves = 0;
            light_from_x(e.ux);
            light_finish();
            redraw_slider(SLIDER_UP);
            continue;
        }
        if (hit(slider_r, e.x, e.y)) {
            light_begin();
            light_from_x(e.ux);
            light_finish();
            redraw_slider(SLIDER_UP);
            continue;
        }
        /* a tap on the clock redraws everything with a flash, to clear ghosting */
        if (advanced_display() && e.y < RULE_Y && e.uy < RULE_Y) { draw_home(1); continue; }
        /* The list changed under the finger: show the new one and act on
         * nothing, so a drag does not write the old list back. */
        if (reload_if_changed()) { drag = over = -1; press_forget(); draw_home(0); continue; }
        /* lifted on another place, well away from where it landed: a move */
        int to = app_at(e.ux, e.uy), from = drag;
        drag = over = -1;
        if (from >= 0 && to >= 0 && to != from && abs(e.ux - e.x) + abs(e.uy - e.y) > 80) {
            press_forget();
            /* Serialize a reorder with the catalog's transaction. Recheck
             * the list after locking, since an install may just have ended. */
            int lock = open("/run/inkwell-apps.lock", O_CREAT | O_WRONLY, 0600);
            if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) {
                if (lock >= 0) close(lock);
                draw_home(0);
                continue;
            }
            if (reload_if_changed()) { close(lock); draw_home(0); continue; }
            app moved = apps[from];
            if (from < to) memmove(&apps[from], &apps[from + 1], sizeof *apps * (to - from));
            else memmove(&apps[to + 1], &apps[to], sizeof *apps * (from - to));
            apps[to] = moved;
            layout();
            save_config();
            apps_changed();
            close(lock);
            draw_home(0);
            continue;
        }
        if (from >= 0 && to != from) { press_off(); draw_home(0); continue; } /* dragged off the grid: nothing */
        int launched = 0;
        for (int i = 0; i < napps; i++) {
            if (!hit(apps[i].r, e.x, e.y)) continue;
            press_forget();
            launched = 1;
            int rc = run_app(&apps[i]);
            if (rc >= 10 && rc <= 12) return rc;
            reload_if_changed();
            draw_home(0);
            break;
        }
        if (!launched) press_off();
    }
}
