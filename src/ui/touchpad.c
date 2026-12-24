/* touchpad: the Kindle as a USB touchpad for the computer it is plugged
 * into. Drag on the pad to move the pointer, tap it to click, drag two
 * fingers on it or one in the strip on the right to scroll, and use the
 * two buttons below for left and right clicks. Keys in the header opens
 * a page of macro keys: Esc, Tab, Enter, the arrows, and copy, paste and
 * undo with Cmd on a Mac or Ctrl on a PC. The kernel has no HID gadget
 * driver, so this app speaks HID through FunctionFS: it writes the
 * descriptors to ep0, a child process answers the computer's control
 * requests on ep0, and reports go out on ep1. The usb-hid helper swaps
 * USB networking for this gadget and back. */
#include "ui.h"
#include <endian.h>
#include <linux/usb/ch9.h>
#include <linux/usb/functionfs.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/wait.h>

#define FFS "/dev/ffs-hid"
#define UDC_FILE "/sys/kernel/config/usb_gadget/inkwell-hid/UDC"

/* ---- HID over FunctionFS ---------------------------------------------------- */

/* Report 1 is a mouse (3 buttons, X, Y, wheel); report 2 a keyboard, for
 * the macro keys. */
static const unsigned char report_desc[] = {
    0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x85, 0x01, 0x09, 0x01, 0xa1, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03,
    0x75, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75, 0x05, 0x81, 0x03, 0x05, 0x01,
    0x09, 0x30, 0x09, 0x31, 0x09, 0x38, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08,
    0x95, 0x03, 0x81, 0x06, 0xc0, 0xc0,
    0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x02, 0x05, 0x07, 0x19, 0xe0,
    0x29, 0xe7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x08, 0x81, 0x03, 0x95, 0x06, 0x75, 0x08, 0x15, 0x00,
    0x25, 0x65, 0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xc0,
};

struct hid_class_desc {
    uint8_t bLength, bDescriptorType;
    uint16_t bcdHID;
    uint8_t bCountryCode, bNumDescriptors, bClassType;
    uint16_t wClassLength;
} __attribute__((packed));

struct speed_descs {
    struct usb_interface_descriptor intf;
    struct hid_class_desc hid;
    struct usb_endpoint_descriptor_no_audio ep;
} __attribute__((packed));

static struct speed_descs speed_descs(uint8_t interval) {
    struct speed_descs d = {
        .intf = {.bLength = sizeof d.intf, .bDescriptorType = USB_DT_INTERFACE,
                 .bNumEndpoints = 1, .bInterfaceClass = USB_CLASS_HID, .iInterface = 1},
        .hid = {.bLength = sizeof d.hid, .bDescriptorType = 0x21, .bcdHID = htole16(0x0111),
                .bNumDescriptors = 1, .bClassType = 0x22, .wClassLength = htole16(sizeof report_desc)},
        .ep = {.bLength = sizeof d.ep, .bDescriptorType = USB_DT_ENDPOINT,
               .bEndpointAddress = 1 | USB_DIR_IN, .bmAttributes = USB_ENDPOINT_XFER_INT,
               .wMaxPacketSize = htole16(16), .bInterval = interval},
    };
    return d;
}

static int write_descriptors(int ep0) {
    struct {
        struct usb_functionfs_descs_head_v2 head;
        uint32_t fs_count, hs_count;
        struct speed_descs fs, hs;
    } __attribute__((packed)) descs = {
        .head = {.magic = htole32(FUNCTIONFS_DESCRIPTORS_MAGIC_V2), .length = htole32(sizeof descs),
                 .flags = htole32(FUNCTIONFS_HAS_FS_DESC | FUNCTIONFS_HAS_HS_DESC)},
        .fs_count = htole32(3), .hs_count = htole32(3),
        .fs = speed_descs(10), /* 10 ms */
        .hs = speed_descs(7),  /* 2^(7-1) microframes, 8 ms */
    };
    static const char name[] = "Inkwell Touchpad";
    struct {
        struct usb_functionfs_strings_head head;
        uint16_t lang;
        char str[sizeof name];
    } __attribute__((packed)) strs = {
        .head = {.magic = htole32(FUNCTIONFS_STRINGS_MAGIC), .length = htole32(sizeof strs),
                 .str_count = htole32(1), .lang_count = htole32(1)},
        .lang = htole16(0x0409),
    };
    memcpy(strs.str, name, sizeof name);
    if (write(ep0, &descs, sizeof descs) != sizeof descs) return -1;
    return write(ep0, &strs, sizeof strs) == sizeof strs ? 0 : -1;
}

/* What the computer is doing with the gadget, sent from the ep0 child. */
enum { LINK_NONE, LINK_ON, LINK_ASLEEP };

/* The child: answers control requests on ep0 for as long as the app runs,
 * and tells the app over `out` when the computer enables, drops, suspends,
 * or resumes the gadget. The report descriptor and SET_IDLE are what hosts
 * ask for; anything unknown is stalled. */
static void ep0_loop(int ep0, int out) {
    unsigned char idle = 0, protocol = 1;
    struct usb_functionfs_event ev;
    while (read(ep0, &ev, sizeof ev) == sizeof ev) {
        unsigned char link = 0xff;
        switch (ev.type) {
        case FUNCTIONFS_ENABLE: case FUNCTIONFS_RESUME: link = LINK_ON; break;
        case FUNCTIONFS_DISABLE: case FUNCTIONFS_UNBIND: link = LINK_NONE; break;
        case FUNCTIONFS_SUSPEND: link = LINK_ASLEEP; break;
        case FUNCTIONFS_SETUP: {
            const struct usb_ctrlrequest *r = &ev.u.setup;
            unsigned value = le16toh(r->wValue), len = le16toh(r->wLength);
            if (r->bRequestType == 0x81 && r->bRequest == USB_REQ_GET_DESCRIPTOR && value >> 8 == 0x22)
                write(ep0, report_desc, len < sizeof report_desc ? len : sizeof report_desc);
            else if (r->bRequestType == 0x21 && r->bRequest == 0x0a) { idle = value >> 8; read(ep0, 0, 0); }
            else if (r->bRequestType == 0x21 && r->bRequest == 0x0b) { protocol = value & 1; read(ep0, 0, 0); }
            else if (r->bRequestType == 0xa1 && r->bRequest == 0x02) write(ep0, &idle, 1);
            else if (r->bRequestType == 0xa1 && r->bRequest == 0x03) write(ep0, &protocol, 1);
            else if (r->bRequestType & USB_DIR_IN) read(ep0, 0, 0); /* the wrong direction stalls */
            else write(ep0, 0, 0);
            break;
        }
        }
        if (link != 0xff) write(out, &link, 1);
    }
}

static int ep0 = -1, ep1 = -1, link_fd = -1, link_state = LINK_NONE;
static pid_t ep0_child;

/* Runs usb-hid, which sits beside this program, in /usr/local/bin in the
 * image or in the app's own folder from a catalog, with one argument, and
 * waits for it. */
static int helper(const char *arg) {
    static char path[300];
    if (!path[0]) {
        ssize_t n = readlink("/proc/self/exe", path, sizeof path - 16);
        if (n <= 0) return -1;
        path[n] = 0;
        char *slash = strrchr(path, '/');
        if (!slash) return -1;
        strcpy(slash + 1, "usb-hid");
    }
    pid_t pid = fork();
    if (pid == 0) {
        int null = open("/dev/null", O_RDWR);
        dup2(null, 0); dup2(null, 1); dup2(null, 2);
        for (int fd = 3; fd < 256; fd++) close(fd);
        sigset_t none; /* on_signal blocks them all, and udhcpd would keep that */
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, 0);
        execl(path, "usb-hid", arg, (char *)0);
        _exit(127);
    }
    int st = 0;
    if (pid > 0) waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static int hid_start(void) {
    int p[2];
    if (helper("prepare")) return -1;
    if ((ep0 = open(FFS "/ep0", O_RDWR)) < 0 || write_descriptors(ep0)) return -1;
    if ((ep1 = open(FFS "/ep1", O_WRONLY)) < 0 || pipe(p)) return -1;
    if ((ep0_child = fork()) == 0) {
        signal(SIGTERM, SIG_DFL); /* hid_stop's signal ends it; only the app gives the port back */
        prctl(PR_SET_PDEATHSIG, SIGTERM);
        close(p[0]);
        ep0_loop(ep0, p[1]);
        _exit(0);
    }
    close(p[1]);
    link_fd = p[0];
    fcntl(link_fd, F_SETFL, O_NONBLOCK);
    return helper("bind");
}

/* Gives the port back to USB networking. The gadget comes off the port
 * first, so the endpoints can close and FunctionFS unmount. */
static void hid_stop(void) {
    int fd = open(UDC_FILE, O_WRONLY);
    if (fd >= 0) { write(fd, "\n", 1); close(fd); }
    if (ep0_child > 0) { kill(ep0_child, SIGTERM); waitpid(ep0_child, 0, 0); ep0_child = 0; }
    if (ep1 >= 0) close(ep1);
    if (ep0 >= 0) close(ep0);
    ep0 = ep1 = -1;
    helper("stop");
}

/* 1 when the link state changed. */
static int link_poll(void) {
    unsigned char b;
    int old = link_state;
    while (link_fd >= 0 && read(link_fd, &b, 1) == 1) link_state = b;
    return link_state != old;
}

/* A write to ep1 waits for the computer to read the report, so reports go
 * out only while it has the gadget enabled. */
static void report(const unsigned char *r, int n) {
    link_poll();
    if (link_state == LINK_ON && ep1 >= 0) write(ep1, r, n);
}

static int buttons;
static void mouse(int dx, int dy, int wheel) {
    /* A report carries at most 127 in each direction. */
    while (dx || dy || wheel) {
        int x = dx > 127 ? 127 : dx < -127 ? -127 : dx, y = dy > 127 ? 127 : dy < -127 ? -127 : dy;
        int w = wheel > 127 ? 127 : wheel < -127 ? -127 : wheel;
        unsigned char r[5] = {1, (unsigned char)buttons, (unsigned char)x, (unsigned char)y, (unsigned char)w};
        report(r, sizeof r);
        dx -= x; dy -= y; wheel -= w;
    }
}
static void set_buttons(int b) {
    buttons = b;
    unsigned char r[5] = {1, (unsigned char)b, 0, 0, 0};
    report(r, sizeof r);
}
static void click(int b) { set_buttons(b); set_buttons(0); }

/* ---- macro keys ------------------------------------------------------------- */

/* HID keyboard usages and modifier bits. */
enum { HK_A = 0x04, HK_C = 0x06, HK_V = 0x19, HK_X = 0x1b, HK_Y = 0x1c, HK_Z = 0x1d, HK_ENTER = 0x28, HK_ESC = 0x29,
       HK_BKSP = 0x2a, HK_TAB = 0x2b, HK_SPACE = 0x2c, HK_RIGHT = 0x4f, HK_LEFT = 0x50, HK_DOWN = 0x51, HK_UP = 0x52 };
enum { M_CTRL = 0x01, M_SHIFT = 0x02, M_GUI = 0x08, M_SHORTCUT = 0x100 /* Cmd on a Mac, Ctrl on a PC */ };

typedef struct { const char *label; int mod, key, mac_mod, mac_key; } macro;

/* The mac_ fields, when set, replace mod and key on a Mac. */
static const macro macros[] = {
    {"Esc", 0, HK_ESC}, {"Tab", 0, HK_TAB}, {"Up", 0, HK_UP}, {"Enter", 0, HK_ENTER},
    {"Copy", M_SHORTCUT, HK_C}, {"Left", 0, HK_LEFT}, {"Down", 0, HK_DOWN}, {"Right", 0, HK_RIGHT},
    {"Cut", M_SHORTCUT, HK_X}, {"Paste", M_SHORTCUT, HK_V}, {"Undo", M_SHORTCUT, HK_Z}, {"Redo", M_CTRL, HK_Y, M_GUI | M_SHIFT, HK_Z},
    {"Space", 0, HK_SPACE}, {"Delete", 0, HK_BKSP}, {"Select all", M_SHORTCUT, HK_A}, {0}, /* the last key picks Mac or PC */
};
#define NMACROS (int)(sizeof macros / sizeof *macros)
#define MACRO_COLS 4

#define OS_FILE "/mnt/us/linux/touchpad-mac"
static int mac;

static void key_report(int mod, int key) {
    unsigned char r[9] = {2, (unsigned char)mod, 0, (unsigned char)key};
    report(r, sizeof r);
}

/* The key goes down when the finger lands and up when it lifts, so the
 * computer repeats a held arrow. */
static void macro_down(const macro *m) {
    int mod = mac && m->mac_key ? m->mac_mod : m->mod, key = mac && m->mac_key ? m->mac_key : m->key;
    if (mod & M_SHORTCUT) mod = (mod & 0xff) | (mac ? M_GUI : M_CTRL);
    key_report(mod, key);
}

/* ---- page ------------------------------------------------------------------- */

#define STATUS_Y 172
#define PAD_Y 250
#define BUTTON_H 150
#define STRIP_W 150
#define GAP 24

enum { PAGE_PAD, PAGE_KEYS };
static int page;
static rect pad, strip, left_btn, right_btn, switch_btn, macro_r[NMACROS];

static void layout(void) {
    int buttons_y = H - BUTTON_H - 40, area_h = buttons_y - PAD_Y - GAP, half = (W - 2 * MARGIN - GAP) / 2;
    pad = (rect){MARGIN, PAD_Y, W - 2 * MARGIN - STRIP_W - GAP, area_h};
    strip = (rect){W - MARGIN - STRIP_W, PAD_Y, STRIP_W, area_h};
    left_btn = (rect){MARGIN, buttons_y, half, BUTTON_H};
    right_btn = (rect){MARGIN + half + GAP, buttons_y, half, BUTTON_H};
    switch_btn = (rect){W - MARGIN - 200, 38, 200, 90};
    int rows = (NMACROS + MACRO_COLS - 1) / MACRO_COLS;
    int kw = (W - 2 * MARGIN - (MACRO_COLS - 1) * GAP) / MACRO_COLS, kh = (H - 40 - PAD_Y - (rows - 1) * GAP) / rows;
    for (int i = 0; i < NMACROS; i++)
        macro_r[i] = (rect){MARGIN + (i % MACRO_COLS) * (kw + GAP), PAD_Y + (i / MACRO_COLS) * (kh + GAP), kw, kh};
}

static const char *status_text(void) {
    if (link_state == LINK_ASLEEP) return "The computer is asleep.";
    if (link_state != LINK_ON) return "Plug the USB cable into a computer.";
    return page == PAGE_KEYS ? "Connected. Tap a key to send it." : "Connected. Drag to move, two fingers to scroll.";
}

static void draw_status(void) {
    fill(0, STATUS_Y - 6, W, PAD_Y - STATUS_Y - 6, WHITE);
    text(&f_ui, 36, MARGIN, STATUS_Y, status_text(), link_state == LINK_ON ? BLACK : 0x50);
}

static void draw_area(rect r, const char *label) {
    rrect_fill(r.x, r.y, r.w, r.h, 28, 0xF0);
    rrect_line(r.x + 1.5f, r.y + 1.5f, r.w - 3, r.h - 3, 26.5f, 3, BLACK);
    text_center(&f_ui, 34, r.x + r.w / 2, r.y + r.h / 2 - 17, label, 0x70);
}

static void draw_macro(int i) {
    rect r = macro_r[i];
    const char *label = macros[i].label ? macros[i].label : mac ? "Mac" : "PC";
    int os_key = !macros[i].label;
    fill(r.x, r.y, r.w, r.h + 6, WHITE);
    rrect_fill(r.x, r.y + 5, r.w, r.h, 20, 0xA8);
    rrect_fill(r.x, r.y, r.w, r.h, 20, os_key ? 0xC8 : WHITE);
    rrect_line(r.x + 1.5f, r.y + 1.5f, r.w - 3, r.h - 3, 18.5f, 3, BLACK);
    char fit[32];
    text_fit(&f_ui_bold, 36, label, r.w - 24, fit, sizeof fit);
    text_center(&f_ui_bold, 36, r.x + r.w / 2, r.y + r.h / 2 - 22, fit, BLACK);
    if (os_key) text_center(&f_ui, 26, r.x + r.w / 2, r.y + r.h / 2 + 22, "shortcuts", 0x50);
}

static void draw_page(void) {
    layout();
    header("Touchpad");
    pill(switch_btn, page == PAGE_KEYS ? "Pad" : "Keys", 0);
    draw_status();
    if (page == PAGE_KEYS) {
        for (int i = 0; i < NMACROS; i++) draw_macro(i);
    } else {
        draw_area(pad, "Touchpad");
        draw_area(strip, "Scroll");
        pill(left_btn, "Left click", 0);
        pill(right_btn, "Right click", 0);
    }
    flip();
}

static void message_page(const char *msg) {
    header("Touchpad");
    char fit[160];
    text_fit(&f_ui, 36, msg, W - 2 * MARGIN, fit, sizeof fit);
    text(&f_ui, 36, MARGIN, STATUS_Y + 40, fit, BLACK);
    flip();
}

/* ---- fingers on the pad ---------------------------------------------------- */

/* eink.h follows one finger, so the pad reads the touch panel a second
 * time (every reader of an event node gets every event) and follows each
 * finger in its multitouch slot. One finger moves the pointer and two
 * scroll. */
#define SLOTS 10
static int mt_fd = -1, mt_slot, mt_id[SLOTS], mt_x[SLOTS], mt_y[SLOTS];

static void mt_open(void) {
    char link[32], path[64];
    snprintf(link, sizeof link, "/proc/self/fd/%d", touchfd);
    ssize_t n = touchfd >= 0 ? readlink(link, path, sizeof path - 1) : -1;
    if (n <= 0) return;
    path[n] = 0;
    mt_fd = open(path, O_RDONLY | O_NONBLOCK);
    for (int i = 0; i < SLOTS; i++) mt_id[i] = -1;
}

/* Reads what the panel sent since the last call; returns the fingers down. */
static int mt_read(void) {
    struct input_event ev[64];
    long n;
    while (mt_fd >= 0 && (n = read(mt_fd, ev, sizeof ev)) > 0)
        for (int i = 0; i < n / (long)sizeof *ev; i++) {
            /* The kernel dropped events: forget the fingers rather than
             * keep one down that already lifted. */
            if (ev[i].type == EV_SYN && ev[i].code == SYN_DROPPED)
                for (int s = 0; s < SLOTS; s++) mt_id[s] = -1;
            if (ev[i].type != EV_ABS) continue;
            int v = ev[i].value;
            if (ev[i].code == ABS_MT_SLOT) mt_slot = v >= 0 && v < SLOTS ? v : 0;
            else if (ev[i].code == ABS_MT_TRACKING_ID) mt_id[mt_slot] = v;
            else if (ev[i].code == ABS_MT_POSITION_X) mt_x[mt_slot] = (v - tx0) * (panel_w() - 1) / (tx1 - tx0 ? tx1 - tx0 : 1);
            else if (ev[i].code == ABS_MT_POSITION_Y) mt_y[mt_slot] = (v - ty0) * (panel_h() - 1) / (ty1 - ty0 ? ty1 - ty0 : 1);
        }
    int down = 0;
    for (int i = 0; i < SLOTS; i++) down += mt_id[i] >= 0;
    return down;
}

/* A touch on the pad, from the first finger down to the last one up. */
static struct { int active, fingers, two, travelled, slot, x, y, scroll_rest; } touch;

static void pad_begin(void) {
    mt_read();
    touch.active = 1;
    touch.fingers = touch.two = touch.travelled = touch.scroll_rest = 0;
    touch.slot = -1;
}

/* Called on every pass of the main loop, so the second reader never fills
 * up, even while no touch is on the pad. */
static void pad_follow(void) {
    int n = mt_read();
    if (!touch.active) return;
    if (n == 0) { touch.active = 0; return; }
    if (n >= 2) {
        /* Scroll by the fingers' average height, one notch for every 40
         * points, the same way as the strip. */
        int y = 0;
        for (int i = 0; i < SLOTS; i++) if (mt_id[i] >= 0) y += mt_y[i];
        y /= n;
        if (n == touch.fingers && touch.two) {
            touch.scroll_rest += y - touch.y;
            int notches = touch.scroll_rest / 40;
            touch.scroll_rest -= notches * 40;
            if (notches) mouse(0, 0, -notches);
        } else {
            touch.scroll_rest = 0;
        }
        touch.two = 1;
        touch.y = y;
    } else if (!touch.two) {
        /* One finger moves the pointer. After a scroll, the finger that is
         * left does nothing until it lifts too. */
        int s = 0;
        while (s < SLOTS - 1 && mt_id[s] < 0) s++;
        if (s == touch.slot) {
            int dx = mt_x[s] - touch.x, dy = mt_y[s] - touch.y;
            touch.travelled += abs(dx) + abs(dy);
            mouse(dx * 3 / 2, dy * 3 / 2, 0);
        }
        touch.slot = s;
        touch.x = mt_x[s];
        touch.y = mt_y[s];
    }
    touch.fingers = n;
}

/* Killed, as at shutdown: atexit does not run then. Every call in
 * hid_stop is safe in a signal handler. */
static void on_signal(int sig) {
    (void)sig;
    hid_stop();
    _exit(0);
}

/* No touch for a long time: give the port back and go home, which sleeps. */
static void idle_exit(void) { exit(0); }

int main(void) {
    if (fb_open() || fonts_load()) return 1;
    input_open();
    message_page("Taking over the USB port...");
    atexit(hid_stop);
    struct sigaction sa = {.sa_handler = on_signal};
    sigfillset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, 0);
    sigaction(SIGINT, &sa, 0);
    sigaction(SIGHUP, &sa, 0);
    if (hid_start()) {
        hid_stop();
        message_page("The USB port could not become a touchpad.");
        for (;;) {
            event e = input_wait(-1);
            if (e.type == EV_POWER || (e.type == EV_TAP && hit(back_btn, e.x, e.y))) return 0;
        }
    }
    idle_hook = idle_exit;
    want_moves = coalesce_moves = 1;
    mac = access(OS_FILE, F_OK) == 0;
    link_poll();
    draw_page();

    mt_open();

    /* Where the finger in the strip was at the last report. held is the
     * macro key down. The pad follows its fingers in pad_follow. */
    int ly = 0, in_pad = 0, in_strip = 0, scroll_rest = 0, held = -1;
    for (;;) {
        event e = input_wait(500);
        pad_follow();
        if (link_poll()) { draw_status(); refresh(0, STATUS_Y - 6, W, PAD_Y - STATUS_Y - 6, WF_GC16, 0, 0); }
        if (e.type == EV_NONE) continue;
        if (e.type == EV_POWER) return 0;
        if (e.type == EV_DOWN) {
            ly = e.y; scroll_rest = 0;
            in_pad = page == PAGE_PAD && hit(pad, e.x, e.y);
            in_strip = page == PAGE_PAD && hit(strip, e.x, e.y);
            if (in_pad) pad_begin();
            if (hit(back_btn, e.x, e.y)) press_on(back_btn);
            else if (hit(switch_btn, e.x, e.y)) press_on(switch_btn);
            else if (page == PAGE_PAD && hit(left_btn, e.x, e.y)) press_on(left_btn);
            else if (page == PAGE_PAD && hit(right_btn, e.x, e.y)) press_on(right_btn);
            else if (page == PAGE_KEYS)
                for (int i = 0; i < NMACROS; i++)
                    if (hit(macro_r[i], e.x, e.y)) {
                        press_on(macro_r[i]);
                        if (macros[i].label) { macro_down(&macros[i]); held = i; }
                        break;
                    }
            continue;
        }
        if (e.type == EV_MOVE) {
            if (in_strip) {
                /* One wheel notch for every 40 points, finger up scrolls up. */
                scroll_rest += e.y - ly;
                int notches = scroll_rest / 40;
                scroll_rest -= notches * 40;
                if (notches) mouse(0, 0, -notches);
            }
            ly = e.y;
            continue;
        }
        if (e.type != EV_TAP) continue;
        if (held >= 0) { key_report(0, 0); held = -1; press_off(); continue; }
        /* eink.h reports the tap when the first finger lifts, so a scroll
         * ends without a click. */
        if (in_pad) { if (!touch.two && touch.travelled < 20) click(1); continue; }
        if (in_strip) continue;
        if (hit(back_btn, e.x, e.y)) { press_forget(); return 0; }
        if (hit(switch_btn, e.x, e.y)) {
            press_forget();
            page = page == PAGE_KEYS ? PAGE_PAD : PAGE_KEYS;
            draw_page();
            continue;
        }
        if (page == PAGE_PAD && hit(left_btn, e.x, e.y)) { press_off(); click(1); continue; }
        if (page == PAGE_PAD && hit(right_btn, e.x, e.y)) { press_off(); click(2); continue; }
        if (page == PAGE_KEYS && hit(macro_r[NMACROS - 1], e.x, e.y)) {
            press_forget();
            mac = !mac;
            if (mac) { FILE *f = fopen(OS_FILE, "w"); if (f) fclose(f); }
            else unlink(OS_FILE);
            sync();
            draw_macro(NMACROS - 1);
            rect r = macro_r[NMACROS - 1];
            refresh(r.x, r.y, r.w, r.h + 6, WF_GC16, 0, 0);
            continue;
        }
        press_off();
    }
}
