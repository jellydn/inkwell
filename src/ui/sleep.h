/* sleep.h: the sleep screen and suspend, shared by every app. Included by
 * ui.h, which also makes it the idle hook, so any app goes to sleep after
 * IDLE_SECS without a touch and wakes with its page as it was. */
#ifndef SLEEP_H
#define SLEEP_H
#include "eink.h"
#include "gfx.h"
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <strings.h>
#include <sys/wait.h>

#define SLEEP_LIGHT LIGHT_FILE("brightness")
/* The SSH app's flags: SSH over Wi-Fi is on, and should keep working while
 * the Kindle sleeps. A suspended Kindle can't answer, so it then only looks
 * asleep, but only for AWAKE_SECS: a flag left on would otherwise drain a
 * percent or two an hour all night. A host test points these and the files
 * below at scratch files. */
#ifndef SSH_WIFI_FLAG
#define SSH_WIFI_FLAG "/mnt/us/linux/ssh-wifi"
#endif
#ifndef SSH_AWAKE_FLAG
#define SSH_AWAKE_FLAG "/mnt/us/linux/ssh-wifi.awake"
#endif
#ifndef AWAKE_SECS
#define AWAKE_SECS (2 * 3600)
#endif
#ifndef POWER_STATE
#define POWER_STATE "/sys/power/state"
#endif
#ifndef BATTERY_LOG
#define BATTERY_LOG "/mnt/us/linux/battery.log"
#endif
#ifndef BATTERY_CAPACITY
#define BATTERY_CAPACITY BATTERY_FILE("capacity")
#endif

static unsigned night_seed = 12345;
static unsigned night_rng(void) { night_seed = night_seed * 1103515245u + 12345u; return night_seed >> 8; }

/* Grey with ordered dithering between the panel's 16 levels, so gradients
 * come out smooth instead of banded. */
static inline unsigned char shade(int x, int y, int v) {
    int t = bayer8[(y & 7) * 8 + (x & 7)] * 4, l = (v * 15 + t) / 255;
    return (unsigned char)((l > 15 ? 15 : l) * 17);
}

static void draw_night(void) {
    int horizon = H - 330;
    for (int y = 0; y < H; y++) {
        int v = 18 + 70 * y / H;
        unsigned char *row = fb + y * PITCH;
        for (int x = 0; x < W; x++) row[x] = shade(x, y, v);
    }
    night_seed = (unsigned)time(0) / 3600;
    for (int i = 0; i < 160; i++) {
        float x = night_rng() % W, y = night_rng() % horizon, r = 1.2f + (night_rng() % 100) / 40.0f;
        disc(x, y, r, 0xF0);
        if (r > 3.2f) { line(x - r * 3, y, x + r * 3, y, 1.4f, 0xC0); line(x, y - r * 3, x, y + r * 3, 1.4f, 0xC0); }
    }
    /* a crescent moon: the lit disc minus a slightly offset shadow disc */
    float mx = W * 0.68f, my = 330, mr = 140, sx = mx + 58, sy = my - 40, sr = 128;
    for (int y = (int)(my - mr - 2); y <= (int)(my + mr + 2); y++)
        for (int x = (int)(mx - mr - 2); x <= (int)(mx + mr + 2); x++) {
            float lit = cover(hypotf(x + 0.5f - mx, y + 0.5f - my) - mr);
            float dark = cover(hypotf(x + 0.5f - sx, y + 0.5f - sy) - sr);
            blend(x, y, 0xF4, lit * (1 - dark));
        }
    /* two ranges of hills */
    float back[2 * 66], front[2 * 66];
    for (int i = 0; i <= 63; i++) {
        float x = W * i / 63.0f;
        back[2 * i] = x; back[2 * i + 1] = horizon + 40 - 70 * sinf(x / 170.0f + 1) - 40 * sinf(x / 61.0f);
        front[2 * i] = x; front[2 * i + 1] = horizon + 150 - 50 * sinf(x / 230.0f + 3) - 22 * sinf(x / 47.0f);
    }
    back[128] = W; back[129] = H; back[130] = 0; back[131] = H;
    front[128] = W; front[129] = H; front[130] = 0; front[131] = H;
    poly_fill(back, 66, 0x30);
    poly_fill(front, 66, BLACK);
    text_center(&f_serif_italic, 78, W / 2, H - 250, "Inkwell is asleep", 0xF0);
    text_center(&f_ui, 32, W / 2, H - 140, "press the power button to wake", 0xB0);
}

/* ---- the sleep screen ------------------------------------------------------ */

/* The night sky above is the sleep screen unless linux/sleep.conf names a
 * sleep screen of another kind, and how often the sleeping Kindle wakes to
 * update it:
 *
 *     sleep_screen = /mnt/us/linux/sleep.sh
 *     refresh_minutes = 30
 *
 * sleep_screen is a program or shell script by its full path, or the name
 * of one in /usr/local/bin such as dashboard, or night. It is run with
 * Inkwell's root privileges and one word: "sleep" as the Kindle goes to
 * sleep, then (on PW4) "wake" each time the wake alarm wakes it, every
 * refresh_minutes (0 when left out, meaning never). It draws on the panel
 * itself (show-picture does that for a picture), and does whatever else it
 * needs, such as waiting for Wi-Fi (wait-online) and fetching. After
 * "sleep" it exits 0 when it drew something; anything else, and the night
 * sky is drawn. Each run may take up to SLEEP_HOOK_MS, and the power
 * button stops it. The Kindle suspends again after each "wake".
 *
 * Settings writes this file, and /etc/own/sleep-screens lists the choices
 * it offers. Without sleep.conf, sleep_screen = yes in linux/dashboard.conf,
 * from before this file existed, still makes the Dashboard the sleep
 * screen, without waking. A host test points these at scratch files. */
#ifndef SLEEP_CONF
#define SLEEP_CONF "/mnt/us/linux/sleep.conf"
#endif
#ifndef SLEEP_BIN_DIR
#define SLEEP_BIN_DIR "/usr/local/bin"
#endif
#ifndef DASHBOARD_CONF
#define DASHBOARD_CONF "/mnt/us/linux/dashboard.conf"
#endif
#ifndef RTC_DIR
#define RTC_DIR "/sys/class/rtc"
#endif
#ifndef SLEEP_WLAN
#define SLEEP_WLAN "/usr/local/bin/wlan"
#endif
#ifndef SLEEP_HOOK_MS
#define SLEEP_HOOK_MS 90000 /* the most one run of the sleep screen may take */
#endif
#define SLEEP_LOW_BATTERY 5 /* below this percentage the Kindle stays asleep */

/* The value of the first "key = value" line for key in a settings file,
 * trimmed, with lines starting with # left out. 1 when there is one. */
static int conf_get(const char *path, const char *key, char *out, int n) {
    FILE *f = fopen(path, "r");
    char line[1600];
    int found = 0;
    out[0] = 0;
    while (f && !found && fgets(line, sizeof line, f)) {
        char *k = line;
        while (*k == ' ' || *k == '\t') k++;
        if (*k == '#') continue;
        char *v = strchr(k, '=');
        if (!v) continue;
        char *ke = v;
        *v++ = 0;
        while (ke > k && (ke[-1] == ' ' || ke[-1] == '\t')) *--ke = 0;
        if (strcasecmp(k, key)) continue;
        while (*v == ' ' || *v == '\t') v++;
        v[strcspn(v, "\r\n")] = 0;
        for (char *e = v + strlen(v); e > v && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = 0;
        snprintf(out, n, "%s", v);
        found = 1;
    }
    if (f) fclose(f);
    return found;
}
static int conf_yes(const char *v) { return !strcasecmp(v, "yes") || !strcasecmp(v, "on") || !strcasecmp(v, "true") || !strcmp(v, "1"); }

/* Sets key to value in a settings file, in place of its first line for key,
 * or at the end. Other lines and comments stay. 0 when it was saved. */
static int conf_set(const char *path, const char *key, const char *value) {
    char tmp[600], line[1600], k[64];
    snprintf(tmp, sizeof tmp, "%s.new", path);
    FILE *in = fopen(path, "r"), *out = fopen(tmp, "w");
    if (!out) { if (in) fclose(in); return -1; }
    int done = 0;
    while (in && fgets(line, sizeof line, in)) {
        if (!done && sscanf(line, " %63[^= \t#] =", k) == 1 && !strcasecmp(k, key) && line[strspn(line, " \t")] != '#') {
            fprintf(out, "%s = %s\n", key, value);
            done = 1;
        } else fputs(line, out);
    }
    if (in) fclose(in);
    if (!done) fprintf(out, "%s = %s\n", key, value);
    int bad = fflush(out) != 0 || fsync(fileno(out)) != 0;
    bad = (fclose(out) != 0) || bad;
    if (bad || rename(tmp, path)) { unlink(tmp); return -1; }
    return 0;
}

/* A program name for the sleep screen: letters, digits, - and _ only. */
static int sleep_name_ok(const char *v) {
    if (!*v || strlen(v) > 40) return 0;
    for (; *v; v++)
        if (!((*v >= 'a' && *v <= 'z') || (*v >= '0' && *v <= '9') || *v == '-' || *v == '_')) return 0;
    return 1;
}

/* What sleep_screen names, as a command: a full path as it is, a name in
 * SLEEP_BIN_DIR. 0 for the night sky (night, nothing, or no such name). */
static int sleep_command(const char *v, char *cmd, int n) {
    if (v[0] == '/') { snprintf(cmd, n, "%s", v); return 1; }
    char name[48];
    snprintf(name, sizeof name, "%s", v);
    for (char *c = name; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 'a' - 'A';
    if (!sleep_name_ok(name) || !strcmp(name, "night")) return 0;
    snprintf(cmd, n, "%s/%s", SLEEP_BIN_DIR, name);
    return 1;
}

/* The sleep screen's command, and how often it is woken to update. */
typedef struct { char cmd[300]; int minutes; } sleep_hook;

/* 1 when something other than the night sky is the sleep screen. */
static int sleep_hook_load(sleep_hook *h) {
    char v[300];
    h->minutes = 0;
    if (access(SLEEP_CONF, F_OK) == 0) {
        conf_get(SLEEP_CONF, "sleep_screen", v, sizeof v);
        if (!sleep_command(v, h->cmd, sizeof h->cmd)) return 0;
        char m[16];
        if (conf_get(SLEEP_CONF, "refresh_minutes", m, sizeof m)) h->minutes = atoi(m);
        if (h->minutes < 0) h->minutes = 0;
        if (h->minutes > 1440) h->minutes = 1440;
        return 1;
    }
    if (conf_get(DASHBOARD_CONF, "sleep_screen", v, sizeof v) && conf_yes(v)) {
        h->minutes = 0;
        return sleep_command("dashboard", h->cmd, sizeof h->cmd);
    }
    return 0;
}

/* Seconds until the next wake, or 0 to sleep until the power button:
 * PW4 edition only, refresh_minutes > 0, and enough
 * battery. */
static long sleep_hook_interval(const sleep_hook *h) {
    char cap[8];
    if (!pw4_edition() || !h->minutes) return 0;
    board_read(BATTERY_CAPACITY, cap, sizeof cap);
    if (!cap[0] || atoi(cap) < SLEEP_LOW_BATTERY) return 0;
    return h->minutes * 60L;
}

/* 1 when wakealarm at path has no alarm set (empty or "0"), 0 when an
 * alarm is already set or the file can't be read. */
static int rtc_alarm_free(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char b[64];
    size_t k = fread(b, 1, sizeof b - 1, f);
    int failed = ferror(f);
    fclose(f);
    if (failed) return 0;
    b[k] = 0;
    char *p = b;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (!*p) return 1;
    char *e = p;
    while (*e && *e != ' ' && *e != '\t' && *e != '\r' && *e != '\n') e++;
    char *t = e;
    while (*t == ' ' || *t == '\t' || *t == '\r' || *t == '\n') t++;
    if (*t) return 0;
    *e = 0;
    return !strcmp(p, "0");
}

/* Sets a wake alarm secs from now on every free writable clock without
 * touching pre-existing alarms, and returns a bitmask of the clocks this
 * sleep cycle armed so only those are cleared on resume. */
static unsigned rtc_alarm_set(long secs) {
    unsigned owned = 0;
    if (secs <= 0) return 0;
    for (int n = 0; n < 4; n++) {
        char path[160];
        snprintf(path, sizeof path, "%s/rtc%d/wakealarm", RTC_DIR, n);
        if (access(path, R_OK | W_OK) || !rtc_alarm_free(path)) continue;
        FILE *f = fopen(path, "w");
        if (!f) continue;
        int ok = fprintf(f, "+%ld\n", secs) > 0;
        if (fclose(f) == 0 && ok) owned |= 1u << n;
    }
    return owned;
}

/* Clears only the wake alarms armed by rtc_alarm_set(). */
static void rtc_alarm_clear(unsigned owned) {
    for (int n = 0; n < 4; n++) {
        if (!(owned & (1u << n))) continue;
        char path[160];
        snprintf(path, sizeof path, "%s/rtc%d/wakealarm", RTC_DIR, n);
        FILE *f = fopen(path, "w");
        if (f) { fputs("0\n", f); fclose(f); }
    }
}

/* Runs wlan up or down and waits for it ("up" returns at once). */
static int wlan(const char *arg) {
    pid_t pid = fork();
    if (pid == 0) {
        int null = open("/dev/null", O_RDONLY);
        dup2(null, 0);
        /* The screen and input stay with the app, not with wpa_supplicant
         * and udhcpc, which wlan starts and which outlive it. */
        for (int fd = 3; fd < 256; fd++) close(fd);
        execl(SLEEP_WLAN, "wlan", arg, (char *)0);
        _exit(127);
    }
    int st;
    return pid > 0 && waitpid(pid, &st, 0) == pid && WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

/* The Bluetooth app, if it is there, turns Bluetooth off before the Kindle
 * sleeps ("sleep"), as the chip can't be left on through it, and starts it
 * again afterwards if it was on ("wake", which returns at once). */
#ifndef BLUETOOTH
#define BLUETOOTH "/usr/local/apps/bluetooth/bt"
#endif
static int bluetooth(const char *arg) {
    if (!board_pw4() || access(BLUETOOTH, X_OK)) return 1;
    pid_t pid = fork();
    if (pid == 0) {
        int null = open("/dev/null", O_RDWR);
        dup2(null, 0); dup2(null, 1); dup2(null, 2);
        for (int fd = 3; fd < 256; fd++) close(fd);
        execlp("timeout", "timeout", "-k", "2", "15", BLUETOOTH, arg, (char *)0);
        _exit(127);
    }
    int status;
    return pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static int stay_awake(void) {
    return (keyfd >= 0 || keyfd2 >= 0) && access(SSH_WIFI_FLAG, F_OK) == 0 && access(SSH_AWAKE_FLAG, F_OK) == 0;
}

/* Waits for the power button or opening the cover (1), ignoring taps, or
 * until timeout_ms has passed (0). A timeout below 0 waits for the button. */
static int wait_for_power(long timeout_ms) {
    long deadline = mono_ms() + timeout_ms;
    for (;;) {
        long left = timeout_ms < 0 ? -1 : deadline - mono_ms();
        if (timeout_ms >= 0 && left <= 0) return 0;
        struct pollfd p[3] = {{keyfd, POLLIN, 0}, {keyfd2, POLLIN, 0}, {coverfd, POLLIN, 0}};
        if (poll(p, 3, (int)left) > 0) {
            int opened = p[2].revents && cover_event() == COVER_OPENED;
            if (power_pressed() || opened) return 1;
        }
    }
}

/* A battery.log line as the Kindle suspends and as it wakes. own-init's
 * ten-minute samples stop while it is suspended, so without these a night
 * shows only its two ends. Synced, since the owner may have to reboot a
 * Kindle that doesn't come back. */
static void battery_note(const char *state) {
    char cap[8];
    board_read(BATTERY_CAPACITY, cap, sizeof cap);
    FILE *f = cap[0] ? fopen(BATTERY_LOG, "a") : 0;
    if (!f) return;
    fprintf(f, "%ld %s %s\n", (long)time(0), cap, state);
    fflush(f);
    fsync(fileno(f));
    fclose(f);
}

/* Runs the sleep screen with "sleep" or "wake" and returns its exit code:
 * -1 if it could not run or took longer than timeout_ms, and -2 if the
 * power button was pressed meanwhile. It gets a process group of its own,
 * so stopping it stops what it started too. A script on the drive, which
 * may not be executable there, runs with sh. */
static int sleep_hook_run(const sleep_hook *h, const char *event, long timeout_ms) {
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0);
        int null = open("/dev/null", O_RDONLY);
        dup2(null, 0);
        for (int fd = 3; fd < 256; fd++) close(fd); /* the screen and input stay with the app */
        setenv("PATH", "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin", 1);
        execl(h->cmd, h->cmd, event, (char *)0);
        if (errno == EACCES || errno == ENOEXEC) execl("/bin/sh", "sh", h->cmd, event, (char *)0);
        _exit(127);
    }
    if (pid < 0) return -1;
    setpgid(pid, pid);
    long deadline = mono_ms() + timeout_ms;
    for (;;) {
        int st;
        pid_t r = waitpid(pid, &st, WNOHANG);
        if (r == pid) return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
        if (r < 0) { if (errno == EINTR) continue; return -1; }
        int pressed = wait_for_power(100);
        if (pressed || mono_ms() >= deadline) {
            kill(-pid, SIGKILL);
            waitpid(pid, &st, 0);
            return pressed ? -2 : -1;
        }
    }
}

/* Seconds on a clock that keeps counting while the Kindle is suspended. */
static long boot_secs(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_BOOTTIME, &t) != 0) return -1;
    return (long)t.tv_sec;
}
#ifndef BOOT_SECS /* a host test has a clock of its own, to "sleep" for hours */
#define BOOT_SECS() boot_secs()
#endif

/* Shows the sleep screen and suspends until the power button wakes us. With
 * refresh_minutes set, the Kindle also wakes by itself to run the sleep
 * screen again and suspends straight after, with this function still
 * running. */
static void sleep_panel(void) {
    int awake = stay_awake(), keys = keyfd >= 0 || keyfd2 >= 0;
    sleep_hook hv, *h = sleep_hook_load(&hv) ? &hv : 0;
    int light = -1;
    FILE *f = fopen(SLEEP_LIGHT, "r");
    if (f) { if (fscanf(f, "%d", &light) != 1) light = -1; fclose(f); }
    if ((f = fopen(SLEEP_LIGHT, "w"))) { fputs("0\n", f); fclose(f); }
    int drew = 0;
    if (h) {
        /* A second press of the power button meanwhile means not to sleep
         * after all. */
        int r = sleep_hook_run(h, "sleep", SLEEP_HOOK_MS);
        if (r == -2) {
            if (light >= 0 && (f = fopen(SLEEP_LIGHT, "w"))) { fprintf(f, "%d\n", light); fclose(f); }
            return;
        }
        drew = r == 0;
    }
    if (!drew) draw_night();
    if (awake) {
        if (drew) fill(0, H - 110, W, 80, WHITE);
        text_center(&f_ui, 28, W / 2, H - 86, "SSH over Wi-Fi stays on for 2 hours", 0x90);
    }
    if (!drew) refresh_all();
    else if (awake) refresh(0, H - 110, W, 80, WF_GC16, 0, 1);
    sync();
    int bt_ok = bluetooth("sleep");
    if (!bt_ok) fprintf(stderr, "sleep: Bluetooth shutdown failed; skipping suspend\n");
    if (awake || !bt_ok) standby_led_off();
    int woke = !bt_ok ? (keys ? wait_for_power(-1) : 1) : awake && wait_for_power(AWAKE_SECS * 1000L);
    while (!woke) {
        /* The cover may have reopened while drawing or syncing. */
        if (cover_event() == COVER_OPENED) break;
        /* On PW3, USB-attached mem suspend can early-resume and strand the
         * Hall IRQ. Keep the sleep screen up until wake or unplug; after
         * unplug, the normal suspend path can save battery. */
        if (wario_usb_attached()) {
            if (wait_for_power(1000)) break;
            continue;
        }
        /* The write returns once the Kindle wakes. The kernel can refuse
         * (a driver busy, or the USB cable in), and the write then fails
         * at once: stay on the sleep screen until the button instead of
         * waking straight back up. On PW4, suspend only after its Wi-Fi
         * driver has stopped, since leaving it loaded can break recovery. */
        long secs = h ? sleep_hook_interval(h) : 0;
        int pw4 = board_pw4(), fired = 0; /* fired: it is time to run the sleep screen again */
        int ok = !pw4 || wlan("down");
        if (ok) {
            unsigned armed = secs > 0 ? rtc_alarm_set(secs) : 0;
            if (secs > 0 && !armed) fprintf(stderr, "sleep: no clock took a wake alarm, the sleep screen stays as it is\n");
            long t0 = BOOT_SECS();
            if (t0 < 0 && armed) { rtc_alarm_clear(armed); armed = 0; }
            /* Always a pair: a refused suspend logs both in the same second. */
            battery_note("Suspend");
            standby_led_off();
            ok = (f = fopen(POWER_STATE, "w")) != 0;
            if (ok) { ok = fputs("mem\n", f) >= 0; ok = (fclose(f) == 0) && ok; }
            battery_note("Resume");
            long t1 = BOOT_SECS();
            long slept = t0 < 0 || t1 < t0 ? -1 : t1 - t0;
            if (armed) rtc_alarm_clear(armed);
            /* The alarm woke us if its time has come and the power button,
             * whose press arrives a moment after the wake, wasn't pressed. */
            fired = ok && armed && slept >= secs - 2 && !wait_for_power(300);
        }
        if (!ok && keys) wait_for_power(-1);
        if (pw4) wlan("up"); /* in the background: the sleep screen waits for it if it needs it */
        if (!fired) break;
        woke = sleep_hook_run(h, "wake", SLEEP_HOOK_MS) == -2;
        sync(); /* what it saved, before the next suspend */
    }
    if (light >= 0 && (f = fopen(SLEEP_LIGHT, "w"))) { fprintf(f, "%d\n", light); fclose(f); }
    bluetooth("wake");
}

/* The passcode's hash, when one is set (see lock.h). */
#ifndef PASSCODE_FILE
#define PASSCODE_FILE "/mnt/us/linux/passcode"
#endif

/* With a passcode set, the lock app asks for it, unless the Kindle slept
 * for less than the owner's grace (slept seconds, -1 to always ask). 1 lets
 * the owner in, 0 sends the Kindle back to sleep. Anything but the lock
 * app's "sleep again" (no lock app, a crash) lets the owner in rather than
 * locking them out of their own Kindle. */
static int unlocked(long slept) {
    if (access(PASSCODE_FILE, F_OK)) return 1;
    char secs[24];
    snprintf(secs, sizeof secs, "%ld", slept);
    pid_t pid = fork();
    if (pid == 0) {
        execl("/usr/local/bin/lock", "lock", secs, (char *)0);
        _exit(127);
    }
    int st = 0;
    if (pid < 0 || waitpid(pid, &st, 0) != pid) return 1;
    return !WIFEXITED(st) || WEXITSTATUS(st) != 1;
}

/* Sleeps again until the passcode, if one is set, is typed. A sleep from
 * the lock screen always asks again. */
static void lock_now(long slept) {
    while (!unlocked(slept)) {
        input_drain(); /* the lock app already took the power button's press */
        sleep_panel();
        slept = -1;
    }
    input_drain(); /* the keypad's taps are queued for this app too */
}

static void sleep_now(void) {
    /* Upright while asleep: the Dashboard draws its sleep screen straight
     * onto the panel, which a turned refresh would cover. */
    int turned = screen_turned;
    screen_turn(UPRIGHT);
    snapshot page = snap(0, 0, W, H);
    long asleep = boot_secs();
    sleep_panel();
    long awake = boot_secs();
    lock_now(asleep < 0 || awake < asleep ? -1 : awake - asleep);
    unsnap(&page);
    refresh_all();
    input_drain();
    idle_touch();
    screen_turn(turned);
}

__attribute__((constructor)) static void sleep_install(void) { idle_hook = sleep_now; }

#endif
