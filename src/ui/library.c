/* library: books from a library server on your network, such as BookOrbit,
 * Calibre-Web or Kavita, through its OPDS catalogue (see opds.h). It lists
 * the catalogue's shelves and books, searches it when the server offers a
 * search, and downloads a book into /mnt/us/documents, then opens it in
 * Books. Books already downloaded say so and open without Wi-Fi.
 * The server is set in /mnt/us/linux/library.conf:
 *
 *   url  = http://192.168.1.10:8765/api/v1/opds
 *   user = kindle
 *   pass = ...
 *
 * user and pass are for servers that ask for a login (HTTP Basic). They
 * reach curl on its standard input, so they don't show in the process list.
 * "library --check [words]" prints the catalogue, or a search of it, over
 * SSH without touching the screen.
 * Based on the Library app in github.com/jellydn/my-kindle (MIT), which did
 * the same for one BookOrbit server. */
#include "ui.h"
#include "opds.h"
#include <signal.h>
#include <sys/wait.h>

#define CONF "/mnt/us/linux/library.conf"
#define DOCS "/mnt/us/documents"
#define XML "/tmp/inkwell-library.xml"
#define DEPTH 24

static char user[128], pass[128], server[OPDS_URL];
static char stack[DEPTH][OPDS_URL]; /* the feeds opened, the current one last */
static int depth = -1;
static opds_feed feed;
static int top;

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && strchr(" \t\r\n", e[-1])) *--e = 0;
    return s;
}

static void load_conf(void) {
    FILE *f = fopen(CONF, "r");
    char line[OPDS_URL + 40];
    while (f && fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (line[0] == '#' || !eq) continue;
        *eq = 0;
        char *k = trim(line), *v = trim(eq + 1);
        if (!strcmp(k, "url") && *v) { snprintf(server, sizeof server, "%s", v); snprintf(stack[0], OPDS_URL, "%s", server); depth = 0; }
        else if (!strcmp(k, "user")) snprintf(user, sizeof user, "%s", v);
        else if (!strcmp(k, "pass")) snprintf(pass, sizeof pass, "%s", v);
    }
    if (f) fclose(f);
}

/* ---- talking to the server --------------------------------------------------------- */

static void put_quoted(FILE *f, const char *s) {
    for (; *s; s++) { if (*s == '"' || *s == '\\') fputc('\\', f); fputc(*s, f); }
}

/* Runs curl and waits, with the login on its standard input. While it runs,
 * what says how much has arrived. Returns curl's exit code: 22 is an HTTP
 * error such as a wrong password. */
static int curl_get(const char *url, const char *out, const char *what) {
    if (!opds_origin_len(url)) return -1;
    int fd[2];
    if (pipe(fd)) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        int null = open("/dev/null", O_WRONLY);
        dup2(fd[0], 0);
        dup2(null, 1);
        dup2(null, 2);
        close(fd[1]);
        execlp("curl", "curl", "-sfL", "--globoff", "--proto", "=http,https", "--proto-redir",
               !strncmp(url, "https://", 8) ? "=https" : "=http,https",
               "--max-time", "300", "-K", "-", "-o", out, "--", url, (char *)0);
        _exit(127);
    }
    close(fd[0]);
    FILE *k = fdopen(fd[1], "w");
    if (k) {
        if (pid > 0 && user[0] && opds_same_origin(server, url)) { fputs("user = \"", k); put_quoted(k, user); fputc(':', k); put_quoted(k, pass); fputs("\"\n", k); }
        fclose(k);
    } else close(fd[1]);
    if (pid < 0) return -1;
    int st = 0;
    long shown = -1;
    for (;;) {
        pid_t done = waitpid(pid, &st, WNOHANG);
        if (done == pid) break;
        if (done < 0 && errno != EINTR) return -1;
        struct stat sb;
        long kb = stat(out, &sb) == 0 ? (long)(sb.st_size / 1024) : 0;
        if (what && kb / 200 != shown) {
            char msg[80];
            shown = kb / 200;
            if (kb >= 200) snprintf(msg, sizeof msg, "%s %.1f MB", what, kb / 1024.0);
            else snprintf(msg, sizeof msg, "%s", what);
            toast(msg);
        }
        usleep(300000);
    }
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* Fetches the feed at url into feed. 0, 22 for an HTTP error, -2 when the
 * answer is not a feed, or another curl failure. feed is kept on failure. */
static int fetch(const char *url) {
    static char xml[2 << 20];
    static opds_feed got;
    unlink(XML);
    int rc = curl_get(url, XML, 0);
    if (rc) return rc;
    FILE *f = fopen(XML, "r");
    if (!f) return -1;
    size_t n = fread(xml, 1, sizeof xml - 1, f);
    fclose(f);
    xml[n] = 0;
    if (opds_parse(xml, &got)) return -2;
    feed = got;
    return 0;
}

static void say_failure(int rc) {
    toast(rc == 22 ? "The server refused. Check library.conf." : rc == -2 ? "That address is not an OPDS catalogue." : "The server did not answer. Is Wi-Fi on?");
    sleep(2);
}

/* Opens the feed at href, from the current one, on top of it. */
static int go(const char *href) {
    char url[OPDS_URL];
    opds_resolve(stack[depth], href, url, sizeof url);
    int rc = fetch(url);
    if (rc) return rc;
    if (depth == DEPTH - 1) memmove(stack[0], stack[1], sizeof stack[0] * (DEPTH - 1));
    else depth++;
    snprintf(stack[depth], OPDS_URL, "%s", url);
    top = 0;
    return 0;
}

static int go_search(const char *words) {
    char tmpl[OPDS_URL], url[OPDS_URL];
    opds_resolve(stack[depth], feed.search, tmpl, sizeof tmpl);
    opds_search_url(tmpl, words, url, sizeof url);
    return go(url);
}

static void book_path(const opds_entry *b, char *out, int n) {
    char name[200];
    opds_file_name(b->title, b->type, name, sizeof name);
    snprintf(out, n, DOCS "/%s", name);
}

static int on_device(const char *path) {
    struct stat sb;
    return stat(path, &sb) == 0 && sb.st_size > 0;
}

/* ---- drawing ------------------------------------------------------------------------ */

typedef struct { font *f; int px, x, y, lh, max, ink; int lines; } wrapctx;
static void wrap_line(const char *s, int n, void *v) {
    wrapctx *c = v;
    if (c->lines >= c->max) return;
    char b[600];
    n = n < 599 ? n : 599;
    memcpy(b, s, n);
    b[n] = 0;
    if (c->lines == c->max - 1 && s[n] && s[n + 1]) { /* the last line that fits ends in an ellipsis */
        char fit[620];
        snprintf(fit, sizeof fit, "%s ...", b);
        snprintf(b, sizeof b, "%s", fit);
    }
    text(c->f, c->px, c->x, c->y + c->lines * c->lh, b, (unsigned char)c->ink);
    c->lines++;
}
/* Word-wrapped text, at most max lines. Returns the y below it. */
static int wrapped(font *f, int px, int x, int y, int w, int lh, int max, const char *t, int ink) {
    wrapctx c = {f, px, x, y, lh, max, ink, 0};
    text_wrap(f, px, t, w, wrap_line, &c);
    return y + c.lines * lh;
}

static const rect entry_r = {MARGIN, 190, 1072 - 2 * MARGIN, 120};
#define ROW_H 132

/* The list starts under the search box, or where it would be. */
static int list_y(void) { return feed.search[0] ? 400 : 250; }
static int per_page(void) { return (H - list_y() - 150) / ROW_H; }
static rect prev_rect(void) { return (rect){MARGIN, H - 120, 240, 90}; }
static rect next_rect(void) { return (rect){W - MARGIN - 240, H - 120, 240, 90}; }
static int has_more(void) { return top + per_page() < feed.n || feed.next[0]; }

static void draw_main(void) {
    header("Library");
    int ly = list_y();
    if (feed.search[0]) {
        rrect_fill(entry_r.x, entry_r.y, entry_r.w, entry_r.h, 24, 0xF0);
        rrect_line(entry_r.x + 1.5f, entry_r.y + 1.5f, entry_r.w - 3, entry_r.h - 3, 23, 3, BLACK);
        text(&f_ui, 40, entry_r.x + 34, entry_r.y + 36, "Search the library", 0x70);
    }
    char head[260], fit[420];
    if (!feed.n) snprintf(head, sizeof head, "%s", "Nothing here.");
    else if (feed.total) snprintf(head, sizeof head, "%s, %d in all", feed.title[0] ? feed.title : "Catalogue", feed.total);
    else snprintf(head, sizeof head, "%s", feed.title[0] ? feed.title : "Catalogue");
    text_fit(&f_ui_bold, 30, head, W - 2 * MARGIN, fit, sizeof fit);
    text(&f_ui_bold, 30, MARGIN, ly - 60, fit, 0x40);

    int per = per_page();
    for (int i = top; i < feed.n && i < top + per; i++) {
        opds_entry *b = &feed.e[i];
        int y = ly + (i - top) * ROW_H;
        char path[400], sub[220];
        book_path(b, path, sizeof path);
        const char *right = b->shelf ? 0 : on_device(path) ? "on device" : 0;
        int rw = right ? text_width(&f_ui_bold, 30, right) + 30 : b->shelf ? 60 : 0;
        text_fit(&f_serif_bold, 40, b->title, W - 2 * MARGIN - rw, fit, sizeof fit);
        text(&f_serif_bold, 40, MARGIN, y + 14, fit, BLACK);
        text_fit(&f_ui, 26, b->shelf ? b->summary : b->author, W - 2 * MARGIN - rw, sub, sizeof sub);
        text(&f_ui, 26, MARGIN, y + 74, sub, 0x50);
        if (right) text_right(&f_ui_bold, 30, W - MARGIN, y + 66, right, 0x50);
        if (b->shelf) { /* a chevron: this row opens another list */
            float cx = W - MARGIN - 20, cy = y + ROW_H / 2.0f;
            line(cx - 12, cy - 20, cx + 6, cy, 5, BLACK);
            line(cx + 6, cy, cx - 12, cy + 20, 5, BLACK);
        }
        fill(MARGIN, y + ROW_H - 2, W - 2 * MARGIN, 1, 0xB0);
    }
    if (top > 0) pill(prev_rect(), "Previous", 0);
    if (has_more()) pill(next_rect(), "Next", 0);
}

/* What the page says before linux/library.conf has an address. */
static void draw_setup(void) {
    header("Library");
    static const char *const para[] = {
        "Books from a library server on your network, such as BookOrbit, Calibre-Web or Kavita, through its OPDS catalogue.",
        "To set it up, copy linux/library.conf.example on the Kindle's drive to linux/library.conf and put in the catalogue's "
        "address, and a user and password if the server asks for one.",
    };
    int y = 230;
    for (int i = 0; i < 2; i++) y = wrapped(&f_ui, 34, MARGIN, y, W - 2 * MARGIN, 46, 8, para[i], i ? 0x40 : BLACK) + 30;
}

/* ---- one book ----------------------------------------------------------------------- */

static void open_in_books(const char *path, const char *title) {
    wait_last_update(); /* see eink.h: Books must not draw over an update in flight */
    pid_t pid = fork();
    if (pid == 0) { execl("/usr/local/bin/books", "books", path, title, (char *)0); _exit(127); }
    if (pid > 0) waitpid(pid, 0, 0);
    input_drain();
    screen_taken_back();
}

/* Some servers sign their download links and refuse an old link once the
 * book changes on the server (BookOrbit answers 409). Fetches the open feed
 * again and puts the book's new link in url. 0 when the feed fails, or when
 * the book is gone or has the same link, so a wrong password is not retried. */
static int fresh_link(const opds_entry *b, char *url, int n) {
    size_t path = strcspn(b->href, "?");
    if (fetch(stack[depth])) return 0;
    for (int i = 0; i < feed.n; i++) {
        const opds_entry *e = &feed.e[i];
        if (e->shelf || strcspn(e->href, "?") != path || strncmp(e->href, b->href, path) || !strcmp(e->href, b->href)) continue;
        opds_resolve(stack[depth], e->href, url, n);
        return 1;
    }
    return 0;
}

/* Title, authors and summary, with Download and read, or Read. The entry is
 * copied, as fresh_link replaces the feed it came from. */
static void detail(const opds_entry *entry) {
    opds_entry copy = *entry;
    const opds_entry *b = &copy;
    char path[400];
    book_path(b, path, sizeof path);
    for (;;) {
        int have = on_device(path);
        rect main_b = {MARGIN, H - 140, 440, 100}, side_b = {W - MARGIN - 400, H - 140, 400, 100};
        header("Library");
        int y = wrapped(&f_serif_bold, 54, MARGIN, 180, W - 2 * MARGIN, 62, 4, b->title, BLACK) + 18;
        if (b->author[0]) y = wrapped(&f_ui, 30, MARGIN, y, W - 2 * MARGIN, 40, 3, b->author, 0x30) + 6;
        text(&f_ui, 28, MARGIN, y, have ? "On this Kindle, in Books." : "On the server. Downloading needs Wi-Fi.", 0x60);
        y += 50;
        fill(MARGIN, y, W - 2 * MARGIN, 2, 0xB0);
        y += 26;
        wrapped(&f_serif, 34, MARGIN, y, W - 2 * MARGIN, 42, (H - 170 - y) / 42, b->summary[0] ? b->summary : "No description.", BLACK);
        pill(main_b, have ? "Read" : "Download and read", 1);
        pill(side_b, "Back", 0);
        flip();
        for (;;) {
            event e = input_wait(-1);
            if (e.type == EV_POWER) { sleep_now(); continue; }
            if (e.type == EV_DOWN) {
                if (hit(back_btn, e.x, e.y)) press_on(back_btn);
                else if (hit(main_b, e.x, e.y)) press_on(main_b);
                else if (hit(side_b, e.x, e.y)) press_on(side_b);
                continue;
            }
            if (e.type != EV_TAP) continue;
            press_forget();
            if (hit(back_btn, e.x, e.y) || hit(side_b, e.x, e.y)) return;
            if (hit(main_b, e.x, e.y)) {
                if (!have) {
                    char url[OPDS_URL], part[420];
                    opds_resolve(stack[depth], b->href, url, sizeof url);
                    snprintf(part, sizeof part, "%s.part", path);
                    unlink(part);
                    int rc = curl_get(url, part, "Downloading");
                    if (rc == 22 && fresh_link(b, url, sizeof url)) {
                        unlink(part);
                        rc = curl_get(url, part, "Downloading");
                    }
                    if (rc == 22) { unlink(part); toast("The server refused this book."); sleep(2); break; } /* the login worked for the list */
                    if (rc) { unlink(part); say_failure(rc); break; }
                    if (rename(part, path)) { unlink(part); toast("Could not save the book."); sleep(2); break; }
                }
                open_in_books(path, b->title);
                break;
            }
            press_off();
        }
    }
}

/* ---- headless check (SSH: library --check [words]) --------------------------------- */

static int check(const char *words) {
    if (depth < 0) { fprintf(stderr, "no url in " CONF "\n"); return 1; }
    int rc = fetch(stack[0]);
    if (!rc && words) rc = feed.search[0] ? go_search(words) : (fprintf(stderr, "this catalogue has no search\n"), 1);
    if (rc) { fprintf(stderr, "fetch failed (%d): %s\n", rc, stack[depth]); return 1; }
    printf("feed=%s total=%d entries=%d next=%s search=%s\n", feed.title, feed.total, feed.n, feed.next[0] ? "yes" : "no", feed.search[0] ? "yes" : "no");
    for (int i = 0; i < feed.n && i < 8; i++) {
        char path[400];
        book_path(&feed.e[i], path, sizeof path);
        printf("%s | %s | %s\n", feed.e[i].shelf ? "shelf" : feed.e[i].type, feed.e[i].title, feed.e[i].shelf ? feed.e[i].summary : on_device(path) ? "on device" : feed.e[i].author);
    }
    return 0;
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    load_conf();
    if (argc > 1 && !strcmp(argv[1], "--check")) return check(argc > 2 ? argv[2] : 0);
    if (fb_open() || fonts_load()) return 1;
    input_open();
    if (depth >= 0) {
        toast("Opening the library...");
        int rc = fetch(stack[0]);
        if (rc) say_failure(rc);
    }
    for (;;) {
        if (depth < 0) draw_setup();
        else draw_main();
        flip();
        event e;
        for (;;) {
            e = input_wait(-1);
            if (e.type == EV_POWER) return 0;
            if (e.type == EV_DOWN) {
                if (hit(back_btn, e.x, e.y)) press_on(back_btn);
                else if (feed.search[0] && hit(entry_r, e.x, e.y)) press_on(entry_r);
                continue;
            }
            if (e.type == EV_TAP) break;
        }
        press_forget();
        if (hit(back_btn, e.x, e.y)) {
            if (depth <= 0) return 0;
            int rc = fetch(stack[depth - 1]);
            if (rc) { say_failure(rc); continue; }
            depth--;
            top = 0;
            continue;
        }
        if (depth < 0) continue;
        int per = per_page(), ly = list_y();
        if (feed.search[0] && hit(entry_r, e.x, e.y)) {
            char words[120] = "";
            if (!text_entry("Library", "Search title or author", words, sizeof words, 0) || !words[0]) continue;
            toast("Searching...");
            int rc = go_search(words);
            if (rc) say_failure(rc);
            continue;
        }
        if (top > 0 && hit(prev_rect(), e.x, e.y)) { top -= per; continue; }
        if (has_more() && hit(next_rect(), e.x, e.y)) {
            if (top + per < feed.n) { top += per; continue; }
            toast("Loading the next page...");
            int rc = go(feed.next);
            if (rc) say_failure(rc);
            continue;
        }
        if (e.y >= ly && e.y < ly + per * ROW_H) {
            int i = top + (e.y - ly) / ROW_H;
            if (i >= feed.n) continue;
            if (!feed.e[i].shelf) { detail(&feed.e[i]); continue; }
            toast("Opening...");
            int rc = go(feed.e[i].href);
            if (rc) say_failure(rc);
        }
    }
}
