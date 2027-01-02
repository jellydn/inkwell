/* arxiv: discover papers, search arXiv or open a paper by number.
 * arxiv-fetch provides metadata. Saved PDFs open in Books.
 * With linux/arxiv.conf, a converter the owner runs gives each saved paper
 * a reflowable EPUB too (see arxiv.conf.example). Without it, nothing
 * else is contacted. */
#include "ui.h"
#include <ctype.h>
#include <strings.h>
#include <signal.h>
#include <sys/wait.h>

#ifndef ADIR
#define ADIR "/mnt/us/arxiv"
#endif
#ifndef CONF
#define CONF "/mnt/us/linux/arxiv.conf"
#endif
#define INDEX ADIR "/papers.txt"
#ifndef FETCH
#define FETCH "/usr/local/bin/arxiv-fetch"
#endif

typedef struct { char id[64], title[400], authors[400], date[16]; } paper;
static paper saved[300];
static int nsaved;

/* ---- the saved list ------------------------------------------------------------------ */

static void safe_name(const char *id, char *out, int n) {
    snprintf(out, n, "%s", id);
    for (char *c = out; *c; c++) if (*c == '/') *c = '_';
}
static void pdf_path(const char *id, char *out, int n) { char s[64]; safe_name(id, s, sizeof s); snprintf(out, n, ADIR "/%s.pdf", s); }
static void abs_path(const char *id, char *out, int n) { char s[64]; safe_name(id, s, sizeof s); snprintf(out, n, ADIR "/%s.txt", s); }
static void epub_path(const char *id, char *out, int n) { char s[64]; safe_name(id, s, sizeof s); snprintf(out, n, ADIR "/%s.epub", s); }
static int epub_ok(const char *path);
static int have_epub(const char *id) {
    char p[200];
    epub_path(id, p, sizeof p);
    return epub_ok(p);
}

static void load_index(void) {
    char line[1400];
    nsaved = 0;
    FILE *f = fopen(INDEX, "r");
    while (f && fgets(line, sizeof line, f) && nsaved < 300) {
        line[strcspn(line, "\n")] = 0;
        char *t[4] = {line, 0, 0, 0};
        for (int i = 1; i < 4; i++) { t[i] = t[i - 1] ? strchr(t[i - 1], '\t') : 0; if (t[i]) *t[i]++ = 0; }
        if (!t[3]) continue;
        paper *p = &saved[nsaved++];
        snprintf(p->id, sizeof p->id, "%s", t[0]);
        snprintf(p->title, sizeof p->title, "%s", t[1]);
        snprintf(p->authors, sizeof p->authors, "%s", t[2]);
        snprintf(p->date, sizeof p->date, "%s", t[3]);
    }
    if (f) fclose(f);
}
static void save_index(void) {
    mkdir(ADIR, 0755);
    FILE *f = fopen(INDEX ".new", "w");
    if (!f) return;
    for (int i = 0; i < nsaved; i++) fprintf(f, "%s\t%s\t%s\t%s\n", saved[i].id, saved[i].title, saved[i].authors, saved[i].date);
    fclose(f);
    rename(INDEX ".new", INDEX);
}
static int find_saved(const char *id) {
    for (int i = 0; i < nsaved; i++) if (!strcmp(saved[i].id, id)) return i;
    return -1;
}

/* ---- talking to arXiv ------------------------------------------------------------------ */

/* ---- the EPUB converter in linux/arxiv.conf ---------------------------------------------- */

static char epub_url[400], epub_token[256]; /* no EPUBs while epub_url is empty */

static char *trim(char *s) {
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && strchr(" \t\r\n", e[-1])) *--e = 0;
    return s;
}

/* An http or https address with a host, no login in it, no spaces or quotes,
 * and one %s after the host for the paper number. A token needs https. */
static int valid_conf(const char *url, const char *token) {
    int https = !strncmp(url, "https://", 8);
    if (!https && (strncmp(url, "http://", 7) || *token)) return 0;
    for (const char *c = url; *c; c++) if (*c <= ' ' || *c == '"' || *c == '\\' || *c == 0x7f) return 0;
    for (const char *c = token; *c; c++) if (*c <= ' ' || *c == '"' || *c == '\\' || *c >= 0x7f) return 0;
    const char *host = url + (https ? 8 : 7);
    size_t len = strcspn(host, "/?#");
    if (!len || memchr(host, '@', len) || host[len] != '/') return 0;
    const char *mark = strchr(url, '%');
    const char *query = strchr(host + len, '?');
    return mark && mark > host + len && (!query || mark < query) && !strchr(url, '#') &&
           mark[1] == 's' && !strchr(mark + 1, '%');
}

static void load_conf(void) {
    char line[800], url[400] = "", token[256] = "";
    epub_url[0] = epub_token[0] = 0;
    FILE *f = fopen(CONF, "r");
    while (f && fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (line[0] == '#' || !eq) continue;
        *eq = 0;
        char *k = trim(line), *v = trim(eq + 1);
        if (!strcmp(k, "epub_url")) snprintf(url, sizeof url, "%s", v);
        else if (!strcmp(k, "epub_token")) snprintf(token, sizeof token, "%s", v);
    }
    if (f) fclose(f);
    if (*url && valid_conf(url, token)) {
        snprintf(epub_url, sizeof epub_url, "%s", url);
        snprintf(epub_token, sizeof epub_token, "%s", token);
    }
}

static int normalise(const char *in, char *out, int n);
/* The converter's address for one paper. -1 unless id is a plain arXiv number. */
static int paper_url(const char *id, char *out, int n) {
    char plain[64];
    if (normalise(id, plain, sizeof plain) || strcmp(plain, id)) return -1;
    const char *mark = strstr(epub_url, "%s");
    if (!mark) return -1;
    return snprintf(out, n, "%.*s%s%s", (int)(mark - epub_url), epub_url, id, mark + 2) >= n ? -1 : 0;
}

/* The EPUB must have its stored mimetype and a complete ZIP directory.
 * A successful HTTP response containing only the leading entry is not enough. */
static unsigned zip_u16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
static unsigned long zip_u32(const unsigned char *p) { return zip_u16(p) | (unsigned long)zip_u16(p + 2) << 16; }
static int epub_ok(const char *path) {
    unsigned char h[58];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int ok = 0;
    if (fread(h, 1, sizeof h, f) != sizeof h || memcmp(h, "PK\3\4", 4) ||
        zip_u16(h + 8) || zip_u32(h + 18) != 20 || zip_u32(h + 22) != 20 ||
        zip_u16(h + 26) != 8 || zip_u16(h + 28) ||
        memcmp(h + 30, "mimetypeapplication/epub+zip", 28)) goto done;
    if (fseek(f, 0, SEEK_END)) goto done;
    long size = ftell(f);
    if (size < 80) goto done;
    /* The EOCD can be followed by up to 65,535 bytes of ZIP comment. */
    static unsigned char tail[65557];
    size_t n = size < (long)sizeof tail ? (size_t)size : sizeof tail;
    if (fseek(f, size - (long)n, SEEK_SET) || fread(tail, 1, n, f) != n) goto done;
    for (long i = (long)n - 22; i >= 0; i--) {
        const unsigned char *e = tail + i;
        if (memcmp(e, "PK\5\6", 4) || i + 22 + zip_u16(e + 20) != n) continue;
        unsigned long offset = zip_u32(e + 16), length = zip_u32(e + 12);
        unsigned long end = (unsigned long)(size - (long)n + i);
        if (zip_u16(e + 4) || zip_u16(e + 6) || !zip_u16(e + 10) ||
            zip_u16(e + 8) != zip_u16(e + 10) || offset < sizeof h ||
            offset > end || length < 46 || length > end - offset) continue;
        if (!fseek(f, (long)offset, SEEK_SET) && fread(h, 1, 4, f) == 4 && !memcmp(h, "PK\1\2", 4)) ok = 1;
        break;
    }
done:
    fclose(f);
    return ok;
}

/* ---- talking to arXiv ------------------------------------------------------------------ */

/* Runs curl and waits. While it runs, shows how much has arrived. With a
 * token (the converter, maybe ""), the token reaches curl on its standard
 * input, so it is not in the process list, and redirects are not followed,
 * so it goes only to the configured server. */
static int curl(const char *url, const char *out, const char *what, const char *token) {
    int fd[2];
    if (token && pipe(fd)) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        int null = open("/dev/null", O_WRONLY);
        if (token) { dup2(fd[0], 0); close(fd[0]); close(fd[1]); }
        dup2(null, 1);
        dup2(null, 2);
        if (token) execlp("curl", "curl", "-q", "-sf", "--globoff", "--no-location", "--proto", "=http,https", "--max-time", "180", "-A", "Mozilla/5.0 (Inkwell e-reader)",
                          "-K", "-", "-o", out, "--", url, (char *)0);
        else execlp("curl", "curl", "-sfL", "--max-time", "180", "-A", "Mozilla/5.0 (Inkwell e-reader)", "-o", out, url, (char *)0);
        _exit(127);
    }
    if (token) {
        close(fd[0]);
        FILE *k = fdopen(fd[1], "w");
        if (k) {
            if (pid > 0 && *token) fprintf(k, "header = \"Authorization: Bearer %s\"\n", token);
            fclose(k);
        } else close(fd[1]);
    }
    if (pid < 0) return -1;
    int st = 0;
    long shown = -1;
    for (;;) {
        pid_t r = waitpid(pid, &st, WNOHANG);
        if (r == pid) break;
        struct stat sb;
        long kb = stat(out, &sb) == 0 ? (long)(sb.st_size / 1024) : 0;
        if (what && kb / 100 != shown) {
            char msg[80];
            shown = kb / 100;
            if (kb >= 100) snprintf(msg, sizeof msg, "%s %.1f MB", what, kb / 1024.0);
            else snprintf(msg, sizeof msg, "%s", what);
            toast(msg);
        }
        usleep(300000);
    }
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* Gets a saved paper's EPUB from the converter into <id>.epub, through a
 * partial file, showing what while it runs. 0 when it is in place. The PDF
 * and abstract are not touched. */
static int get_epub(const paper *p, const char *what) {
    char url[600], out[200], part[210];
    if (!epub_url[0] || paper_url(p->id, url, sizeof url)) return -1;
    epub_path(p->id, out, sizeof out);
    snprintf(part, sizeof part, "%s.part", out);
    unlink(part);
    if (curl(url, part, what, epub_token) || !epub_ok(part) || rename(part, out)) {
        unlink(part);
        return -1;
    }
    return 0;
}

/* Metadata arrives in one bounded batch. A temporary file instead of a
 * pipe lets the worker finish while the keyboard or a saved paper is up. */
enum { TRENDING, SUBJECTS, SAVED, SEARCH, RECENT, NUMBER };
static int view, top, count, failed, stale;
static char query[128];
static paper results[24];
static char summaries[24][6000];
static FILE *batch;
static pid_t worker;
static const struct { const char *name, *code; } subjects[] = {
    {"Artificial intelligence", "cs.AI"}, {"Machine learning", "cs.LG"},
    {"Computer vision", "cs.CV"}, {"Language and computation", "cs.CL"},
    {"Robotics", "cs.RO"}, {"Software engineering", "cs.SE"},
    {"Statistics and machine learning", "stat.ML"}, {"Probability", "math.PR"},
    {"Quantum physics", "quant-ph"}, {"Astrophysics of galaxies", "astro-ph.GA"},
    {"Biological physics", "physics.bio-ph"}, {"Economics", "econ.GN"},
};
#define NSUBJECTS ((int)(sizeof subjects / sizeof *subjects))
static int subject;

static int read_batch(FILE *f) {
    char line[7200];
    int n = 0;
    rewind(f);
    while (n < 24 && fgets(line, sizeof line, f)) {
        if (!strchr(line, '\n')) break;
        line[strcspn(line, "\n")] = 0;
        char *field[5], *rest = line;
        for (int i = 0; i < 5; i++) field[i] = strsep(&rest, "\t");
        if (!field[4] || !*field[0] || strlen(field[0]) >= sizeof results[n].id) continue;
        paper *p = &results[n];
        snprintf(p->id, sizeof p->id, "%s", field[0]);
        snprintf(p->title, sizeof p->title, "%s", field[1]);
        snprintf(p->authors, sizeof p->authors, "%s", field[2]);
        snprintf(p->date, sizeof p->date, "%s", field[3]);
        snprintf(summaries[n], sizeof summaries[n], "%s", field[4]);
        n++;
    }
    return n;
}

static void cancel_fetch(void) {
    if (worker > 0) {
        kill(worker, SIGTERM);
        while (waitpid(worker, 0, 0) < 0 && errno == EINTR) {}
        worker = 0;
    }
    if (batch) { fclose(batch); batch = 0; }
}

static void show(int next, const char *value) {
    cancel_fetch();
    view = next;
    top = count = failed = stale = 0;
    if (view == SAVED || view == SUBJECTS) return;
    const char *mode = view == TRENDING ? "trending" : view == RECENT ? "subject" : view == NUMBER ? "id" : "search";
    batch = tmpfile();
    if (!batch) { failed = 1; return; }
    worker = fork();
    if (worker == 0) {
        if (dup2(fileno(batch), 1) < 0) _exit(127);
        execl(FETCH, "arxiv-fetch", mode, value, (char *)0);
        _exit(127);
    }
    if (worker < 0) { worker = 0; cancel_fetch(); failed = 1; }
}

static int finished(void) {
    int status;
    if (worker <= 0) return 0;
    pid_t r = waitpid(worker, &status, WNOHANG);
    if (!r || (r < 0 && errno == EINTR)) return 0;
    worker = 0;
    failed = r < 0 || !WIFEXITED(status) || (WEXITSTATUS(status) != 0 && WEXITSTATUS(status) != 2);
    if (!failed) {
        stale = WEXITSTATUS(status) == 2;
        count = read_batch(batch);
    }
    fclose(batch);
    batch = 0;
    return 1;
}

/* Accepts what people paste: arXiv:2401.01234v2, a URL, spaces. */
static int normalise(const char *in, char *out, int n) {
    const char *p = in;
    while (*p == ' ') p++;
    const char *slash = strstr(p, "/abs/");
    if (!slash) slash = strstr(p, "/pdf/");
    if (slash) p = slash + 5;
    if (!strncasecmp(p, "arxiv:", 6)) p += 6;
    size_t k = strcspn(p, " ?#");
    if (k >= (size_t)n) return -1;
    /* A number alone (possibly versioned), not a search containing one. */
    if (!slash && p[k + strspn(p + k, " ")]) return -1;
    if (k > 4 && !strncmp(p + k - 4, ".pdf", 4)) k -= 4;
    memcpy(out, p, k);
    out[k] = 0;
    const char *part = strchr(out, '/');
    int legacy = part != 0;
    if (legacy) {
        if (part == out || strspn(out, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-") != (size_t)(part - out)) return -1;
    } else {
        if (strspn(out, "0123456789") != 4 || out[4] != '.') return -1;
        part = out + 4;
    }
    int digits = strspn(++part, "0123456789");
    if (legacy ? digits != 7 : (digits != 4 && digits != 5)) return -1;
    part += digits;
    if (*part == 'v' && isdigit((unsigned char)part[1])) { part++; part += strspn(part, "0123456789"); }
    return *part ? -1 : 0;
}

/* ---- drawing ------------------------------------------------------------------------------ */

typedef struct { font *f; int px, x, y, lh, max, ink; int lines; } wrapctx;
static void wrap_line(const char *s, int n, void *v) {
    wrapctx *c = v;
    if (c->lines >= c->max) return;
    char b[600];
    n = n < 599 ? n : 599;
    memcpy(b, s, n);
    b[n] = 0;
    if (c->lines == c->max - 1 && s[n] && s[n + 1]) { /* the last line that fits ends in an ellipsis */
        if (n + 4 < (int)sizeof b) memcpy(b + n, " ...", 5);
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

static const rect entry_r = {MARGIN, 176, 1072 - 2 * MARGIN, 100};
static const rect prev_b = {MARGIN, 1324, 220, 90}, next_b = {1072 - MARGIN - 220, 1324, 220, 90};
static rect tab(int i) { return (rect){MARGIN + i * 326, 306, 308, 84}; }
#define LIST_Y 474
#define ROW_H 138
#define PER 6

static int total(void) { return view == SAVED ? nsaved : view == SUBJECTS ? NSUBJECTS : count; }
static void draw_main(void) {
    header("arXiv");
    rrect_fill(entry_r.x, entry_r.y, entry_r.w, entry_r.h, 24, 0xF0);
    text(&f_ui, 38, MARGIN + 30, 202, "Search papers or enter an arXiv number", 0x50);
    char label[180], fit[430];
    snprintf(label, sizeof label, "Saved (%d)", nsaved);
    pill(tab(TRENDING), "Trending", view == TRENDING);
    pill(tab(SUBJECTS), "Subjects", view == SUBJECTS || view == RECENT);
    pill(tab(SAVED), label, view == SAVED);
    if (view == TRENDING) snprintf(label, sizeof label, "Trending on Hugging Face%s", stale ? "  ·  Cached" : "");
    else if (view == SAVED) snprintf(label, sizeof label, "Saved for offline reading");
    else if (view == SUBJECTS) snprintf(label, sizeof label, "Choose a subject for recent papers");
    else if (view == RECENT) snprintf(label, sizeof label, "Latest in %s", subjects[subject].name);
    else snprintf(label, sizeof label, "Results for %s", query);
    text_fit(&f_ui_bold, 30, label, W - 2 * MARGIN, fit, sizeof fit);
    text(&f_ui_bold, 30, MARGIN, 422, fit, 0x40);
    if (!total()) {
        const char *msg = worker > 0 ? "Loading papers…" : failed ? "Couldn’t load papers. Check Wi-Fi." :
            view == SAVED ? "Papers you save will appear here." : "No matching papers.";
        text_center(&f_ui, 36, W / 2, 670, msg, 0x50);
        return;
    }
    for (int i = top; i < total() && i < top + PER; i++) {
        int y = LIST_Y + (i - top) * ROW_H;
        if (view == SUBJECTS) {
            text(&f_serif_bold, 43, MARGIN, y + 40, subjects[i].name, BLACK);
            text_right(&f_ui, 29, W - MARGIN, y + 48, subjects[i].code, 0x50);
        } else {
            paper *p = view == SAVED ? &saved[nsaved - 1 - i] : &results[i];
            wrapped(&f_serif_bold, 38, MARGIN, y + 4, W - 2 * MARGIN - 40, 43, 2, p->title, BLACK);
            int saved_here = find_saved(p->id) >= 0;
            const char *right = view == SAVED ? p->id : saved_here ? "Saved" : p->date;
            text_fit(&f_ui, 26, p->authors, W - 2 * MARGIN - text_width(&f_ui, 26, right) - 24, fit, sizeof fit);
            text(&f_ui, 26, MARGIN, y + 96, fit, 0x50);
            text_right(&f_ui, 26, W - MARGIN, y + 96, right, 0x50);
        }
        fill(MARGIN, y + ROW_H - 2, W - 2 * MARGIN, 1, 0xB0);
    }
    if (top > 0) pill(prev_b, "Previous", 0);
    if (top + PER < total()) pill(next_b, "Next", 0);
    snprintf(label, sizeof label, "%d / %d", top / PER + 1, (total() + PER - 1) / PER);
    text_center(&f_ui, 29, W / 2, 1350, label, 0x50);
}

/* ---- reading ------------------------------------------------------------------------------- */

/* The EPUB when there is one, unless the PDF is asked for. */
static void read_path(const paper *pp, int pdf, char *out, int n) {
    if (!pdf && have_epub(pp->id)) epub_path(pp->id, out, n);
    else pdf_path(pp->id, out, n);
}

static void open_reader(const paper *pp, int pdf) {
    char p[200];
    read_path(pp, pdf, p, sizeof p);
    wait_last_update(); /* see eink.h: Books must not draw over an update in flight */
    pid_t pid = fork();
    if (pid == 0) { execl("/usr/local/bin/books", "books", p, pp->title, (char *)0); _exit(127); }
    if (pid > 0) waitpid(pid, 0, 0);
    input_drain();
    screen_taken_back();
}

/* One paper: title, authors, date, abstract, and Save, Read or Remove.
 * With a converter, a saved paper also has PDF, or Get EPUB until it has one. */
static void detail(paper *pp, const char *summary) {
    int is_saved = !summary || find_saved(pp->id) >= 0;
    paper p = *pp;
    char ab[6000] = "";
    if (is_saved) {
        char ap[200];
        abs_path(p.id, ap, sizeof ap);
        FILE *f = fopen(ap, "r");
        if (f) { size_t n = fread(ab, 1, sizeof ab - 1, f); ab[n] = 0; fclose(f); }
    } else snprintf(ab, sizeof ab, "%s", summary);
    int confirm = 0;
    for (;;) {
        int epub = is_saved && have_epub(p.id), three = is_saved && (epub || epub_url[0]);
        rect main_b = {MARGIN, H - 140, three ? 320 : 440, 100}, mid_b = {MARGIN + 340, H - 140, 260, 100};
        rect side_b = three ? (rect){W - MARGIN - 340, H - 140, 340, 100} : (rect){W - MARGIN - 400, H - 140, 400, 100};
        header(p.id);
        int y = wrapped(&f_serif_bold, 54, MARGIN, 180, W - 2 * MARGIN, 62, 4, p.title, BLACK) + 18;
        y = wrapped(&f_ui, 30, MARGIN, y, W - 2 * MARGIN, 40, 3, p.authors, 0x30) + 6;
        if (p.date[0]) { text(&f_ui, 28, MARGIN, y, p.date, 0x60); y += 50; }
        fill(MARGIN, y, W - 2 * MARGIN, 2, 0xB0);
        y += 26;
        int lines = (H - 170 - y) / 42;
        wrapped(&f_serif, 34, MARGIN, y, W - 2 * MARGIN, 42, lines, ab[0] ? ab : "No abstract.", BLACK);
        pill(main_b, is_saved ? "Read" : "Save offline", 1);
        if (three) pill(mid_b, epub ? "PDF" : "Get EPUB", 0);
        pill(side_b, is_saved ? (confirm ? "Tap to confirm" : "Remove") : "Back", 0);
        flip();
        for (;;) {
            event e = input_wait(-1);
            if (e.type == EV_POWER) { sleep_now(); continue; }
            if (e.type == EV_DOWN) {
                if (hit(back_btn, e.x, e.y)) press_on(back_btn);
                else if (hit(main_b, e.x, e.y)) press_on(main_b);
                else if (three && hit(mid_b, e.x, e.y)) press_on(mid_b);
                else if (hit(side_b, e.x, e.y)) press_on(side_b);
                continue;
            }
            if (e.type != EV_TAP) continue;
            press_forget();
            if (hit(back_btn, e.x, e.y) || (!is_saved && hit(side_b, e.x, e.y))) return;
            if (three && hit(mid_b, e.x, e.y)) {
                if (!epub && get_epub(&p, "Getting the EPUB...")) { toast("No EPUB for this paper."); sleep(2); break; }
                open_reader(&p, epub);
                break;
            }
            if (hit(main_b, e.x, e.y)) {
                if (!is_saved) {
                    if (nsaved >= 300) { toast("Remove a saved paper first."); sleep(2); break; }
                    char url[200], out[200], part[210];
                    mkdir(ADIR, 0755);
                    pdf_path(p.id, out, sizeof out);
                    snprintf(part, sizeof part, "%s.part", out);
                    snprintf(url, sizeof url, "https://arxiv.org/pdf/%s", p.id);
                    unlink(part);
                    if (curl(url, part, "Downloading...", 0)) {
                        unlink(part);
                        toast("The download failed. Is Wi-Fi on?");
                        sleep(2);
                        break;
                    }
                    if (rename(part, out)) {
                        unlink(part);
                        toast("Couldn’t save the PDF.");
                        sleep(2);
                        break;
                    }
                    char ap[200];
                    abs_path(p.id, ap, sizeof ap);
                    FILE *f = fopen(ap, "w");
                    if (f) { fputs(ab, f); fclose(f); }
                    saved[nsaved++] = p;
                    save_index();
                    is_saved = 1;
                    if (epub_url[0] && get_epub(&p, "Getting the EPUB...")) { toast("No EPUB for this paper. The PDF is saved."); sleep(2); }
                }
                open_reader(&p, 0);
                break;
            }
            if (is_saved && hit(side_b, e.x, e.y)) {
                if (!confirm) { confirm = 1; break; }
                char a[200];
                pdf_path(p.id, a, sizeof a); unlink(a);
                abs_path(p.id, a, sizeof a); unlink(a);
                epub_path(p.id, a, sizeof a); unlink(a);
                strcat(a, ".part"); unlink(a);
                int k = find_saved(p.id);
                if (k >= 0) { memmove(&saved[k], &saved[k + 1], sizeof *saved * (nsaved - k - 1)); nsaved--; }
                save_index();
                return;
            }
            press_off();
        }
    }
}

int main(void) {
    if (fb_open() || fonts_load()) return 1;
    input_open();
    signal(SIGPIPE, SIG_IGN);
    load_index();
    load_conf();
    show(TRENDING, "");
    for (;;) {
        if (top && top >= total()) top -= PER;
        draw_main();
        flip();
        event e;
        for (;;) {
            e = input_wait(worker > 0 ? 250 : -1);
            if (e.type == EV_POWER) { cancel_fetch(); return 0; }
            if (e.type == EV_DOWN) {
                if (hit(back_btn, e.x, e.y)) press_on(back_btn);
                else if (hit(entry_r, e.x, e.y)) press_on(entry_r);
                continue;
            }
            if (e.type == EV_TAP || (e.type == EV_NONE && finished())) break;
        }
        press_forget();
        if (e.type != EV_TAP) {
            if (view == NUMBER && count == 1) {
                detail(&results[0], summaries[0]);
                show(TRENDING, "");
            }
            continue;
        }
        if (hit(back_btn, e.x, e.y)) {
            if (view == TRENDING) { cancel_fetch(); return 0; }
            show(view == RECENT ? SUBJECTS : TRENDING, "");
        } else if (hit(tab(TRENDING), e.x, e.y)) show(TRENDING, "");
        else if (hit(tab(SUBJECTS), e.x, e.y)) show(SUBJECTS, "");
        else if (hit(tab(SAVED), e.x, e.y)) show(SAVED, "");
        else if (top > 0 && hit(prev_b, e.x, e.y)) top -= PER;
        else if (top + PER < total() && hit(next_b, e.x, e.y)) top += PER;
        else if (hit(entry_r, e.x, e.y)) {
            char buf[128] = "", id[64];
            if (!text_entry("arXiv", "Keywords, paper number or URL", buf, sizeof buf, 0) || !*buf) continue;
            if (!normalise(buf, id, sizeof id)) {
                int k = find_saved(id);
                if (k >= 0) { detail(&saved[k], 0); continue; }
                snprintf(query, sizeof query, "%s", id);
                show(NUMBER, id);
            } else {
                snprintf(query, sizeof query, "%s", buf);
                show(SEARCH, query);
            }
        } else if (e.y >= LIST_Y && e.y < LIST_Y + PER * ROW_H) {
            int i = top + (e.y - LIST_Y) / ROW_H;
            if (i >= total()) continue;
            if (view == SUBJECTS) { subject = i; show(RECENT, subjects[i].code); }
            else if (view == SAVED) detail(&saved[nsaved - 1 - i], 0);
            else detail(&results[i], summaries[i]);
        }
    }
}
