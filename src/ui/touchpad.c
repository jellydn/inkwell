/* touchpad: the Kindle as a USB touchpad for the computer it is plugged
 * into. Drag on the pad to move the pointer, tap it to click, drag two
 * fingers on it or one in the strip on the right to scroll, and use the
 * two buttons below for left and right clicks. Keys in the header opens
 * a page of macro keys: Esc, Tab, Enter, the arrows, and copy, paste and
 * undo with Cmd on a Mac or Ctrl on a PC. The kernel has no HID gadget
 * driver, so this app speaks HID through FunctionFS: it writes the
 * descriptors to ep0, a child process answers the computer's control
 * requests on ep0, and reports go out on ep1. The usb-hid helper swaps
 * USB networking for this gadget and back. Over Wi-Fi instead, the app is a
 * Barrier/Deskflow server and the computer runs one of their clients; Type
 * then adds a full on-screen keyboard (it works over USB too). */
#include "ui.h"
#include <arpa/inet.h>
#include <endian.h>
#include <net/if.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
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

/* Runs a program and waits for it. */
static int run(char *const argv[]) {
    pid_t pid = fork();
    if (pid == 0) {
        int null = open("/dev/null", O_RDWR);
        dup2(null, 0); dup2(null, 1); dup2(null, 2);
        for (int fd = 3; fd < 256; fd++) close(fd);
        sigset_t none; /* on_signal blocks them all, and udhcpd would keep that */
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, 0);
        execv(argv[0], argv);
        _exit(127);
    }
    int st = 0;
    if (pid > 0) waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* Runs usb-hid, which sits beside this program, in /usr/local/bin in the
 * image or in the app's own folder from a catalog, with one argument. */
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
    return run((char *[]){path, (char *)arg, 0});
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

/* ---- HID over Wi-Fi ---------------------------------------------------------- */

/* Over Wi-Fi the Kindle is a Barrier/Deskflow server, the side that owns the
 * keyboard and mouse, and the computer runs the normal Deskflow, Input Leap
 * or Barrier client, which turns what it receives into real input. Messages
 * are length-prefixed, with big-endian integers. The app still builds HID
 * reports as for USB, and wifi_report() turns each one into messages, so
 * every page works the same way in both modes. No TLS yet: the client must
 * have TLS turned off. */
#define WIFI_PORT 24800
static int wifi, wifi_listen = -1, wifi_peer = -1;
static char wifi_name[64], wifi_rx[512];
static int wifi_rx_n;
static long wifi_alive_ms;
/* What the computer was last told is down, so each report sends changes. */
static int sent_buttons, sent_mod, sent_key;

static void put16(unsigned char **p, int v) { *(*p)++ = v >> 8; *(*p)++ = v; }
static void put32(unsigned char **p, unsigned v) { put16(p, v >> 16); put16(p, v & 0xffff); }

/* Sends one message: a 4-byte code such as "DMRM" and then its fields. */
static void wifi_send(const char *code, const unsigned char *body, int n) {
    unsigned char m[64], *p = m;
    if (wifi_peer < 0) return;
    put32(&p, 4 + n);
    memcpy(p, code, 4);
    memcpy(p + 4, body, n);
    send(wifi_peer, m, 8 + n, MSG_NOSIGNAL);
}

static void wifi_drop(void) {
    if (wifi_peer >= 0) close(wifi_peer);
    wifi_peer = -1;
    wifi_rx_n = 0;
    sent_buttons = sent_mod = sent_key = 0;
    link_state = LINK_NONE;
}

/* The stock firewall drops new connections on Wi-Fi except to the SSH
 * ports, so the port is opened only while the app runs. iptables lives in
 * the stock root. */
static void wifi_firewall(const char *op) {
    run((char *[]){"/usr/sbin/chroot", "/proc/1/root", "iptables", (char *)op, "INPUT", "-p", "tcp", "--dport", "24800", "-j", "ACCEPT", 0});
}
static void wifi_stop(void) { wifi_firewall("-D"); }

static int wifi_start(void) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(WIFI_PORT)};
    int one = 1;
    wifi_firewall("-I");
    atexit(wifi_stop);
    wifi_listen = socket(AF_INET, SOCK_STREAM, 0);
    if (wifi_listen < 0) return -1;
    setsockopt(wifi_listen, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(wifi_listen, (struct sockaddr *)&a, sizeof a) || listen(wifi_listen, 1)) return -1;
    fcntl(wifi_listen, F_SETFL, O_NONBLOCK);
    return 0;
}

/* One message from the client: its hello, its screen, or a keep-alive. */
static void wifi_message(const unsigned char *m, int n) {
    if (n >= 11 && !memcmp(m, "Barrier", 7)) {
        /* "Barrier", version, then its name as a length and the bytes. */
        int len = n >= 15 ? (m[11] << 24 | m[12] << 16 | m[13] << 8 | m[14]) : 0;
        if (len < 0 || len > n - 15) len = n - 15 > 0 ? n - 15 : 0;
        snprintf(wifi_name, sizeof wifi_name, "%.*s", len, m + 15);
        wifi_send("QINF", 0, 0);
    } else if (n >= 18 && !memcmp(m, "DINF", 4)) {
        /* Its screen: x, y, width, height, warp, then where the pointer is.
         * The client finishes its handshake on the options message (none
         * here), then the pointer enters its screen where it already is. */
        unsigned char b[10], *p = b, none[4] = {0};
        wifi_send("CIAK", 0, 0);
        wifi_send("CROP", 0, 0);
        wifi_send("DSOP", none, 4);
        memcpy(b, m + 14, 4);
        p += 4;
        put32(&p, 1);
        put16(&p, 0);
        wifi_send("CINN", b, sizeof b);
        link_state = LINK_ON;
    }
}

/* Accepts a client, reads what it sends, and keeps the link alive. Called
 * at least twice a second from the main loop. */
static void wifi_poll(void) {
    int fd = accept(wifi_listen, 0, 0);
    if (fd >= 0) {
        if (wifi_peer >= 0) close(fd); /* one computer at a time */
        else {
            int one = 1;
            unsigned char hello[4], *p = hello;
            wifi_peer = fd;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            put16(&p, 1);
            put16(&p, 6);
            /* The hello has no code of its own: it starts with "Barrier". */
            unsigned char m[15], *q = m;
            put32(&q, 11);
            memcpy(q, "Barrier", 7);
            memcpy(q + 7, hello, 4);
            send(fd, m, sizeof m, MSG_NOSIGNAL);
            wifi_alive_ms = mono_ms();
        }
    }
    if (wifi_peer < 0) return;
    ssize_t got;
    while ((got = recv(wifi_peer, wifi_rx + wifi_rx_n, sizeof wifi_rx - wifi_rx_n, MSG_DONTWAIT)) > 0) {
        wifi_rx_n += got;
        for (;;) {
            unsigned char *b = (unsigned char *)wifi_rx;
            int len = wifi_rx_n >= 4 ? (b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]) : -1;
            if (len < 0 || wifi_rx_n < 4 + len) break;
            wifi_message(b + 4, len);
            wifi_rx_n -= 4 + len;
            memmove(wifi_rx, wifi_rx + 4 + len, wifi_rx_n);
        }
        if (wifi_rx_n == (int)sizeof wifi_rx) wifi_rx_n = 0; /* a message too big for us */
    }
    if (got == 0 || (got < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) { wifi_drop(); return; }
    /* The client drops the link after three missed keep-alives, 3 s apart. */
    if (mono_ms() - wifi_alive_ms >= 3000) { wifi_send("CALV", 0, 0); wifi_alive_ms = mono_ms(); }
}

/* US layout: the character each HID key usage types, without and with
 * Shift; 0 for keys that type none. The on-screen keyboard uses the same
 * tables the other way round. */
static const char hid_plain[] = "\0\0\0\0abcdefghijklmnopqrstuvwxyz1234567890\0\0\0\0 -=[]\\\0;'`,./";
static const char hid_shift[] = "\0\0\0\0ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\0\0\0\0 _+{}|\0:\"~<>?";

/* Barrier's key id for a HID usage: the character it types, or one of the
 * 0xEFxx ids for keys that type none. */
static int key_id(int usage, int shift) {
    if (usage > 0 && usage < (int)sizeof hid_plain - 1 && hid_plain[usage]) return (unsigned char)(shift ? hid_shift : hid_plain)[usage];
    switch (usage) {
    case 0x28: return 0xEF0D; case 0x29: return 0xEF1B; case 0x2a: return 0xEF08; case 0x2b: return 0xEF09;
    case 0x4c: return 0xEFFF; case 0x4f: return 0xEF53; case 0x50: return 0xEF51; case 0x51: return 0xEF54; case 0x52: return 0xEF52;
    }
    return 0;
}

/* HID modifier bits (Ctrl, Shift, Alt, GUI) as Barrier's mask bits and the
 * key ids of the left-hand modifier keys. GUI is Super, Cmd on a Mac. */
static const int mod_mask[4] = {0x0002, 0x0001, 0x0004, 0x0010}, mod_key[4] = {0xEFE3, 0xEFE1, 0xEFE9, 0xEFEB};


static int barrier_mask(int mod) {
    int m = 0;
    for (int i = 0; i < 4; i++) if (mod & 1 << i) m |= mod_mask[i];
    return m;
}

static void wifi_key(const char *code, int id, int mod, int button) {
    unsigned char b[6], *p = b;
    put16(&p, id);
    put16(&p, barrier_mask(mod));
    put16(&p, button);
    wifi_send(code, b, sizeof b);
}

static void wifi_report(const unsigned char *r) {
    unsigned char b[4], *p;
    if (r[0] == 1) {
        int dx = (signed char)r[2], dy = (signed char)r[3], wheel = (signed char)r[4];
        if (dx || dy) { p = b; put16(&p, dx); put16(&p, dy); wifi_send("DMRM", b, 4); }
        /* HID buttons are left 1, right 2, middle 4; Barrier's 1, 3, 2. */
        static const int bit[3] = {1, 2, 4}, id[3] = {1, 3, 2};
        for (int i = 0; i < 3; i++)
            if ((r[1] ^ sent_buttons) & bit[i]) { b[0] = id[i]; wifi_send(r[1] & bit[i] ? "DMDN" : "DMUP", b, 1); }
        sent_buttons = r[1];
        if (wheel) { p = b; put16(&p, 0); put16(&p, wheel * 120); wifi_send("DMWM", b, 4); }
        return;
    }
    /* Keyboard: the key comes up before its modifiers and goes down after
     * them, as a real keyboard does. */
    int mod = r[1] & 0x0f, key = r[3];
    if (sent_key && sent_key != key) wifi_key("DKUP", key_id(sent_key, sent_mod & 2), sent_mod, sent_key);
    for (int i = 0; i < 4; i++) {
        int was = sent_mod & 1 << i, now = mod & 1 << i;
        if (was == now) continue;
        int m = now ? sent_mod | 1 << i : sent_mod & ~(1 << i);
        wifi_key(now ? "DKDN" : "DKUP", mod_key[i], now ? m : sent_mod, 0xE0 + i);
        sent_mod = m;
    }
    if (key && key != sent_key) wifi_key("DKDN", key_id(key, mod & 2), mod, key);
    sent_key = key;
}

/* 1 when the link state changed. */
static int link_poll(void) {
    unsigned char b;
    int old = link_state;
    if (wifi) wifi_poll();
    while (link_fd >= 0 && read(link_fd, &b, 1) == 1) link_state = b;
    return link_state != old;
}

/* A write to ep1 waits for the computer to read the report, so reports go
 * out only while it has the gadget enabled. */
static void report(const unsigned char *r, int n) {
    link_poll();
    if (link_state != LINK_ON) return;
    if (wifi) wifi_report(r);
    else if (ep1 >= 0) write(ep1, r, n);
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

enum { PAGE_PAD, PAGE_KEYS, PAGE_TYPE, PAGES };
static const char *const page_name[PAGES] = {"Pad", "Keys", "Type"};
static int page;
static rect pad, strip, left_btn, right_btn, switch_btn, macro_r[NMACROS];
static char wifi_ip[32], typed[128];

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
    static char s[160];
    if (link_state == LINK_ASLEEP) return "The computer is asleep.";
    if (link_state != LINK_ON && wifi) {
        snprintf(s, sizeof s, "In Deskflow, connect to %s (TLS off).", wifi_ip);
        return s;
    }
    if (link_state != LINK_ON) return "Plug the USB cable into a computer.";
    const char *what = page == PAGE_KEYS ? "Tap a key to send it." : page == PAGE_TYPE ? "Type to the computer." : "Drag to move, two fingers to scroll.";
    if (wifi) snprintf(s, sizeof s, "%s: %s", wifi_name[0] ? wifi_name : "Connected", what);
    else snprintf(s, sizeof s, "Connected. %s", what);
    return s;
}

static void draw_status(void) {
    char fit[160];
    fill(0, STATUS_Y - 6, W, PAD_Y - STATUS_Y - 6, WHITE);
    text_fit(&f_ui, 36, status_text(), W - 2 * MARGIN, fit, sizeof fit);
    text(&f_ui, 36, MARGIN, STATUS_Y, fit, link_state == LINK_ON ? BLACK : 0x50);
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
    pill(switch_btn, page_name[(page + 1) % PAGES], 0);
    draw_status();
    if (page == PAGE_KEYS) {
        for (int i = 0; i < NMACROS; i++) draw_macro(i);
    } else if (page == PAGE_TYPE) {
        field_draw(typed, 0, 0);
        kb_draw();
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
 * hid_stop and wifi_stop (fork, exec, wait) is safe in a signal handler. */
static void on_signal(int sig) {
    (void)sig;
    if (wifi) wifi_stop();
    else hid_stop();
    _exit(0);
}

/* ---- typing --------------------------------------------------------------- */

/* Sends a character from the on-screen keyboard as the key that types it on
 * a US layout, with Shift when it needs one. */
static void type_char(int c) {
    for (int u = 4; u < (int)sizeof hid_plain - 1; u++) {
        if (hid_plain[u] == c) { key_report(0, u); key_report(0, 0); return; }
        if (hid_shift[u] == c) { key_report(M_SHIFT, u); key_report(0, 0); return; }
    }
}

/* Echoes what was typed in the field above the keyboard, as text_entry does. */
static void typed_add(int code) {
    int n = strlen(typed);
    if (code == K_ENTER) typed[0] = 0;
    else if (code == K_BACK) { if (n) typed[n - 1] = 0; }
    else {
        if (n >= (int)sizeof typed - 2) memmove(typed, typed + 1, n--);
        typed[n] = code;
        typed[n + 1] = 0;
    }
    field_draw(typed, 0, 0);
    type_frame(MARGIN, FIELD_Y, W - 2 * MARGIN, FIELD_H);
}

/* ---- choosing USB or Wi-Fi ------------------------------------------------- */

static int ip_of(const char *ifname, char *out) {
    struct ifreq r;
    int s = socket(AF_INET, SOCK_DGRAM, 0), ok = -1;
    memset(&r, 0, sizeof r);
    strncpy(r.ifr_name, ifname, IFNAMSIZ - 1);
    if (s >= 0 && ioctl(s, SIOCGIFADDR, &r) == 0) { strcpy(out, inet_ntoa(((struct sockaddr_in *)&r.ifr_addr)->sin_addr)); ok = 0; }
    if (s >= 0) close(s);
    return ok;
}

/* 0 for USB, 1 for Wi-Fi, -1 to go back. */
static int choose_mode(void) {
    rect usb = {MARGIN, 420, W - 2 * MARGIN, 150}, air = {MARGIN, 640, W - 2 * MARGIN, 150};
    header("Touchpad");
    text(&f_ui, 36, MARGIN, STATUS_Y + 40, "How should the Kindle reach the computer?", BLACK);
    pill(usb, "USB cable", 0);
    pill(air, "Wi-Fi", 0);
    text(&f_ui, 30, MARGIN, 830, "Wi-Fi needs Deskflow, Input Leap or Barrier", 0x50);
    text(&f_ui, 30, MARGIN, 876, "on the computer, as a client with TLS off.", 0x50);
    flip();
    for (;;) {
        event e = input_wait(-1);
        if (e.type == EV_POWER) return -1;
        if (e.type == EV_DOWN) {
            if (hit(back_btn, e.x, e.y)) press_on(back_btn);
            else if (hit(usb, e.x, e.y)) press_on(usb);
            else if (hit(air, e.x, e.y)) press_on(air);
            continue;
        }
        if (e.type != EV_TAP) continue;
        press_forget();
        if (hit(back_btn, e.x, e.y)) return -1;
        if (hit(usb, e.x, e.y)) return 0;
        if (hit(air, e.x, e.y)) return 1;
    }
}

static void wait_for_back(const char *msg) {
    message_page(msg);
    for (;;) {
        event e = input_wait(-1);
        if (e.type == EV_POWER || (e.type == EV_TAP && hit(back_btn, e.x, e.y))) return;
    }
}

/* No touch for a long time: give the port back and go home, which sleeps. */
static void idle_exit(void) { exit(0); }

int main(int argc, char **argv) {
    if (fb_open() || fonts_load()) return 1;
    input_open();
    /* "touchpad usb" or "touchpad wifi" skips the choice. */
    wifi = argc > 1 ? !strcmp(argv[1], "wifi") : choose_mode();
    if (wifi < 0) return 0;
    struct sigaction sa = {.sa_handler = on_signal};
    sigfillset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, 0);
    sigaction(SIGINT, &sa, 0);
    sigaction(SIGHUP, &sa, 0);
    if (wifi) {
        if (ip_of("wlan0", wifi_ip)) { wait_for_back("Join a Wi-Fi network first, in the Wi-Fi app."); return 0; }
        if (wifi_start()) { wait_for_back("Could not listen on port 24800."); return 0; }
    } else {
        message_page("Taking over the USB port...");
        atexit(hid_stop);
        if (hid_start()) {
            hid_stop();
            wait_for_back("The USB port could not become a touchpad.");
            return 0;
        }
    }
    kb_enter_label = "Enter";
    idle_hook = idle_exit;
    want_moves = coalesce_moves = 1;
    mac = access(OS_FILE, F_OK) == 0;
    link_poll();
    draw_page();

    mt_open();

    /* Where the finger in the strip was at the last report. held is the
     * macro key down. The pad follows its fingers in pad_follow. */
    int ly = 0, in_pad = 0, in_strip = 0, scroll_rest = 0, held = -1, typing = 0;
    for (;;) {
        event e = input_wait(500);
        pad_follow();
        if (link_poll()) { draw_status(); refresh(0, STATUS_Y - 6, W, PAD_Y - STATUS_Y - 6, WF_GC16, 0, 0); }
        if (e.type == EV_NONE) {
            /* Typing pauses: draw the field in full grey again. */
            if (typing) { type_settle(MARGIN, FIELD_Y, W - 2 * MARGIN, FIELD_H); typing = 0; }
            continue;
        }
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
            else if (page == PAGE_TYPE) kb_down(e.x, e.y);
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
            page = (page + 1) % PAGES;
            kb_shift = kb_sym = 0;
            draw_page();
            continue;
        }
        if (page == PAGE_TYPE) {
            int c = kb_tap(e.x, e.y);
            if (c == K_ENTER) { key_report(0, 0x28); key_report(0, 0); }
            else if (c == K_BACK) { key_report(0, 0x2a); key_report(0, 0); }
            else if (c > 0) type_char(c);
            if (c != K_NONE) { typed_add(c); typing = 1; }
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
