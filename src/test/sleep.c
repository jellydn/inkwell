/* Host regression test for the idle sleep: the Kindle suspends at once
 * without Keep on while asleep, stays up for the power button with it, and
 * suspends anyway once AWAKE_SECS have passed. Each suspend adds a Suspend
 * and a Resume line to battery.log. With a sleep screen named in
 * sleep.conf, it runs with "sleep" as the Kindle goes to sleep, a wake alarm
 * is set, and a wake by the alarm runs it with "wake" and suspends again.
 * RAM framebuffer, mocked ioctl, a pipe for the power button, a clock that
 * jumps over each suspend, scripts in place of the sleep screen and scratch
 * files for sysfs and the flags.
 * Usage: sleep <scratch dir> */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <linux/netlink.h>

/* Feed kernel messages through a datagram pair so poll and the nonblocking
 * drain work as on device. Only the sender address is simulated. */
static int sender;
static ssize_t fixture_recvfrom(int fd, void *buf, size_t n, int flags, struct sockaddr *a, socklen_t *len) {
    struct sockaddr_nl from = {.nl_family = AF_NETLINK, .nl_pid = sender};
    memcpy(a, &from, sizeof from);
    *len = sizeof from;
    return recv(fd, buf, n, flags);
}
#define recvfrom fixture_recvfrom

static char wifi_flag[512], awake_flag[512], power_state[512], battery_log[512], capacity[512];
#define SSH_WIFI_FLAG wifi_flag
#define SSH_AWAKE_FLAG awake_flag
#define POWER_STATE power_state
#define BATTERY_LOG battery_log
#define BATTERY_CAPACITY capacity
#define AWAKE_SECS 1
static char charger[512], power_flag[512], wario_present[512], green_led[512];
#define WARIO_CHARGER_PRESENT wario_present
#define WARIO_GREEN_LED_CTRL green_led
#define CHARGER_ONLINE charger
#define POWER_SAVE_FLAG power_flag
static char sleep_conf[512], bin_dir[512], dash_conf[512], rtc_dir[512], wlan_bin[512];
#define SLEEP_CONF sleep_conf
#define SLEEP_BIN_DIR bin_dir
#define DASHBOARD_CONF dash_conf
#define RTC_DIR rtc_dir
#define SLEEP_WLAN wlan_bin
#define SLEEP_HOOK_MS 5000
static long fake_clock(void);
#define BOOT_SECS() fake_clock()

static int fixture_ioctl(int, unsigned long, ...);
#define ioctl fixture_ioctl
#include "../ui/ui.h"
#undef ioctl
#undef recvfrom

static int fixture_ioctl(int fd, unsigned long request, ...) { (void)fd; (void)request; return 0; }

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

static void get(const char *path, char *out, size_t n) {
    FILE *f = fopen(path, "r");
    size_t k = f ? fread(out, 1, n - 1, f) : 0;
    out[k] = 0;
    if (f) fclose(f);
}

/* The clock sleep_panel reads just before and just after each suspend. Its
 * first step_calls readings each jump fake_step seconds on, so a suspend
 * between two of them looks that long. Each reading also notes the wake
 * alarm as it is set at that moment. */
static long fake_t, fake_step;
static int clock_calls, step_calls;
static char alarm_file[600], alarm_seen[8][32];
static unsigned char moon_seen; /* the page where the moon goes, at the first suspend */
static long fake_clock(void) {
    if (clock_calls < 8) get(alarm_file, alarm_seen[clock_calls], sizeof alarm_seen[0]);
    if (!clock_calls) moon_seen = fb[330 * PITCH + 729];
    return fake_t += clock_calls++ < step_calls ? fake_step : 0;
}

static int press[2];
static void press_power(void) {
    struct input_event ev = {.type = EV_KEY, .code = KEY_POWER, .value = 1};
    if (write(press[1], &ev, sizeof ev) != (ssize_t)sizeof ev) exit(2);
}

/* Sends a power press once wait_file has been written, so an earlier
 * sleep_hook_run("sleep") finishes before the button arrives. */
static pid_t press_after(const char *wait_file) {
    pid_t pid = fork();
    if (pid == 0) {
        for (int i = 0; i < 200; i++) {
            struct stat st;
            if (stat(wait_file, &st) == 0 && st.st_size > 0) break;
            usleep(10000);
        }
        press_power();
        _exit(0);
    }
    if (pid < 0) exit(2);
    return pid;
}

/* Sleeps once from a clean log and state file; returns the seconds asleep. */
static double sleep_once(char *log, size_t n) {
    put(power_state, "");
    put(battery_log, "");
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    sleep_now();
    clock_gettime(CLOCK_MONOTONIC, &b);
    get(battery_log, log, n);
    return (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
}

/* Two lines, "<now> 57 Suspend" then "<now> 57 Resume". */
static int suspend_logged(const char *log) {
    long t1, t2, now = time(0);
    int p1, p2;
    char s1[16], s2[16], end;
    return sscanf(log, "%ld %d %15s %ld %d %15s %c", &t1, &p1, s1, &t2, &p2, s2, &end) == 6 &&
           p1 == 57 && p2 == 57 && !strcmp(s1, "Suspend") && !strcmp(s2, "Resume") &&
           now - t1 <= 5 && t1 <= t2 && t2 <= now;
}

static int lines(const char *s) {
    int n = 0;
    for (; *s; s++) n += *s == '\n';
    return n;
}

/* One sleep with a sleep screen: the clock jumps 30 minutes over each of
 * the first `wakes` suspends. Leaves what it was run with in ran. */
static void hook_sleep(const char *dir, int wakes, char *ran, size_t n, char *log, size_t ln) {
    char path[600];
    snprintf(path, sizeof path, "%s/hook.ran", dir);
    put(path, "");
    if (access(alarm_file, F_OK) == 0) put(alarm_file, "");
    memset(alarm_seen, 0, sizeof alarm_seen);
    fake_t = 0; fake_step = 1800; clock_calls = 0; step_calls = 2 * wakes;
    sleep_once(log, ln);
    get(path, ran, n);
}

/* 1 when the night sky was on the page as the Kindle suspended: the moon
 * leaves nothing of the 0x42 the page was filled with. (Waking puts the
 * app's page back.) */
static int night_drawn(void) { return moon_seen != 0x42; }

static void sleep_screen(const char *dir) {
    char path[600], ran[256], log[512], state[64], hook[600], script[600];
    char alarm1[600], wlan_ran_path[600], wlan_exit_path[600], wlan_ran[256];
    snprintf(sleep_conf, sizeof sleep_conf, "%s/sleep.conf", dir);
    snprintf(dash_conf, sizeof dash_conf, "%s/dashboard.conf", dir);
    snprintf(bin_dir, sizeof bin_dir, "%s", dir);
    snprintf(hook, sizeof hook, "%s/myscreen", dir);
    snprintf(script, sizeof script, "%s/sleep.sh", dir);
    snprintf(rtc_dir, sizeof rtc_dir, "%s/rtc", dir);
    snprintf(alarm_file, sizeof alarm_file, "%s/rtc/rtc0/wakealarm", dir);
    snprintf(alarm1, sizeof alarm1, "%s/rtc/rtc1/wakealarm", dir);
    snprintf(wlan_bin, sizeof wlan_bin, "%s/wlan", dir);
    snprintf(wlan_ran_path, sizeof wlan_ran_path, "%s/wlan.ran", dir);
    snprintf(wlan_exit_path, sizeof wlan_exit_path, "%s/wlan.exit", dir);
    /* rtc0 takes a wake alarm, rtc1 has none initially */
    snprintf(path, sizeof path, "%s/rtc/rtc0", dir);
    if (mkdir(rtc_dir, 0700) || mkdir(path, 0700)) exit(2);
    snprintf(path, sizeof path, "%s/rtc/rtc1", dir);
    if (mkdir(path, 0700)) exit(2);
    put(alarm_file, "");
    /* Mock wlan helper for PW4 tests: records down/up and returns wlan.exit on down. */
    char body[1200];
    snprintf(body, sizeof body, "#!/bin/sh\necho \"$1\" >> '%s'\n"
             "[ \"$1\" = down ] && exit \"$(cat '%s')\"\nexit 0\n", wlan_ran_path, wlan_exit_path);
    put(wlan_bin, body);
    chmod(wlan_bin, 0700);
    put(wlan_exit_path, "0\n");
    /* The sleep screen notes how it was run, then sleeps for the seconds in
     * hook.slow and exits with the number in hook.exit. As a program in
     * SLEEP_BIN_DIR, and as a script that isn't executable, as on the
     * drive. */
    snprintf(body, sizeof body, "#!/bin/sh\necho \"$1\" >> '%s/hook.ran'\n"
             "sleep \"$(cat '%s/hook.slow')\"\nexit \"$(cat '%s/hook.exit')\"\n", dir, dir, dir);
    put(hook, body);
    chmod(hook, 0700);
    put(script, body);
    chmod(script, 0600);
    char ex[600], slow[600];
    snprintf(ex, sizeof ex, "%s/hook.exit", dir);
    snprintf(slow, sizeof slow, "%s/hook.slow", dir);
    put(ex, "0\n");
    put(slow, "0\n");
    put(capacity, "57\n");
    unlink(wifi_flag);

    /* Which sleep screen. */
    sleep_hook h;
    check(!sleep_hook_load(&h), "no sleep.conf and no Dashboard: the night sky");
    put(dash_conf, "ics = https://example.com/a.ics\nsleep_screen = no\n");
    check(!sleep_hook_load(&h), "the Dashboard only when its old setting says so");
    put(dash_conf, "ics = https://example.com/a.ics\nsleep_screen = yes\n");
    snprintf(path, sizeof path, "%s/dashboard", dir);
    check(sleep_hook_load(&h) && !strcmp(h.cmd, path) && h.minutes == 0,
          "without sleep.conf, dashboard.conf's sleep_screen = yes still picks the Dashboard, without waking");
    put(sleep_conf, "sleep_screen = night\n");
    check(!sleep_hook_load(&h), "sleep.conf takes over from dashboard.conf");
    unlink(dash_conf);
    put(sleep_conf, "# mine\n Sleep_Screen = MyScreen \r\n");
    check(sleep_hook_load(&h) && !strcmp(h.cmd, hook) && h.minutes == 0,
          "a name is a program in the image's programs, periodic wake off by default");
    put(sleep_conf, "sleep_screen = ../../mnt/us/run\n");
    check(!sleep_hook_load(&h), "a relative path is no name");
    snprintf(body, sizeof body, "sleep_screen = %s\nrefresh_minutes = 99999\n", script);
    put(sleep_conf, body);
    check(sleep_hook_load(&h) && !strcmp(h.cmd, script) && h.minutes == 1440, "a full path is used as it is; at most once a day");
    put(sleep_conf, "sleep_screen = myscreen\nrefresh_minutes = -5\n");
    check(sleep_hook_load(&h) && h.minutes == 0, "a negative refresh is none");

    /* Settings saves a setting and leaves the rest of the file. */
    put(sleep_conf, "# mine\nsleep_screen = night\n#refresh_minutes = 5\nother = 1\n");
    check(!conf_set(sleep_conf, "sleep_screen", "myscreen") && !conf_set(sleep_conf, "refresh_minutes", "15"), "settings are saved");
    char conf[256];
    get(sleep_conf, conf, sizeof conf);
    check(!strcmp(conf, "# mine\nsleep_screen = myscreen\n#refresh_minutes = 5\nother = 1\nrefresh_minutes = 15\n"),
          "in place of the old line, after the others when new, comments kept");
    unlink(sleep_conf);
    check(!conf_set(sleep_conf, "sleep_screen", "dashboard"), "a new file is made");
    get(sleep_conf, conf, sizeof conf);
    check(!strcmp(conf, "sleep_screen = dashboard\n"), "with only that setting");
    put(sleep_conf, "sleep_screen = myscreen\nrefresh_minutes = 30\n");

    /* PW3: sleep screen still runs on sleep, but periodic wake is off until
     * PW3 RTC behavior is tested. */
    board_is_pw4 = 0;
    check(sleep_hook_load(&h) && sleep_hook_interval(&h) == 0, "PW3: periodic wake is disabled");
    memset(fb, 0x42, (size_t)PITCH * H);
    hook_sleep(dir, 1, ran, sizeof ran, log, sizeof log);
    check(!strcmp(ran, "sleep\n") && !night_drawn() && !alarm_seen[0][0] && suspend_logged(log),
          "PW3: draws sleep screen and suspends once without arming an RTC alarm");

    /* PW4 common edition retains the ordinary suspend path. */
    board_is_pw4 = 1;
    pw4_release = 0;
    check(sleep_hook_load(&h) && sleep_hook_interval(&h) == 0, "PW4 common: periodic wake is disabled");
    /* PW4 edition: scheduled wake is active. */
    pw4_release = 1;
    check(sleep_hook_interval(&h) == 1800, "PW4 edition: periodic wake is enabled");
    unlink(capacity);
    check(sleep_hook_interval(&h) == 0, "unknown battery: no periodic wake");
    put(capacity, "57\n");
    put(wlan_ran_path, "");

    /* Going to sleep: it draws, so the night sky doesn't. */
    memset(fb, 0x42, (size_t)PITCH * H);
    hook_sleep(dir, 0, ran, sizeof ran, log, sizeof log);
    check(!strcmp(ran, "sleep\n") && !night_drawn() && suspend_logged(log), "it runs with sleep, draws instead of the night sky, and the Kindle suspends");
    put(ex, "1\n");
    memset(fb, 0x42, (size_t)PITCH * H);
    hook_sleep(dir, 0, ran, sizeof ran, log, sizeof log);
    check(!strcmp(ran, "sleep\n") && night_drawn(), "when it fails, the night sky");
    put(ex, "0\n");

    /* Woken once by the alarm: run with wake, then asleep until the button. */
    hook_sleep(dir, 1, ran, sizeof ran, log, sizeof log);
    check(!strcmp(ran, "sleep\nwake\n"), "a wake by the alarm runs it with wake");
    check(!strcmp(alarm_seen[0], "+1800\n") && !strcmp(alarm_seen[2], "+1800\n"), "the wake alarm is set before each suspend");
    check(!strcmp(alarm_seen[1], "+1800\n") && clock_calls == 4, "two suspends, each timed");
    get(alarm_file, state, sizeof state);
    check(!strcmp(state, "0\n"), "the alarm is cleared once awake");
    check(lines(log) == 4, "both suspends are in the battery log");

    /* Three wakes, whatever it answers to wake. */
    put(ex, "1\n");
    hook_sleep(dir, 3, ran, sizeof ran, log, sizeof log);
    check(!strcmp(ran, "sleep\nwake\nwake\nwake\n") && lines(log) == 8, "it is run at every wake, failing or not");
    put(ex, "0\n");

    /* Pre-existing RTC alarms are preserved: never overwritten or cleared. */
    put(alarm_file, "1700000000\n");
    put(alarm1, "1700000500\n");
    snprintf(path, sizeof path, "%s/hook.ran", dir);
    put(path, "");
    memset(alarm_seen, 0, sizeof alarm_seen);
    fake_t = 0; fake_step = 1800; clock_calls = 0; step_calls = 2;
    sleep_once(log, sizeof log);
    get(path, ran, sizeof ran);
    get(alarm_file, state, sizeof state);
    check(!strcmp(state, "1700000000\n"), "pre-existing alarm on rtc0 is preserved");
    get(alarm1, state, sizeof state);
    check(!strcmp(state, "1700000500\n"), "pre-existing alarm on rtc1 is preserved");
    check(!strcmp(ran, "sleep\n") && suspend_logged(log), "with all clocks occupied it suspends once without waking");

    /* One occupied clock and one free clock: only the free clock is armed
     * and cleared; the pre-existing alarm stays intact. */
    put(alarm_file, "");
    put(alarm1, "1700000500\n");
    hook_sleep(dir, 1, ran, sizeof ran, log, sizeof log);
    check(!strcmp(ran, "sleep\nwake\n"), "free rtc0 still drives scheduled wakes");
    get(alarm_file, state, sizeof state);
    check(!strcmp(state, "0\n"), "owned rtc0 alarm is cleared on resume");
    get(alarm1, state, sizeof state);
    check(!strcmp(state, "1700000500\n"), "pre-existing rtc1 alarm is never cleared");
    unlink(alarm1);

    /* The power button, not the alarm: awake after one suspend. */
    hook_sleep(dir, 0, ran, sizeof ran, log, sizeof log);
    check(!strcmp(ran, "sleep\n") && suspend_logged(log), "a wake before the alarm's time is the power button's");

    /* A script on the drive, without the execute bit, runs with sh. */
    snprintf(body, sizeof body, "sleep_screen = %s\nrefresh_minutes = 30\n", script);
    put(sleep_conf, body);
    hook_sleep(dir, 1, ran, sizeof ran, log, sizeof log);
    check(!strcmp(ran, "sleep\nwake\n"), "a script that isn't executable runs with sh");
    put(sleep_conf, "sleep_screen = myscreen\nrefresh_minutes = 30\n");

    /* No wakes with refresh_minutes = 0 or nearly flat. */
    put(sleep_conf, "sleep_screen = myscreen\nrefresh_minutes = 0\n");
    hook_sleep(dir, 1, ran, sizeof ran, log, sizeof log);
    check(!alarm_seen[0][0] && !strcmp(ran, "sleep\n"), "refresh_minutes = 0: no wake alarm");
    put(sleep_conf, "sleep_screen = myscreen\nrefresh_minutes = 30\n");
    put(capacity, "3\n");
    hook_sleep(dir, 1, ran, sizeof ran, log, sizeof log);
    check(!alarm_seen[0][0], "a nearly flat battery: no wake alarm");
    put(capacity, "57\n");

    /* Failed wlan down: waits for power button, never arms RTC or loops wake. */
    put(wlan_exit_path, "1\n");
    put(wlan_ran_path, "");
    put(alarm_file, "");
    snprintf(path, sizeof path, "%s/hook.ran", dir);
    put(path, "");
    put(power_state, "");
    put(battery_log, "");
    pid_t wp = press_after(wlan_ran_path);
    sleep_now();
    waitpid(wp, 0, 0);
    get(path, ran, sizeof ran);
    get(alarm_file, state, sizeof state);
    get(wlan_ran_path, wlan_ran, sizeof wlan_ran);
    get(battery_log, log, sizeof log);
    check(!strcmp(ran, "sleep\n") && !state[0] && !log[0] && !strcmp(wlan_ran, "down\nup\n"),
          "failed wlan down waits for power without arming RTC or running wake");
    put(wlan_exit_path, "0\n");

    /* Refused kernel suspend: clears owned RTC alarm, waits for power button,
     * never loops wake. */
    put(wlan_ran_path, "");
    put(alarm_file, "");
    put(path, "");
    unlink(power_state);
    if (mkdir(power_state, 0700)) exit(2);
    put(battery_log, "");
    wp = press_after(battery_log);
    sleep_now();
    waitpid(wp, 0, 0);
    rmdir(power_state);
    get(path, ran, sizeof ran);
    get(alarm_file, state, sizeof state);
    get(wlan_ran_path, wlan_ran, sizeof wlan_ran);
    get(battery_log, log, sizeof log);
    check(!strcmp(ran, "sleep\n") && !strcmp(state, "0\n") && suspend_logged(log) && !strcmp(wlan_ran, "down\nup\n"),
          "refused suspend clears owned alarm and waits for power without running wake");

    /* No clock takes an alarm: asleep until the button, as without one. */
    unlink(alarm_file);
    hook_sleep(dir, 1, ran, sizeof ran, log, sizeof log);
    check(suspend_logged(log), "without a wake alarm it suspends once");
    put(alarm_file, "");

    /* A second press while it is still drawing: no sleep. */
    put(slow, "3\n");
    press_power();
    put(power_state, "");
    put(battery_log, "");
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    sleep_now();
    clock_gettime(CLOCK_MONOTONIC, &b);
    get(power_state, state, sizeof state);
    check(!state[0] && b.tv_sec - a.tv_sec < 2, "the power button while it runs stops it and stays awake");

    /* One that hangs is stopped after SLEEP_HOOK_MS, and the night sky shows. */
    put(slow, "30\n");
    memset(fb, 0x42, (size_t)PITCH * H);
    clock_gettime(CLOCK_MONOTONIC, &a);
    hook_sleep(dir, 0, ran, sizeof ran, log, sizeof log);
    clock_gettime(CLOCK_MONOTONIC, &b);
    check(b.tv_sec - a.tv_sec < 10 && night_drawn() && suspend_logged(log), "one that hangs is stopped, and the Kindle sleeps anyway");
    put(slow, "0\n");

    board_is_pw4 = 0;
    unlink(sleep_conf);
}

static int sleeps;
static void count_sleep(void) { sleeps++; }

static void send_cover(int fd, const char *data, size_t n) {
    if (write(fd, data, n) != (ssize_t)n) exit(2);
}

static void cover_test(void) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0, pair)) exit(2);
    coverfd = pair[0];
    static const char shut[] = "online@/devices/virtual/misc/hall\0HALLSENSOR=closed";
    static const char open[] = "offline@/devices/virtual/misc/hall\0HALLSENSOR=opened";
    void (*saved)(void) = idle_hook;
    idle_hook = count_sleep;
    sender = 42;
    send_cover(pair[1], shut, sizeof shut);
    check(input_wait(0).type == EV_NONE && !sleeps, "ignore a userspace sender");
    sender = 0;
    send_cover(pair[1], shut, 9);
    send_cover(pair[1], "online@/devices/virtual/misc/hall2", sizeof "online@/devices/virtual/misc/hall2");
    check(input_wait(0).type == EV_NONE && !sleeps, "ignore partial and unrelated events");
    send_cover(pair[1], shut, sizeof shut);
    send_cover(pair[1], open, sizeof open);
    check(input_wait(0).type == EV_NONE && !sleeps, "ignore a close already followed by an open");
    send_cover(pair[1], shut, sizeof shut);
    check(input_wait(0).type == EV_NONE && sleeps == 1, "close sleeps without sending an app the power key");
    send_cover(pair[1], shut, sizeof shut);
    check(!wait_for_power(10), "closing the cover during sleep does not wake");
    send_cover(pair[1], open, sizeof open);
    check(wait_for_power(100), "opening the cover wakes a waiting sleep screen");
    idle_hook = 0;
    send_cover(pair[1], shut, sizeof shut);
    check(input_wait(0).type == EV_POWER, "lock and Dashboard handle their own sleep");
    idle_hook = saved;
    char log[512];
    send_cover(pair[1], open, sizeof open);
    sleep_once(log, sizeof log);
    check(!log[0], "opening while drawing cancels a pending suspend");
    close(pair[0]);
    close(pair[1]);
    coverfd = -1;
}

/* Whether idle_check sleeps, that many seconds after the last touch. */
static int slept_idle;
static void idle_slept(void) { slept_idle++; }
static int sleeps_after(int secs, const char *online) {
    put(charger, online);
    last_input = time(0) - secs;
    slept_idle = 0;
    idle_check();
    return slept_idle;
}
static void idle_sleep(const char *dir) {
    void (*hook)(void) = idle_hook;
    int was = board_is_pw4;
    idle_hook = idle_slept;
    snprintf(charger, sizeof charger, "%s/charger", dir);
    board_is_pw4 = 1;
    int edition = pw4_release;
    snprintf(power_flag, sizeof power_flag, "%s/power-save", dir);
    pw4_release = 1;
    check(!sleeps_after(301, "0\n") && sleeps_after(901, "0\n"), "PW4 without opt-in sleeps after 15 minutes");
    put(power_flag, "");
    pw4_release = 0;
    check(!sleeps_after(301, "0\n") && sleeps_after(901, "0\n"), "common edition ignores the power-saving flag");
    pw4_release = 1;
    check(!sleeps_after(290, "0\n") && sleeps_after(301, "0\n"), "a PW4 on battery sleeps after 5 minutes");
    check(!sleeps_after(890, "1\n") && sleeps_after(901, "1\n"), "on the charger after 15");
    check(!sleeps_after(600, "1\n") && !sleeps_after(610, "0\n"), "unplugging doesn't put it to sleep at once");
    check(time(0) - last_input < 5 && sleeps_after(301, "0\n"), "but 5 minutes later it does");
    board_is_pw4 = 0;
    check(!sleeps_after(890, "0\n") && sleeps_after(901, "0\n"), "a PW3 sleeps after 15 minutes, as before");
    unlink(charger);
    unlink(power_flag);
    pw4_release = edition;
    board_is_pw4 = was;
    idle_hook = hook;
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    snprintf(wario_present, sizeof wario_present, "%s/wario-present", argv[1]);
    snprintf(green_led, sizeof green_led, "%s/green-led", argv[1]);
    snprintf(wifi_flag, sizeof wifi_flag, "%s/ssh-wifi", argv[1]);
    snprintf(awake_flag, sizeof awake_flag, "%s/ssh-wifi.awake", argv[1]);
    snprintf(power_state, sizeof power_state, "%s/state", argv[1]);
    snprintf(battery_log, sizeof battery_log, "%s/battery.log", argv[1]);
    snprintf(capacity, sizeof capacity, "%s/capacity", argv[1]);
    put(capacity, "57\n");

    board_is_pw4 = 0; /* no wlan down and up around the suspend */
    W = 1072; H = 1448; PITCH = 1088;
    fb = calloc((size_t)PITCH, H);
    if (!fb || pipe2(press, O_NONBLOCK)) return 2;
    keyfd = press[0];
    char log[512], state[64];

    cover_test();
    put(wario_present, "0\n");
    put(green_led, "1\n");
    double t = sleep_once(log, sizeof log);
    get(power_state, state, sizeof state);
    check(!strcmp(state, "mem\n"), "without the flags it suspends");
    check(t < AWAKE_SECS, "without the flags it suspends at once");
    check(suspend_logged(log), "a suspend logs Suspend and Resume with the battery");
    get(green_led, state, sizeof state);
    check(!strcmp(state, "0\n"), "battery suspend clears the green power LED");
    put(green_led, "1\n");
    board_is_pw4 = 1;
    standby_led_off();
    board_is_pw4 = 0;
    get(green_led, state, sizeof state);
    check(!strcmp(state, "1\n"), "PW4 leaves Wario indicator untouched");
    unlink(wario_present);
    standby_led_off();
    get(green_led, state, sizeof state);
    check(!strcmp(state, "1\n"), "unknown charger presence leaves indicator untouched");
    check(!wario_usb_attached(), "unknown charger presence keeps normal suspend selection");

    put(wifi_flag, "");
    put(awake_flag, "");
    put(wario_present, "0\n");
    put(green_led, "1\n");
    press_power();
    t = sleep_once(log, sizeof log);
    get(power_state, state, sizeof state);
    check(!state[0] && !log[0], "keep on while asleep: the power button wakes it without a suspend");
    check(t < AWAKE_SECS, "the power button wakes it at once");
    get(green_led, state, sizeof state);
    check(!strcmp(state, "0\n"), "battery standby with SSH keep-awake clears the green power LED");
    put(green_led, "1\n");
    put(wario_present, "1\n");

    /* PW3 with USB attached stays on the sleep screen. A power press wakes
     * it, while unplugging lets the ordinary suspend proceed. */
    unlink(wifi_flag);
    unlink(awake_flag);
    check(wario_usb_attached(), "PW3 with USB uses awake standby");
    board_is_pw4 = 1;
    check(!wario_usb_attached(), "PW4 keeps its own suspend path");
    board_is_pw4 = 0;
    press_power();
    sleep_once(log, sizeof log);
    get(power_state, state, sizeof state);
    check(!state[0] && !log[0], "PW3 USB standby wakes without mem suspend");
    pid_t unplug = fork();
    if (unplug == 0) { usleep(100000); put(wario_present, "0\n"); _exit(0); }
    if (unplug < 0) return 2;
    sleep_once(log, sizeof log);
    waitpid(unplug, 0, 0);
    get(power_state, state, sizeof state);
    check(!strcmp(state, "mem\n") && suspend_logged(log), "PW3 USB standby suspends after unplug");
    put(wario_present, "1\n");
    put(green_led, "1\n");
    standby_led_off();
    get(green_led, state, sizeof state);
    check(!strcmp(state, "1\n"), "USB standby preserves the charger indicator");
    put(wario_present, "0\n");
    put(wifi_flag, "");
    put(awake_flag, "");

    t = sleep_once(log, sizeof log);
    get(power_state, state, sizeof state);
    check(t >= AWAKE_SECS && t < AWAKE_SECS + 2, "keep on while asleep stays up for AWAKE_SECS");
    check(!strcmp(state, "mem\n"), "then it suspends anyway");
    check(suspend_logged(log), "and logs that suspend");
    get(green_led, state, sizeof state);
    check(!strcmp(state, "0\n"), "battery standby clears the green power LED");
    unlink(wario_present);

    /* The kernel refuses (a directory can't be opened for writing): the
     * Kindle waits for the button, and the log still has its pair. */
    unlink(awake_flag);
    unlink(power_state);
    if (mkdir(power_state, 0700)) return 2;
    put(battery_log, "");
    press_power();
    sleep_now();
    get(battery_log, log, sizeof log);
    check(suspend_logged(log), "a refused suspend still logs Suspend and Resume");
    rmdir(power_state);

    unlink(capacity);
    sleep_once(log, sizeof log);
    check(!log[0], "no battery reading, no log line");

    sleep_screen(argv[1]);
    idle_sleep(argv[1]);

    free(fb);
    printf("PASS sleep: %u checks; no physical device validation\n", checks);
    return 0;
}
