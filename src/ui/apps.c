/* apps: Settings' Apps screen. Lists the apps for this Kindle from the
 * catalogs (inkwell-apps list --plain), a page at a time. A tap on one shows
 * all of what inkwell-apps show prints, in pages: where it comes from, what
 * it needs and every file it writes. Install or Update shows only on the
 * last page, and only when show worked; it passes show's confirm digest
 * with --expect, so only that exact manifest from that catalog installs,
 * and trust comes from show's own catalog line. Every check is
 * inkwell-apps's own: this screen asks first, shows each step as it comes,
 * and shows the answer. Home picks up a new app when Settings closes, as
 * it reads /etc/own/apps again after an app. */
#include "ui.h"
#include <sys/wait.h>

#define HELPER "/usr/local/bin/inkwell-apps"
#define MAX_ROWS 64
#define PAGE_ROWS 7
#define LIST_Y 290
#define PAGER_Y 1130
#define DETAIL_Y 190
#define DETAIL_LINE 38
#define DETAIL_LINES 18
#define MAX_LINES 300
#define ROW_H 118
#define MESSAGE_Y (H - 190)

typedef struct { char id[48], version[32], name[64], installed[32]; int reviewed; rect r; } entry;
static entry rows[MAX_ROWS];
static int nrows, catalog_failed;
static char message[200], out[8192];
static rect main_btn, second_btn, prev_btn, next_btn;
static int list_page;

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

/* Runs inkwell-apps with argv (argv[0] is its name) and keeps what it prints,
 * both streams, in out. live shows its progress as it comes. Returns its
 * exit code. */
static int helper(int live, const char *const argv[]) {
    int fd[2];
    out[0] = 0;
    if (pipe(fd)) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fd[1], 1);
        dup2(fd[1], 2);
        for (int i = 3; i < 256; i++) close(i);
        execv(HELPER, (char *const *)argv);
        _exit(127);
    }
    close(fd[1]);
    size_t len = 0, start = 0, last = 0;
    ssize_t n;
    char file[64] = "";
    int last_pct = -1, truncated = 0;
    while (pid > 0) {
        if (len == sizeof out - 1) {
            if (live) { len = start = last = 0; }
            else {
                char discard[1024];
                n = read(fd[0], discard, sizeof discard);
                if (n < 0 && errno == EINTR) continue;
                if (n <= 0) break;
                truncated = 1;
                continue;
            }
        }
        n = read(fd[0], out + len, sizeof out - 1 - len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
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
    if (pid <= 0) return -1;
    pid_t waited;
    do { waited = waitpid(pid, &st, 0); } while (waited < 0 && errno == EINTR);
    return !truncated && waited == pid && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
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
    if (helper(0, (const char *[]){"inkwell-apps", "list", "--plain", 0})) catalog_failed = 1;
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
    int pages = (nrows + PAGE_ROWS - 1) / PAGE_ROWS;
    if (list_page >= pages) list_page = pages ? pages - 1 : 0;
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

/* Previous and Next, with "Page 2 of 3" between, when there is more than
 * one page. */
static void draw_pager(int y, int page, int pages) {
    prev_btn = next_btn = (rect){0, 0, 0, 0};
    if (pages < 2) return;
    char buf[32];
    if (page > 0) { prev_btn = (rect){MARGIN, y, 260, 80}; pill(prev_btn, "Previous", 0); }
    if (page < pages - 1) { next_btn = (rect){W - MARGIN - 260, y, 260, 80}; pill(next_btn, "Next", 0); }
    snprintf(buf, sizeof buf, "Page %d of %d", page + 1, pages);
    text_center(&f_ui, 28, W / 2, y + 22, buf, 0x60);
}

static void draw_list(void) {
    char buf[120], fit[120];
    header("Apps");
    text(&f_ui, 28, MARGIN, 190, "Apps from the catalogs, for this Kindle.", 0x60);
    text(&f_ui, 28, MARGIN, 232, "Tap one to see what it installs.", 0x60);
    for (int i = 0; i < nrows; i++) rows[i].r = (rect){0, 0, 0, 0};
    for (int i = list_page * PAGE_ROWS; i < nrows && i < (list_page + 1) * PAGE_ROWS; i++) {
        entry *e = &rows[i];
        int y = LIST_Y + (i % PAGE_ROWS) * ROW_H;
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
    draw_pager(PAGER_Y, list_page, (nrows + PAGE_ROWS - 1) / PAGE_ROWS);
    if (!nrows && !message[0])
        snprintf(message, sizeof message, catalog_failed ? "Could not read the catalogs. Is Wi-Fi on?"
                                                         : "No catalog offers an app for this Kindle.");
    else if (catalog_failed && !message[0])
        snprintf(message, sizeof message, "One catalog could not be read. Is Wi-Fi on?");
    draw_message();
    flip_flash();
}

/* What show printed, word-wrapped into screen lines, and what it means. */
static char lines[MAX_LINES][160];
static int nlines, shown_ok, shown_unreviewed, detail_truncated;
static char shown_digest[72];

static void keep_line(const char *l, int n, void *ctx) {
    (void)ctx;
    if (nlines >= MAX_LINES || n >= (int)sizeof lines[0]) { detail_truncated = 1; return; }
    snprintf(lines[nlines++], sizeof lines[0], "%.*s", n, l);
}

/* Runs show once, for this page. Install and update then pass its digest,
 * so a catalog or manifest that changed since is refused. */
static void read_show(const entry *e) {
    nlines = shown_ok = shown_unreviewed = detail_truncated = 0;
    shown_digest[0] = 0;
    if (!e->version[0]) {
        keep_line("No catalog offers this app now. Remove still works.", 51, 0);
        return;
    }
    int rc = helper(0, (const char *[]){"inkwell-apps", "show", e->id, 0});
    const char *c = strstr(out, "\nconfirm:");
    if (rc == 0 && c && sscanf(c + 9, " %64[0-9a-f]", shown_digest) == 1 && strlen(shown_digest) == 64) shown_ok = 1;
    shown_unreviewed = strstr(out, "NOT REVIEWED BY INKWELL") != 0;
    if (!shown_ok) keep_line("Could not read what this app installs, so it cannot be installed now:", 70, 0);
    text_wrap(&f_ui, 26, out, W - 2 * MARGIN, keep_line, 0);
    if (detail_truncated) {
        shown_ok = 0;
        snprintf(lines[nlines < MAX_LINES ? nlines++ : MAX_LINES - 1], sizeof lines[0],
                 "Review too long. Use inkwell-apps show in Terminal.");
    }
}

static void draw_detail(const entry *e, int page) {
    int pages = (nlines + DETAIL_LINES - 1) / DETAIL_LINES, last = page >= pages - 1;
    header(e->name);
    for (int i = page * DETAIL_LINES; i < nlines && i < (page + 1) * DETAIL_LINES; i++)
        text(&f_ui, 26, MARGIN, DETAIL_Y + (i % DETAIL_LINES) * DETAIL_LINE, lines[i], BLACK);
    draw_pager(DETAIL_Y + DETAIL_LINES * DETAIL_LINE + 10, page, pages);
    main_btn = second_btn = (rect){0, 0, 0, 0};
    int can_add = shown_ok && (!e->installed[0] || has_update(e));
    if (last && can_add && shown_unreviewed) {
        text(&f_ui_bold, 28, MARGIN, MESSAGE_Y - 300, "Not reviewed by Inkwell.", BLACK);
        text(&f_ui, 28, MARGIN, MESSAGE_Y - 260, e->installed[0] ? "Update it only if you trust where it comes from."
                                                                 : "Install it only if you trust where it comes from.", BLACK);
    }
    rect full = {MARGIN, MESSAGE_Y - 200, W - 2 * MARGIN, 100};
    int bw = (W - 2 * MARGIN - 40) / 2;
    if (!last) {
        text(&f_ui, 28, MARGIN, full.y + 30, "Read every page to install.", 0x60);
    } else if (!e->installed[0]) {
        if (can_add) { main_btn = full; pill(main_btn, "Install", 1); }
    } else if (can_add) {
        main_btn = (rect){MARGIN, full.y, bw, 100};
        second_btn = (rect){MARGIN + bw + 40, full.y, bw, 100};
        pill(main_btn, "Update", 1);
        pill(second_btn, "Remove", 0);
    } else {
        second_btn = full;
        pill(second_btn, "Remove", 0);
    }
    draw_message();
    flip_flash();
}

/* Installs or updates e as show described it, or removes it, then shows
 * what inkwell-apps said. */
static void act(const entry *e, const char *cmd) {
    char expect[96];
    snprintf(message, sizeof message, "%s %s...", !strcmp(cmd, "remove") ? "Removing" : !strcmp(cmd, "update") ? "Updating" : "Installing", e->name);
    show_message();
    snprintf(expect, sizeof expect, "--expect=%s", shown_digest);
    int rc = !strcmp(cmd, "remove")
        ? helper(1, (const char *[]){"inkwell-apps", "remove", e->id, 0})
        : helper(1, (const char *[]){"inkwell-apps", cmd, e->id, "--yes", expect, shown_unreviewed ? "--unreviewed" : 0, 0});
    message_from_out(rc == 0 ? "Done." : "It did not work.");
}

/* One app's pages. Returns after Back or an action. */
static void detail(int i) {
    entry e = rows[i];
    int page = 0;
    message[0] = 0;
    read_show(&e);
    draw_detail(&e, page);
    for (;;) {
        event ev = input_wait(-1);
        if (ev.type == EV_POWER) { sleep_now(); draw_detail(&e, page); continue; }
        if (ev.type == EV_DOWN) {
            if (hit(back_btn, ev.x, ev.y)) press_on(back_btn);
            else if (hit(main_btn, ev.x, ev.y)) press_on(main_btn);
            else if (hit(second_btn, ev.x, ev.y)) press_on(second_btn);
            else if (hit(prev_btn, ev.x, ev.y)) press_on(prev_btn);
            else if (hit(next_btn, ev.x, ev.y)) press_on(next_btn);
            continue;
        }
        if (ev.type != EV_TAP) continue;
        press_forget();
        if (hit(back_btn, ev.x, ev.y)) { message[0] = 0; return; }
        if (hit(prev_btn, ev.x, ev.y)) { draw_detail(&e, --page); continue; }
        if (hit(next_btn, ev.x, ev.y)) { draw_detail(&e, ++page); continue; }
        if (hit(main_btn, ev.x, ev.y)) { act(&e, e.installed[0] ? "update" : "install"); break; }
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
            else if (hit(prev_btn, e.x, e.y)) press_on(prev_btn);
            else if (hit(next_btn, e.x, e.y)) press_on(next_btn);
            else for (int i = 0; i < nrows; i++) if (hit(rows[i].r, e.x, e.y)) press_on(rows[i].r);
            continue;
        }
        if (e.type != EV_TAP) continue;
        press_forget();
        if (hit(back_btn, e.x, e.y)) return 0;
        if (hit(prev_btn, e.x, e.y)) { list_page--; message[0] = 0; draw_list(); continue; }
        if (hit(next_btn, e.x, e.y)) { list_page++; message[0] = 0; draw_list(); continue; }
        int i = 0;
        while (i < nrows && !hit(rows[i].r, e.x, e.y)) i++;
        if (i == nrows) { press_off(); continue; }
        detail(i);
        load_rows();
        draw_list();
    }
}
