/* apps: Settings' Apps screen. Lists the apps for this Kindle from the
 * catalogs (inkwell-apps list --plain). A tap on one shows what inkwell-apps
 * show prints, where it comes from, what it needs and every file it writes,
 * with Install, Update or Remove. Every check is inkwell-apps's own: this
 * screen only asks first, shows the download and each step as they come,
 * and shows the answer. Home picks up a new app
 * when Settings closes, as it reads /etc/own/apps again after an app. */
#include "ui.h"
#include <sys/wait.h>

#define HELPER "/usr/local/bin/inkwell-apps"
#define MAX_ROWS 8
#define LIST_Y 290
#define ROW_H 118
#define MESSAGE_Y (H - 190)

typedef struct { char id[48], version[32], name[64], installed[32]; int reviewed; rect r; } entry;
static entry rows[MAX_ROWS];
static int nrows, catalog_failed;
static char message[200], out[8192];
static rect main_btn, second_btn;

static void show_message(void);

/* One line inkwell-apps printed while live: curl's percentage, or a step
 * such as "downloading touchpad (1 of 2)", as the message. */
static void show_progress(const char *line, char *file) {
    int pct = percent_of(line);
    if (pct >= 0) snprintf(message, sizeof message, "Downloading %s: %d%%", file, pct);
    else if (sscanf(line, "downloading %63s", file) == 1) snprintf(message, sizeof message, "Downloading %s", line + 12);
    else if (!strcmp(line, "unpacking")) snprintf(message, sizeof message, "Unpacking...");
    else if (!strncmp(line, "moving ", 7)) snprintf(message, sizeof message, "Moving %s...", line + 7);
    else return;
    show_message();
}

/* Runs inkwell-apps with up to three arguments and keeps what it prints,
 * both streams, in out. live shows its progress as it comes. Returns its
 * exit code. */
static int helper(int live, const char *a, const char *b, const char *c, const char *d) {
    int fd[2];
    out[0] = 0;
    if (pipe(fd)) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fd[1], 1);
        dup2(fd[1], 2);
        for (int i = 3; i < 256; i++) close(i);
        execl(HELPER, "inkwell-apps", a, b, c, d, (char *)0);
        _exit(127);
    }
    close(fd[1]);
    size_t len = 0, start = 0, last = 0;
    ssize_t n;
    char file[64] = "";
    int last_pct = -1;
    while (pid > 0 && len < sizeof out - 1 && (n = read(fd[0], out + len, sizeof out - 1 - len)) > 0) {
        len += n;
        out[len] = 0;
        /* curl ends each update of its bar with \r, the steps end with \n. */
        for (size_t i = start; live && i < len; i++) {
            if (out[i] != '\n' && out[i] != '\r') continue;
            char line[200];
            snprintf(line, sizeof line, "%.*s", (int)(i - start), out + start);
            last = start;
            start = i + 1;
            int pct = percent_of(line);
            if (pct >= 0 && pct == last_pct) continue; /* each percent drawn once */
            if (pct >= 0) last_pct = pct;
            else last_pct = -1;
            show_progress(line, file);
        }
        /* Lines already shown are dropped, so a long download never fills
         * out and blocks curl. The latest one stays for the message. */
        if (live && last > 0) {
            memmove(out, out + last, len - last + 1);
            len -= last;
            start -= last;
            last = 0;
        }
    }
    out[len] = 0;
    close(fd[0]);
    int st = 0;
    if (pid > 0) waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* The last line inkwell-apps printed, without its name, as the message. */
static void message_from_out(const char *fallback) {
    char *end = out + strlen(out);
    while (end > out && end[-1] == '\n') *--end = 0;
    char *line = out + strlen(out);
    while (line > out && line[-1] != '\n' && line[-1] != '\r') line--;
    if (!strncmp(line, "inkwell-apps: ", 14)) line += 14;
    snprintf(message, sizeof message, "%s", line[0] ? line : fallback);
    if (message[0] >= 'a' && message[0] <= 'z') message[0] -= 'a' - 'A';
}

static void load_rows(void) {
    nrows = catalog_failed = 0;
    helper(0, "list", "--plain", 0, 0);
    for (char *line = strtok(out, "\n"); line; line = strtok(0, "\n")) {
        if (line[0] == '!') { catalog_failed = 1; continue; }
        char *f[5];
        int k = 0;
        for (char *p = line; k < 5; k++) {
            f[k] = p;
            p = strchr(p, '\t');
            if (!p) { k++; break; }
            *p++ = 0;
        }
        if (k != 5 || nrows == MAX_ROWS) continue;
        entry *e = &rows[nrows++];
        snprintf(e->id, sizeof e->id, "%s", f[0]);
        snprintf(e->version, sizeof e->version, "%s", f[1]);
        snprintf(e->name, sizeof e->name, "%s", f[2]);
        snprintf(e->installed, sizeof e->installed, "%s", f[3]);
        e->reviewed = f[4][0] == '1';
    }
}

static int has_update(const entry *e) { return e->installed[0] && e->version[0] && strcmp(e->installed, e->version); }

static void draw_message(void) {
    char fit[200];
    fill(0, MESSAGE_Y - 10, W, 70, WHITE);
    text_fit(&f_ui, 30, message, W - 2 * MARGIN, fit, sizeof fit);
    text(&f_ui, 30, MARGIN, MESSAGE_Y, fit, 0x40);
}

static void show_message(void) {
    draw_message();
    refresh(0, MESSAGE_Y - 10, W, 70, WF_GL16, 0, 0);
}

static void draw_list(void) {
    char buf[120], fit[120];
    header("Apps");
    text(&f_ui, 28, MARGIN, 190, "Apps from the catalogs, for this Kindle.", 0x60);
    text(&f_ui, 28, MARGIN, 232, "Tap one to see what it installs.", 0x60);
    for (int i = 0; i < nrows; i++) {
        entry *e = &rows[i];
        int y = LIST_Y + i * ROW_H;
        e->r = (rect){MARGIN, y, W - 2 * MARGIN, ROW_H - 12};
        rrect_line(e->r.x, e->r.y, e->r.w, e->r.h, 20, 3, BLACK);
        text_fit(&f_ui_bold, 34, e->name, W - 2 * MARGIN - 300, fit, sizeof fit);
        text(&f_ui_bold, 34, MARGIN + 30, y + 16, fit, BLACK);
        if (!e->installed[0]) snprintf(buf, sizeof buf, "Version %s", e->version);
        else if (!e->version[0]) snprintf(buf, sizeof buf, "Version %s, in no catalog now", e->installed);
        else if (has_update(e)) snprintf(buf, sizeof buf, "Version %s, %s is out", e->installed, e->version);
        else snprintf(buf, sizeof buf, "Version %s", e->installed);
        if (!e->reviewed) snprintf(buf + strlen(buf), sizeof buf - strlen(buf), ", not reviewed");
        text_fit(&f_ui, 26, buf, W - 2 * MARGIN - 300, fit, sizeof fit);
        text(&f_ui, 26, MARGIN + 30, y + 62, fit, 0x60);
        const char *state = !e->installed[0] ? "Not installed" : has_update(e) ? "Update" : "Installed";
        text_right(&f_ui_bold, 28, W - MARGIN - 30, y + 38, state, e->installed[0] ? BLACK : 0x60);
    }
    if (!nrows && !message[0])
        snprintf(message, sizeof message, catalog_failed ? "Could not read the catalogs. Is Wi-Fi on?"
                                                         : "No catalog offers an app for this Kindle.");
    else if (catalog_failed && !message[0])
        snprintf(message, sizeof message, "One catalog could not be read. Is Wi-Fi on?");
    draw_message();
    flip_flash();
}

static int wrap_y;
static void wrap_line(const char *l, int n, void *ctx) {
    (void)ctx;
    char b[256];
    if (wrap_y > MESSAGE_Y - 330) return;
    snprintf(b, sizeof b, "%.*s", n, l);
    text(&f_ui, 26, MARGIN, wrap_y, wrap_y > MESSAGE_Y - 370 ? "..." : b, BLACK);
    wrap_y += 38;
}

static void draw_detail(const entry *e) {
    header(e->name);
    wrap_y = 190;
    if (e->version[0] && helper(0, "show", e->id, 0, 0) == 0) text_wrap(&f_ui, 26, out, W - 2 * MARGIN, wrap_line, 0);
    else text(&f_ui, 28, MARGIN, wrap_y, "No catalog offers this app now. Remove still works.", 0x60);
    if (!e->reviewed && !e->installed[0]) {
        text(&f_ui_bold, 28, MARGIN, MESSAGE_Y - 300, "Not reviewed by Inkwell.", BLACK);
        text(&f_ui, 28, MARGIN, MESSAGE_Y - 260, "Install it only if you trust where it comes from.", BLACK);
    }
    main_btn = (rect){MARGIN, MESSAGE_Y - 200, W - 2 * MARGIN, 100};
    second_btn = (rect){0, 0, 0, 0};
    if (!e->installed[0]) pill(main_btn, "Install", 1);
    else if (has_update(e)) {
        int bw = (W - 2 * MARGIN - 40) / 2;
        main_btn.w = bw;
        second_btn = (rect){MARGIN + bw + 40, main_btn.y, bw, 100};
        pill(main_btn, "Update", 1);
        pill(second_btn, "Remove", 0);
    } else pill(main_btn, "Remove", 0);
    draw_message();
    flip_flash();
}

/* Installs, updates or removes e, then shows what inkwell-apps said. */
static void act(const entry *e, const char *cmd) {
    snprintf(message, sizeof message, "%s %s...", !strcmp(cmd, "remove") ? "Removing" : !strcmp(cmd, "update") ? "Updating" : "Installing", e->name);
    show_message();
    int rc = !strcmp(cmd, "remove") ? helper(1, "remove", e->id, 0, 0)
                                    : helper(1, cmd, e->id, "--yes", e->reviewed ? 0 : "--unreviewed");
    message_from_out(rc == 0 ? "Done." : "It did not work.");
}

/* One app's page. Returns after Back or an action. */
static void detail(int i) {
    entry e = rows[i];
    message[0] = 0;
    draw_detail(&e);
    for (;;) {
        event ev = input_wait(-1);
        if (ev.type == EV_POWER) { sleep_now(); draw_detail(&e); continue; }
        if (ev.type == EV_DOWN) {
            if (hit(back_btn, ev.x, ev.y)) press_on(back_btn);
            else if (hit(main_btn, ev.x, ev.y)) press_on(main_btn);
            else if (hit(second_btn, ev.x, ev.y)) press_on(second_btn);
            continue;
        }
        if (ev.type != EV_TAP) continue;
        press_forget();
        if (hit(back_btn, ev.x, ev.y)) { message[0] = 0; return; }
        if (hit(main_btn, ev.x, ev.y)) { act(&e, !e.installed[0] ? "install" : has_update(&e) ? "update" : "remove"); break; }
        if (hit(second_btn, ev.x, ev.y)) { act(&e, "remove"); break; }
        press_off();
    }
    input_drain();
}

int main(void) {
    if (fb_open() || fonts_load()) return 1;
    input_open();
    header("Apps");
    snprintf(message, sizeof message, "Reading the catalogs...");
    draw_message();
    flip();
    message[0] = 0;
    load_rows();
    draw_list();
    for (;;) {
        event e = input_wait(-1);
        if (e.type == EV_POWER) return 0;
        if (e.type == EV_DOWN) {
            if (hit(back_btn, e.x, e.y)) press_on(back_btn);
            else for (int i = 0; i < nrows; i++) if (hit(rows[i].r, e.x, e.y)) press_on(rows[i].r);
            continue;
        }
        if (e.type != EV_TAP) continue;
        press_forget();
        if (hit(back_btn, e.x, e.y)) return 0;
        int i = 0;
        while (i < nrows && !hit(rows[i].r, e.x, e.y)) i++;
        if (i == nrows) { press_off(); continue; }
        detail(i);
        load_rows();
        draw_list();
    }
}
