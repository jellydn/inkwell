/* update: Settings' software update screen. Shows this image's version and
 * edition, checks GitHub for a newer release of that edition, and downloads
 * and stages it with inkwell-update. It can also ask for the earlier version
 * back, and switch between stable releases and betas. boot.sh does the
 * install or the rollback at the next restart, before it mounts the image,
 * so this screen never changes the running system.
 * Exits 11 to restart now; Settings passes that on to home and own-init. */
#include "ui.h"

#define HELPER "/usr/local/bin/inkwell-update"
#define LINUX "/mnt/us/linux"
#define MESSAGE_Y 560
#define BETA_Y 960
#define BETA_FLAG LINUX "/update-beta"

static char version[32], staged[32], available[32], message[200];
static long long available_bytes;
static int pw4, has_old, rollback_asked, beta;
static rect main_btn, second_btn, back_old_btn, beta_btn;

static void read_line(const char *path, char *out, int n) {
    FILE *f = fopen(path, "r");
    out[0] = 0;
    if (f) { if (fgets(out, n, f)) out[strcspn(out, "\n")] = 0; fclose(f); }
}

static void read_state(void) {
    read_line("/etc/own/version", version, sizeof version);
    if (!version[0]) strcpy(version, "unknown");
    pw4 = access("/etc/own/pw4-release", F_OK) == 0;
    read_line(LINUX "/UPDATE_READY", staged, sizeof staged);
    has_old = access(LINUX "/alpine.img.old", F_OK) == 0;
    rollback_asked = access(LINUX "/ROLLBACK", F_OK) == 0;
    beta = access(BETA_FLAG, F_OK) == 0;
}

static void card_row(int y, const char *k, const char *v) {
    char fit[120];
    text(&f_ui, 30, MARGIN + 30, y, k, 0x60);
    text_fit(&f_ui_bold, 30, v, W - 2 * MARGIN - 360, fit, sizeof fit);
    text_right(&f_ui_bold, 30, W - MARGIN - 30, y, fit, BLACK);
}

static void draw_message(int now) {
    char fit[200];
    fill(0, MESSAGE_Y - 10, W, 70, WHITE);
    text_fit(&f_ui, 32, message, W - 2 * MARGIN, fit, sizeof fit);
    text(&f_ui, 32, MARGIN, MESSAGE_Y, fit, 0x40);
    if (now) refresh(0, MESSAGE_Y - 10, W, 70, WF_GL16, 0, 0);
}

static void draw(void) {
    char buf[96];
    header("Software update");
    const char *headline = rollback_asked ? "The earlier version is next"
                         : staged[0]      ? "Ready to install"
                         : available[0]   ? "A new version is out"
                                          : "Inkwell updates";
    text(&f_serif_bold, 56, MARGIN, 200, headline, BLACK);

    rrect_line(MARGIN, 310, W - 2 * MARGIN, 3 * 56 + 30, 24, 3, BLACK);
    snprintf(buf, sizeof buf, "Inkwell %s, %s", version, pw4 ? "PW4 edition" : "common edition");
    card_row(330, "This Kindle", buf);
    card_row(386, "Waiting to install", staged[0] ? staged : available[0] ? "not downloaded" : "nothing");
    card_row(442, "Earlier version", has_old ? "kept, to go back to" : "none kept");
    draw_message(0);

    main_btn = (rect){MARGIN, 660, W - 2 * MARGIN, 110};
    second_btn = (rect){MARGIN, 800, W - 2 * MARGIN, 110};
    back_old_btn = (rect){0, 0, 0, 0};
    if (rollback_asked) {
        pill(main_btn, "Restart now", 1);
        pill(second_btn, "Keep this version", 0);
    } else if (staged[0]) {
        pill(main_btn, "Restart and install", 1);
        pill(second_btn, "Remove the update", 0);
    } else {
        if (available[0]) snprintf(buf, sizeof buf, "Download %s (%lld MB)", available, available_bytes >> 20);
        pill(main_btn, available[0] ? buf : "Check for updates", available[0]);
        second_btn = (rect){0, 0, 0, 0};
        if (has_old) {
            back_old_btn = (rect){MARGIN, 800, W - 2 * MARGIN, 110};
            pill(back_old_btn, "Go back to the earlier version", 0);
        }
    }
    beta_btn = (rect){W - MARGIN - 190, BETA_Y + 4, 190, 90};
    text(&f_ui_bold, 36, MARGIN, BETA_Y + 6, "Beta releases", BLACK);
    text(&f_ui, 26, MARGIN, BETA_Y + 58, "Test versions, before they are released", 0x60);
    pill(beta_btn, beta ? "On" : "Off", beta);
    text_center(&f_ui, 26, W / 2, H - 150, "An update installs when the Kindle restarts. If it fails", 0x60);
    text_center(&f_ui, 26, W / 2, H - 110, "to start, Inkwell goes back to the version you have now.", 0x60);
    flip();
}

/* Runs inkwell-update with one argument and shows each line it prints, and
 * the download's progress, as the message. Returns its exit code. */
static int helper(const char *arg) {
    int fd[2];
    if (pipe(fd)) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        dup2(fd[1], 1);
        dup2(fd[1], 2);
        for (int i = 3; i < 256; i++) close(i);
        execl(HELPER, "inkwell-update", arg, (char *)0);
        _exit(127);
    }
    close(fd[1]);
    char buf[512], line[200];
    int len = 0, shown = -1;
    ssize_t n;
    while (pid > 0 && (n = read(fd[0], buf, sizeof buf)) > 0) {
        for (ssize_t i = 0; i < n; i++) {
            if (buf[i] != '\n' && buf[i] != '\r') {
                if (len < (int)sizeof line - 1) line[len++] = buf[i];
                continue;
            }
            line[len] = 0;
            int pct = percent_of(line);
            if (pct >= 0 && pct != shown) {
                shown = pct;
                snprintf(message, sizeof message, "Downloading: %d%%", pct);
                draw_message(1);
            } else if (pct < 0 && len) {
                snprintf(message, sizeof message, "%s", line);
                draw_message(1);
            }
            len = 0;
        }
    }
    close(fd[0]);
    int st = 0;
    if (pid > 0) waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static void check(void) {
    snprintf(message, sizeof message, "Asking GitHub for the newest release...");
    draw_message(1);
    if (helper("check") != 0) return; /* the message says why */
    available[0] = 0;
    char v[32];
    if (sscanf(message, "available %31s %lld", available, &available_bytes) == 2) {
        snprintf(message, sizeof message, "Inkwell %s is out. Downloading it needs Wi-Fi for a few minutes.", available);
    } else if (sscanf(message, "current %31s", v) == 1) {
        snprintf(message, sizeof message, "Inkwell %s is the newest version.", v);
    }
}

int main(void) {
    if (fb_open() || fonts_load()) return 1;
    input_open();
    read_state();
    draw();
    for (;;) {
        event e = input_wait(-1);
        if (e.type == EV_POWER) return 0;
        if (e.type == EV_DOWN) {
            if (hit(back_btn, e.x, e.y)) press_on(back_btn);
            else if (hit(main_btn, e.x, e.y)) press_on(main_btn);
            else if (hit(second_btn, e.x, e.y)) press_on(second_btn);
            else if (hit(back_old_btn, e.x, e.y)) press_on(back_old_btn);
            else if (hit(beta_btn, e.x, e.y)) press_on(beta_btn);
            continue;
        }
        if (e.type != EV_TAP) continue;
        press_forget();
        if (hit(back_btn, e.x, e.y)) return 0;
        if (hit(main_btn, e.x, e.y)) {
            if (rollback_asked || staged[0]) return 11;
            if (available[0]) { helper("download"); available[0] = 0; }
            else check();
        } else if (hit(second_btn, e.x, e.y)) {
            if (rollback_asked) { unlink(LINUX "/ROLLBACK"); sync(); message[0] = 0; }
            else helper("cancel");
        } else if (hit(back_old_btn, e.x, e.y)) {
            helper("rollback");
        } else if (hit(beta_btn, e.x, e.y)) {
            /* What is offered changes, so the next tap checks again. */
            if (beta) unlink(BETA_FLAG);
            else { FILE *f = fopen(BETA_FLAG, "w"); if (f) fclose(f); }
            sync();
            available[0] = 0;
            snprintf(message, sizeof message, beta ? "Stable releases only." : "Betas too. Check for updates to see them.");
        } else {
            press_off();
            continue;
        }
        input_drain();
        read_state();
        draw();
    }
}
