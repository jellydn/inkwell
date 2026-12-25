/* settings: restart, power off, the stock Kindle UI, the sleep screen
 * (sleep.h), the passcode (lock.h),
 * software updates (the update screen), apps from the catalogs (the apps
 * screen), a graph of the battery over the
 * last day (own-init logs it every ten minutes), and an About card with
 * what the device is doing. Exits 10, 11 or 12 to ask home (and through it
 * own-init) for the Kindle UI, a reboot or power off. */
#include "ui.h"
#include "lock.h"
#include <sys/wait.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <time.h>

#define DAY (24 * 3600)

static void read_str(const char *path, char *out, int n) {
    FILE *f = fopen(path, "r");
    out[0] = 0;
    if (f) { if (fgets(out, n, f)) out[strcspn(out, "\n")] = 0; fclose(f); }
}

static rect restart_btn, off_btn, kindle_btn, sleep_btn, passcode_btn, update_btn, apps_btn;

static void about_row(int *y, const char *k, const char *v) {
    char fit[120];
    text(&f_ui, 30, MARGIN + 30, *y, k, 0x60);
    text_fit(&f_ui_bold, 30, v, W - 2 * MARGIN - 330, fit, sizeof fit);
    text_right(&f_ui_bold, 30, W - MARGIN - 30, *y, fit, BLACK);
    *y += 46;
}

/* The battery over the last 24 hours, with charging shaded. */
static void battery_graph(int x, int y, int w, int h) {
    static long t[2000];
    static int pct[2000], chg[2000];
    int n = 0;
    long now = (long)time(0);
    char st[32];
    FILE *f = fopen(BATTERY_LOG, "r");
    while (f && n < 2000 && fscanf(f, "%ld %d %31s", &t[n], &pct[n], st) == 3) {
        chg[n] = !strcmp(st, "Charging") || !strcmp(st, "Full");
        if (t[n] > now - DAY && t[n] <= now) n++;
    }
    if (f) fclose(f);
    rrect_line(x, y, w, h, 18, 3, BLACK);
    int gx = x + 70, gw = w - 100, gy = y + 24, gh = h - 74;
    for (int k = 0; k <= 4; k++) {
        int yy = gy + gh - gh * k / 4;
        fill(gx, yy, gw, 1, k == 0 ? 0x60 : 0xC8);
        if (k % 2 == 0) {
            char l[8];
            snprintf(l, sizeof l, "%d", k * 25);
            text_right(&f_ui, 22, gx - 10, yy - 13, l, 0x60);
        }
    }
    static const char *ticks[] = {"24h ago", "18h", "12h", "6h", "now"};
    for (int k = 0; k <= 4; k++) {
        int xx = gx + gw * k / 4;
        fill(xx, gy + gh, 1, 8, 0x60);
        int tw = text_width(&f_ui, 22, ticks[k]);
        text(&f_ui, 22, k == 0 ? xx : k == 4 ? xx - tw : xx - tw / 2, gy + gh + 12, ticks[k], 0x60);
    }
    if (n < 2) {
        const char *msg = "The graph fills in over the next few hours.";
        int mw = text_width(&f_ui, 28, msg);
        fill(gx + gw / 2 - mw / 2 - 16, gy + gh / 2 - 26, mw + 32, 56, WHITE);
        text_center(&f_ui, 28, gx + gw / 2, gy + gh / 2 - 16, msg, 0x60);
        return;
    }
    for (int i = 1; i < n; i++) {
        float x0 = gx + gw * (float)(t[i - 1] - (now - DAY)) / DAY, x1 = gx + gw * (float)(t[i] - (now - DAY)) / DAY;
        float y0 = gy + gh - gh * pct[i - 1] / 100.0f, y1 = gy + gh - gh * pct[i] / 100.0f;
        if (t[i] - t[i - 1] > 1800) continue; /* the Kindle was off or asleep: leave a gap */
        if (chg[i]) fill((int)x0, (int)fminf(y0, y1), (int)(x1 - x0) + 1, gy + gh - (int)fminf(y0, y1), 0xD8);
        line(x0, y0, x1, y1, 4, BLACK);
    }
}

static void draw(void) {
    char buf[160], a[64], b[64];
    header("Settings");
    int bw = (W - 2 * MARGIN - 40) / 2;
    char hash[160];
    restart_btn = (rect){MARGIN, 186, bw, 90};
    off_btn = (rect){MARGIN + bw + 40, 186, bw, 90};
    kindle_btn = (rect){MARGIN, 296, bw, 90};
    sleep_btn = (rect){MARGIN + bw + 40, 296, bw, 90};
    passcode_btn = (rect){MARGIN, 406, bw, 90};
    update_btn = (rect){MARGIN + bw + 40, 406, bw, 90};
    pill(restart_btn, "Restart", 0);
    pill(off_btn, "Power off", 0);
    pill(kindle_btn, "Kindle UI once", 0);
    pill(sleep_btn, "Sleep screen", 0);
    pill(passcode_btn, passcode_load(hash, sizeof hash) ? "Passcode: on" : "Passcode: off", 0);
    pill(update_btn, "Software update", 0);
    apps_btn = (rect){MARGIN, 516, bw, 90};
    pill(apps_btn, "Apps", 0);

    text(&f_serif_bold, 52, MARGIN, 630, "Battery", BLACK);
    battery_graph(MARGIN, 704, W - 2 * MARGIN, 150);
    int y = 886;
    text(&f_serif_bold, 52, MARGIN, y, "About this Kindle", BLACK);
    y += 90;
    rrect_line(MARGIN, y - 20, W - 2 * MARGIN, 46 * 8 + 24, 24, 3, BLACK);
    struct utsname u;
    uname(&u);
    read_str("/etc/alpine-release", a, sizeof a);
    snprintf(buf, sizeof buf, "Inkwell on Alpine %s", a);
    about_row(&y, "System", buf);
    about_row(&y, "Kernel", u.release);
    struct sysinfo si;
    sysinfo(&si);
    snprintf(buf, sizeof buf, "%lu of %lu MB used", (si.totalram - si.freeram - si.bufferram) * si.mem_unit >> 20, si.totalram * si.mem_unit >> 20);
    about_row(&y, "Memory", buf);
    struct statvfs vs;
    if (statvfs("/mnt/us", &vs) == 0) {
        snprintf(buf, sizeof buf, "%llu MB free", (unsigned long long)vs.f_bavail * vs.f_frsize >> 20);
        about_row(&y, "Storage", buf);
    }
    snprintf(buf, sizeof buf, "%ldh %02ldm", si.uptime / 3600, si.uptime / 60 % 60);
    about_row(&y, "Up for", buf);
    read_str(BATTERY_FILE("capacity"), a, sizeof a);
    battery_status(b, sizeof b);
    snprintf(buf, sizeof buf, "%s%%, %s", a, b);
    about_row(&y, "Battery", buf);
    battery_cycles(a, sizeof a);
    snprintf(buf, sizeof buf, "%s cycles", a[0] ? a : "?");
    about_row(&y, "Battery age", buf);
    read_str("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", a, sizeof a);
    snprintf(buf, sizeof buf, "%s, %s", board_cpu(), a);
    about_row(&y, "Processor", buf);

    text_center(&f_hand, 40, W / 2, H - 66, "everything on this screen is yours", 0x60);
    flip();
}

/* The update or apps screen. The update screen exits 11 to restart into an
 * update. */
static int run_screen(const char *name) {
    char path[64];
    snprintf(path, sizeof path, "/usr/local/bin/%s", name);
    int st = 0;
    wait_last_update();
    pid_t pid = fork();
    if (pid == 0) {
        execl(path, name, (char *)0);
        _exit(127);
    }
    if (pid > 0) waitpid(pid, &st, 0);
    input_drain();
    screen_taken_back();
    return WIFEXITED(st) ? WEXITSTATUS(st) : 0;
}

/* Asks for the current passcode, if one is set. 1 when it was typed right. */
static int passcode_confirm(void) {
    char hash[160], code[PASSCODE_MAX + 1];
    if (!passcode_load(hash, sizeof hash)) return 1;
    const char *msg = "Enter the current passcode";
    for (;;) {
        if (keypad("Passcode", msg, code, 1, 0) != 1) return 0;
        if (passcode_matches(code, hash)) return 1;
        msg = "Wrong passcode, try again";
    }
}

/* Asks for a new passcode twice and saves it. Returns what to tell the
 * owner, or 0 when they went back. */
static const char *passcode_set(void) {
    char code[PASSCODE_MAX + 1], again[PASSCODE_MAX + 1];
    const char *msg = "Choose 4 to 8 digits";
    if (!passcode_confirm()) return 0;
    for (;;) {
        if (keypad("Passcode", msg, code, 1, 0) != 1) return 0;
        if (!passcode_valid(code)) { msg = "Use 4 to 8 digits"; continue; }
        if (keypad("Passcode", "Enter it again", again, 1, 0) != 1) return 0;
        if (!strcmp(code, again)) break;
        msg = "They differ, choose again";
    }
    return passcode_save(code) ? "Couldn't save the passcode" : "Passcode on";
}

static const char *passcode_turn_off(void) {
    if (!passcode_confirm()) return 0;
    return passcode_clear() ? "Couldn't remove the passcode" : "Passcode off";
}

/* ---- the sleep screen page ------------------------------------------------ */

/* The choices, from /etc/own/sleep-screens (see sleep.h). */
#ifndef SLEEP_SCREENS
#define SLEEP_SCREENS "/etc/own/sleep-screens"
#endif
#define MAX_SCREENS 6
static struct { char label[48], value[300]; rect r; } screens[MAX_SCREENS];
static int nscreens;
static const int refresh_choices[5] = {0, 15, 30, 60, 180};
static const char *const refresh_labels[5] = {"Off", "15 min", "30 min", "1 hour", "3 hours"};
static rect refresh_btns[5];

static void screens_load(void) {
    FILE *f = fopen(SLEEP_SCREENS, "r");
    char line[400], cmd[300];
    nscreens = 0;
    while (f && nscreens < MAX_SCREENS && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *bar = strchr(line, '|');
        if (line[0] == '#' || !bar) continue;
        *bar = 0;
        if (strcmp(bar + 1, "night") && !sleep_command(bar + 1, cmd, sizeof cmd)) continue;
        snprintf(screens[nscreens].label, sizeof screens[0].label, "%s", line);
        snprintf(screens[nscreens].value, sizeof screens[0].value, "%s", bar + 1);
        nscreens++;
    }
    if (f) fclose(f);
    if (!nscreens) { snprintf(screens[0].label, sizeof screens[0].label, "Night sky"); snprintf(screens[0].value, sizeof screens[0].value, "night"); nscreens = 1; }
}

/* The sleep screen now as a command, "" for the night sky, and how often
 * it updates. */
static void sleep_current(char *cmd, int n, int *minutes) {
    sleep_hook h;
    if (sleep_hook_load(&h)) { snprintf(cmd, n, "%s", h.cmd); *minutes = h.minutes; return; }
    char m[16];
    cmd[0] = 0;
    *minutes = conf_get(SLEEP_CONF, "refresh_minutes", m, sizeof m) ? atoi(m) : 0;
}

/* 1 when choice i is the sleep screen now (cur from sleep_current). */
static int screen_is(int i, const char *cur) {
    char cmd[300];
    if (!sleep_command(screens[i].value, cmd, sizeof cmd)) return !cur[0];
    return !strcmp(cmd, cur);
}

static void sleep_draw(void) {
    char cur[300];
    int minutes;
    sleep_current(cur, sizeof cur, &minutes);
    header("Sleep screen");
    text(&f_ui, 34, MARGIN, 200, "Shown while the Kindle sleeps.", 0x40);
    int y = 280;
    for (int i = 0; i < nscreens; i++, y += 124) {
        screens[i].r = (rect){MARGIN, y, W - 2 * MARGIN, 100};
        pill(screens[i].r, screens[i].label, screen_is(i, cur));
    }
    for (int i = 0; i < 5; i++) refresh_btns[i] = (rect){0, 0, 0, 0};
    if (!cur[0] || !pw4_edition()) { flip(); return; }
    y += 50;
    text(&f_serif_bold, 52, MARGIN, y, "Update while asleep", BLACK);
    text(&f_ui, 30, MARGIN, y + 80, "The Kindle wakes this often to update it.", 0x40);
    text(&f_ui, 30, MARGIN, y + 125, "Each wake costs a little battery.", 0x40);
    int gw = (W - 2 * MARGIN - 4 * 20) / 5;
    for (int i = 0; i < 5; i++) {
        refresh_btns[i] = (rect){MARGIN + i * (gw + 20), y + 200, gw, 100};
        pill(refresh_btns[i], refresh_labels[i], refresh_choices[i] == minutes);
    }
    flip();
}

/* Shows a sleep screen the owner just picked for a few seconds, by running
 * it as the Kindle does going to sleep. What to tell them, or 0 when it
 * drew something. The page is drawn again after. */
static const char *sleep_try(const char *value) {
    sleep_hook h = {.minutes = 0};
    if (!sleep_command(value, h.cmd, sizeof h.cmd)) return 0;
    toast("Trying it...");
    int r = sleep_hook_run(&h, "sleep", SLEEP_HOOK_MS);
    if (r == -2) return 0;
    if (r != 0) return "It drew nothing, so the night sky shows";
    sleep(4);
    return 0;
}

/* Picks the sleep screen and how often it updates. */
static void sleep_page(void) {
    screens_load();
    sleep_draw();
    for (;;) {
        event e = input_wait(-1);
        if (e.type == EV_POWER) { sleep_now(); continue; }
        if (e.type == EV_DOWN) {
            if (hit(back_btn, e.x, e.y)) press_on(back_btn);
            for (int i = 0; i < nscreens; i++) if (hit(screens[i].r, e.x, e.y)) press_on(screens[i].r);
            for (int i = 0; i < 5; i++) if (hit(refresh_btns[i], e.x, e.y)) press_on(refresh_btns[i]);
            continue;
        }
        if (e.type != EV_TAP) continue;
        press_forget();
        if (hit(back_btn, e.x, e.y)) return;
        char cur[300];
        int minutes, bad = 0;
        const char *done = 0;
        sleep_current(cur, sizeof cur, &minutes);
        for (int i = 0; i < nscreens; i++) {
            if (!hit(screens[i].r, e.x, e.y)) continue;
            if (screens[i].value[0] == '/' && access(screens[i].value, F_OK)) {
                done = "Copy linux/sleep.sh.example on the Kindle's drive to linux/sleep.sh first";
                continue;
            }
            bad |= conf_set(SLEEP_CONF, "sleep_screen", screens[i].value);
            if (!bad) done = sleep_try(screens[i].value);
        }
        for (int i = 0; i < 5; i++) {
            if (!hit(refresh_btns[i], e.x, e.y)) continue;
            char v[8];
            snprintf(v, sizeof v, "%d", refresh_choices[i]);
            if (access(SLEEP_CONF, F_OK) && cur[0]) {
                for (int j = 0; j < nscreens; j++)
                    if (screen_is(j, cur)) { bad |= conf_set(SLEEP_CONF, "sleep_screen", screens[j].value); break; }
            }
            bad |= conf_set(SLEEP_CONF, "refresh_minutes", v);
        }
        if (bad) done = "Couldn't save the setting";
        screen_taken_back();
        sleep_draw();
        if (done) { toast(done); sleep(3); sleep_draw(); }
    }
}

/* ---- the passcode page ---------------------------------------------------- */

static const int grace_choices[4] = {0, 1, 5, 15};
static const char *const grace_labels[4] = {"Never", "1 min", "5 min", "15 min"};
static rect set_btn, clear_btn, grace_btns[4];

static void passcode_draw(void) {
    char hash[160];
    int on = passcode_load(hash, sizeof hash), bw = (W - 2 * MARGIN - 40) / 2;
    header("Passcode");
    text(&f_ui, 34, MARGIN, 200, on ? "Asked at boot and when the Kindle wakes." : "Off. A passcode locks Inkwell at boot", 0x40);
    text(&f_ui, 34, MARGIN, 250, on ? "Your files stay readable over USB and SSH." : "and when the Kindle wakes.", 0x40);
    set_btn = (rect){MARGIN, 330, on ? bw : W - 2 * MARGIN, 110};
    clear_btn = on ? (rect){MARGIN + bw + 40, 330, bw, 110} : (rect){0, 0, 0, 0};
    pill(set_btn, on ? "Change passcode" : "Set a passcode", 0);
    if (on) pill(clear_btn, "Turn off passcode", 0);
    text(&f_serif_bold, 52, MARGIN, 500, "Skip it after a short sleep", BLACK);
    text(&f_ui, 30, MARGIN, 580, "Up to this long asleep, waking needs no passcode.", 0x40);
    text(&f_ui, 30, MARGIN, 625, "It is always asked at boot and after a wrong one.", 0x40);
    int gw = (W - 2 * MARGIN - 3 * 24) / 4, grace = grace_load();
    for (int i = 0; i < 4; i++) {
        grace_btns[i] = (rect){MARGIN + i * (gw + 24), 700, gw, 100};
        pill(grace_btns[i], grace_labels[i], grace_choices[i] == grace);
    }
    flip();
}

/* Sets, changes and turns off the passcode, and sets the grace. */
static void passcode_page(void) {
    passcode_draw();
    for (;;) {
        event e = input_wait(-1);
        if (e.type == EV_POWER) { sleep_now(); continue; }
        if (e.type == EV_DOWN) {
            if (hit(back_btn, e.x, e.y)) press_on(back_btn);
            else if (hit(set_btn, e.x, e.y)) press_on(set_btn);
            else if (hit(clear_btn, e.x, e.y)) press_on(clear_btn);
            else for (int i = 0; i < 4; i++) if (hit(grace_btns[i], e.x, e.y)) press_on(grace_btns[i]);
            continue;
        }
        if (e.type != EV_TAP) continue;
        press_forget();
        if (hit(back_btn, e.x, e.y)) return;
        const char *done = 0;
        if (hit(set_btn, e.x, e.y)) done = passcode_set();
        else if (hit(clear_btn, e.x, e.y)) done = passcode_turn_off();
        else {
            for (int i = 0; i < 4; i++)
                if (hit(grace_btns[i], e.x, e.y) && grace_save(grace_choices[i])) done = "Couldn't save the setting";
        }
        screen_taken_back();
        passcode_draw();
        if (done) { toast(done); sleep(2); passcode_draw(); }
    }
}

int main(void) {
    if (fb_open() || fonts_load()) return 1;
    input_open();
    draw();
    for (;;) {
        event e = input_wait(-1);
        if (e.type == EV_POWER) return 0;
        if (e.type == EV_DOWN) {
            if (hit(back_btn, e.x, e.y)) press_on(back_btn);
            else if (hit(restart_btn, e.x, e.y)) press_on(restart_btn);
            else if (hit(off_btn, e.x, e.y)) press_on(off_btn);
            else if (hit(kindle_btn, e.x, e.y)) press_on(kindle_btn);
            else if (hit(sleep_btn, e.x, e.y)) press_on(sleep_btn);
            else if (hit(passcode_btn, e.x, e.y)) press_on(passcode_btn);
            else if (hit(update_btn, e.x, e.y)) press_on(update_btn);
            else if (hit(apps_btn, e.x, e.y)) press_on(apps_btn);
            continue;
        }
        if (e.type != EV_TAP) continue;
        press_forget();
        if (hit(back_btn, e.x, e.y)) return 0;
        if (hit(restart_btn, e.x, e.y)) return 11;
        if (hit(off_btn, e.x, e.y)) return 12;
        if (hit(kindle_btn, e.x, e.y)) return 10;
        if (hit(update_btn, e.x, e.y)) {
            if (run_screen("update") == 11) return 11;
            draw();
            continue;
        }
        if (hit(apps_btn, e.x, e.y)) {
            run_screen("apps");
            draw();
            continue;
        }
        if (hit(sleep_btn, e.x, e.y)) {
            sleep_page();
            screen_taken_back();
            draw();
            continue;
        }
        if (hit(passcode_btn, e.x, e.y)) {
            press_forget();
            passcode_page();
            screen_taken_back();
            draw();
            continue;
        }
        press_off();
    }
}
