/* board.h: what differs between the Kindles Inkwell runs on. The Paperwhite 3
 * (i.MX6SL, kernel 3.0, MAX77696 PMIC) and the Paperwhite 4 (i.MX6SLL "rex",
 * kernel 4.1, BD71827 PMIC) have the same 1072x1448 panel, but not the same
 * EPDC update ioctl, waveform numbers, frontlight or battery driver.
 * Included by eink.h. */
#ifndef BOARD_H
#define BOARD_H
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

/* The PW3 kernel has no device tree. The PW4 says "amzn,imx6sll-rex". */
static int board_is_pw4 = -1;
static int board_pw4(void) {
    if (board_is_pw4 >= 0) return board_is_pw4;
    board_is_pw4 = 0;
    FILE *f = fopen("/proc/device-tree/compatible", "r");
    if (f) {
        char b[256];
        size_t n = fread(b, 1, sizeof b - 1, f);
        fclose(f);
        for (size_t i = 0; i < n; i++) if (!b[i]) b[i] = ' '; /* the list is NUL-separated */
        b[n] = 0;
        board_is_pw4 = strstr(b, "imx6sll") != 0;
    }
    return board_is_pw4;
}
/* The PW4 edition enables features validated on that board. The marker belongs
 * to the image, so selecting a release never changes user configuration. */
static int pw4_release = -1;
static int pw4_edition(void) {
    if (!board_pw4()) return 0;
    if (pw4_release < 0) pw4_release = access("/etc/own/pw4-release", F_OK) == 0;
    return pw4_release;
}
static int advanced_display(void) { return pw4_edition(); }
#ifndef POWER_SAVE_FLAG
#define POWER_SAVE_FLAG "/mnt/us/linux/power-save"
#endif
static int power_save(void) { return pw4_edition() && access(POWER_SAVE_FLAG, F_OK) == 0; }

static const char *board_name(void) { return board_pw4() ? "Kindle Paperwhite 4" : "Kindle Paperwhite 3"; }
static const char *board_cpu(void) { return board_pw4() ? "i.MX6 SoloLite Lite" : "i.MX6 SoloLite"; }

/* The first directory that exists, so one image works on both. */
static const char *board_dir(const char *const *dirs) {
    for (int i = 0; dirs[i]; i++) if (access(dirs[i], F_OK) == 0) return dirs[i];
    return dirs[0];
}
static const char *light_dir(void) {
    static const char *const d[] = {"/sys/class/backlight/max77696-bl/", "/sys/class/backlight/bl/", 0};
    return board_dir(d);
}
static const char *battery_dir(void) {
    static const char *const d[] = {"/sys/class/power_supply/max77696-battery/", "/sys/class/power_supply/bd71827_bat/", 0};
    return board_dir(d);
}

/* dir + name, in one of a few rotating buffers, so several can be used in
 * one expression. */
static const char *board_path(const char *dir, const char *name) {
    static char buf[4][96];
    static int k;
    char *p = buf[k++ & 3];
    snprintf(p, sizeof buf[0], "%s%s", dir, name);
    return p;
}
#define LIGHT_FILE(name) board_path(light_dir(), name)
#define BATTERY_FILE(name) board_path(battery_dir(), name)

static void board_read(const char *path, char *out, int n) {
    FILE *f = fopen(path, "r");
    out[0] = 0;
    if (f) { if (fgets(out, n, f)) out[strcspn(out, "\n")] = 0; fclose(f); }
}

/* "Charging", "Full" or "Discharging". The BD71827 has no status file, only
 * a charging flag and whether the charger is plugged in. */
static void battery_status(char *out, int n) {
    board_read(BATTERY_FILE("status"), out, n);
    if (out[0]) return;
    char chg[8], ac[8], cap[8];
    board_read(BATTERY_FILE("charging"), chg, sizeof chg);
    board_read("/sys/class/power_supply/bd71827_ac/online", ac, sizeof ac);
    board_read(BATTERY_FILE("capacity"), cap, sizeof cap);
    if (chg[0] == '1') snprintf(out, n, "Charging");
    else if (ac[0] == '1' && cap[0] && strcmp(cap, "100") == 0) snprintf(out, n, "Full");
    else snprintf(out, n, "Discharging");
}

/* 1 while the cable powers the Kindle, even once the battery is full. */
#ifndef CHARGER_ONLINE
#define CHARGER_ONLINE "/sys/class/power_supply/bd71827_ac/online"
#endif
static int on_charger(void) {
    char s[24];
    board_read(CHARGER_ONLINE, s, sizeof s);
    if (s[0]) return s[0] == '1';
    battery_status(s, sizeof s);
    return !strcmp(s, "Charging") || !strcmp(s, "Full");
}

/* Wario (PW2/PW3) power-button feedback turns the green MAX77696 LED on,
 * then schedules delayed work to turn it off. The stock driver's suspend
 * callback cancels that work. Clear it synchronously before standby on
 * battery, preserving the charger's own LED control whenever connected or
 * its presence is unknown. Other boards and absent attributes are no-ops. */
#ifndef WARIO_CHARGER_PRESENT
#define WARIO_CHARGER_PRESENT "/sys/class/power_supply/max77696-charger/present"
#endif
#ifndef WARIO_GREEN_LED_CTRL
#define WARIO_GREEN_LED_CTRL "/sys/class/leds/max77696-leds.0/device/ctrl"
#endif
/* The PW3's Hall IRQ can stop delivering events after a USB-attached mem
 * suspend. Only an explicit charger-presence reading selects awake standby;
 * PW4 has a separate power path. */
static int wario_usb_attached(void) {
    if (board_pw4()) return 0;
    char present[16];
    board_read(WARIO_CHARGER_PRESENT, present, sizeof present);
    return !strcmp(present, "1");
}
static void standby_led_off(void) {
    if (board_pw4()) return;
    char present[16];
    board_read(WARIO_CHARGER_PRESENT, present, sizeof present);
    if (strcmp(present, "0")) return;
    int fd = open(WARIO_GREEN_LED_CTRL, O_WRONLY);
    if (fd < 0) return;
    (void)write(fd, "0\n", 2);
    close(fd);
}

static void battery_cycles(char *out, int n) {
    board_read(BATTERY_FILE("cycle_count"), out, n);
    if (!out[0]) board_read(BATTERY_FILE("battery_cycle"), out, n);
}

#endif
