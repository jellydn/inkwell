/* highlights.h: the highlighted passages of the open book, with a note on
 * each if the reader typed one. They live in a .notes file beside the
 * book's reader state, one line each, and are exported to a My Clippings
 * style text file for a computer.
 *
 * A highlight keeps its text and where it starts as a fraction of the
 * book, not a page number: a new font size, font, margin or orientation
 * moves the text to another page. Books finds it again by its words on
 * the pages near that fraction (hl_find), also when it now starts on one
 * page and ends on the next, or a word is hyphenated differently.
 * Needs ui.h (save_begin) and wordsel.h. */
#ifndef HIGHLIGHTS_H
#define HIGHLIGHTS_H
#include <dirent.h>
#include <time.h>

#define HL_MAX 300
#define HL_TEXT 1024
#define HL_NOTE 512

typedef struct { double pos; long added; char text[HL_TEXT], note[HL_NOTE]; } highlight;
static highlight hls[HL_MAX]; /* in the book's order */
static int nhls;

/* The page's words as the reader sees them: a word hyphenated across
 * lines is one token. */
typedef struct { char text[96]; int first, last; } token;
typedef struct { token t[WORDS_MAX]; int n; } page_tokens;

static void tokens_build(const page_words *pw, page_tokens *pt) {
    pt->n = 0;
    for (int i = 0; i < pw->n; i++) {
        selection s = word_selection(pw, i);
        if (s.first < i) continue; /* the second half of the word before */
        token *t = &pt->t[pt->n++];
        selection_text(pw, s, t->text, sizeof t->text);
        t->first = s.first;
        t->last = s.last;
    }
}

/* The length in bytes of the hyphen at p, or 0 when there is none. */
static int hyphen_len(const char *p) {
    if (*p == '-') return 1;
    if (!strncmp(p, "\xC2\xAD", 2)) return 2;
    if (!strncmp(p, "\xE2\x80\x90", 3)) return 3;
    return 0;
}

/* 1 when two words are the same but for hyphens, so "well-known" still
 * matches when a new layout breaks it across lines. */
static int same_word(const char *a, const char *b) {
    for (;;) {
        a += hyphen_len(a);
        b += hyphen_len(b);
        if (*a != *b) return 0;
        if (!*a) return 1;
        a++;
        b++;
    }
}

/* Splits text at spaces in place. Returns the number of words. */
static int split_words(char *text, char **w, int max) {
    int n = 0;
    for (char *p = strtok(text, " "); p && n < max; p = strtok(0, " ")) w[n++] = p;
    return n;
}

/* Where word `first` of a page of n words lies, as a fraction of the book. */
static double page_pos(int page, int pages, int first, int n) {
    return (page + (first + 0.5) / (n > 0 ? n : 1)) / (pages > 0 ? pages : 1);
}

/* How many pages from its saved place a highlight is looked for. A book
 * does not reflow evenly, since a chapter's last page and a page with a
 * picture stay pages in any layout: on a PW4 a passage moved 5 of 1041
 * pages from where its fraction of the book put it. */
static double hl_reach(int pages) { return 2 + pages / 100.0; }

/* 1 when highlight h may be on page: its saved place is near. */
static int hl_near(const highlight *h, int page, int pages) {
    double d = h->pos * pages - (page + 0.5);
    return d > -hl_reach(pages) && d < hl_reach(pages);
}

/* Finds highlight h among the page's words. The whole passage, or its
 * start at the end of the page, or its end at the top, each at least two
 * words unless the passage is shorter. Of several places, the one nearest
 * to where it was saved. 1 and the words in out when it is on the page. */
static int hl_find(const page_tokens *pt, int nwords, const highlight *h, int page, int pages, selection *out) {
    static char copy[HL_TEXT];
    char *w[HL_TEXT / 2];
    snprintf(copy, sizeof copy, "%s", h->text);
    int m = split_words(copy, w, HL_TEXT / 2), found = 0;
    double best = hl_reach(pages);
    if (!m || !hl_near(h, page, pages)) return 0;
    for (int i = 0; i < pt->n; i++) { /* the whole passage, or its start */
        int k = 0;
        while (k < m && i + k < pt->n && same_word(pt->t[i + k].text, w[k])) k++;
        if (k < m && !(i + k == pt->n && k >= 2)) continue;
        double d = page_pos(page, pages, pt->t[i].first, nwords) - h->pos;
        if (d < 0) d = -d;
        if (d * pages < best) { best = d * pages; *out = (selection){pt->t[i].first, pt->t[i + k - 1].last}; found = 1; }
    }
    for (int k = m - 1; !found && k >= 2; k--) { /* its end, at the top of the page */
        int i = 0;
        while (i < k && i < pt->n && same_word(pt->t[i].text, w[m - k + i])) i++;
        if (i == k) { *out = (selection){pt->t[0].first, pt->t[k - 1].last}; found = 1; }
    }
    return found;
}

/* Tabs and line breaks would split the line in the .notes file. */
static void hl_clean(char *s) {
    for (; *s; s++) if (*s == '\t' || *s == '\n' || *s == '\r') *s = ' ';
}

/* Adds a highlight in the book's order and returns its index, or -1 when
 * the book has HL_MAX. */
static int hl_add(double pos, const char *text, const char *note) {
    if (nhls >= HL_MAX) return -1;
    int i = nhls++;
    while (i > 0 && hls[i - 1].pos > pos) { hls[i] = hls[i - 1]; i--; }
    hls[i] = (highlight){pos, (long)time(0), "", ""};
    snprintf(hls[i].text, sizeof hls[i].text, "%s", text);
    snprintf(hls[i].note, sizeof hls[i].note, "%s", note);
    hl_clean(hls[i].text);
    hl_clean(hls[i].note);
    return i;
}

static void hl_delete(int i) {
    memmove(&hls[i], &hls[i + 1], (size_t)(nhls - i - 1) * sizeof *hls);
    nhls--;
}

/* Reads one highlight line: h, place, time added, text and note, split by
 * tabs. 0 when the line is not one. */
static int hl_parse(char *line, highlight *h) {
    char *f[5];
    int n = 0;
    for (char *p = line; n < 5; p++) {
        f[n++] = p;
        if (!(p = strchr(p, '\t'))) break;
        *p = 0;
    }
    if (n < 4 || strcmp(f[0], "h")) return 0;
    h->pos = atof(f[1]);
    h->added = atol(f[2]);
    snprintf(h->text, sizeof h->text, "%s", f[3]);
    snprintf(h->note, sizeof h->note, "%s", n > 4 ? f[4] : "");
    return h->text[0] != 0;
}

static void hl_load(const char *path) {
    static char line[HL_TEXT + HL_NOTE + 64];
    nhls = 0;
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        highlight h;
        if (nhls < HL_MAX && hl_parse(line, &h)) hls[nhls++] = h;
    }
    if (f) fclose(f);
}

/* Writes the highlights, with the book's title and author for whoever
 * reads the file. A book with none has no file. 0 when it worked. */
static int hl_save(const char *path, const char *title, const char *author) {
    if (!nhls) return unlink(path) && errno != ENOENT ? -1 : 0;
    FILE *f = save_begin(path);
    if (!f) return -1;
    fprintf(f, "# Inkwell highlights: h, place in the book (0 to 1), time added, text and note, split by tabs\n");
    fprintf(f, "title %s\nauthor %s\n", title, author);
    for (int i = 0; i < nhls; i++)
        fprintf(f, "h\t%.9f\t%ld\t%s\t%s\n", hls[i].pos, hls[i].added, hls[i].text, hls[i].note);
    return save_end(f, path, 1);
}

/* ---- export ------------------------------------------------------------------- */

/* One entry as the stock Kindle writes it in My Clippings.txt. */
static void clipping(FILE *out, const char *book, const char *kind, int page, long added, const char *text) {
    time_t t = (time_t)added;
    struct tm tm;
    char day[64], rest[32];
    localtime_r(&t, &tm);
    strftime(day, sizeof day, "%A, %B", &tm);
    strftime(rest, sizeof rest, "%M:%S %p", &tm);
    fprintf(out, "%s\n- Your %s on page %d | Added on %s %d, %d %d:%s\n\n%s\n==========\n", book, kind, page, day,
            tm.tm_mday, tm.tm_year + 1900, (tm.tm_hour + 11) % 12 + 1, rest, text);
}

static int name_cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* Writes every book's highlights and notes in dir (the .notes files) as
 * clippings. The page is counted in the book's last layout, from its
 * state file beside the .notes. Returns the number of entries. */
static int clippings_write(FILE *out, const char *dir) {
    static char line[HL_TEXT + HL_NOTE + 64];
    char *names[400], p[700], book[400];
    int nnames = 0, entries = 0;
    DIR *d = opendir(dir);
    struct dirent *de;
    while (d && (de = readdir(d)) && nnames < 400) {
        size_t l = strlen(de->d_name);
        if (l > 6 && !strcmp(de->d_name + l - 6, ".notes")) names[nnames++] = strdup(de->d_name);
    }
    if (d) closedir(d);
    qsort(names, nnames, sizeof *names, name_cmp);
    for (int b = 0; b < nnames; b++) {
        char title[200] = "", author[120] = "";
        int pages = 1;
        snprintf(p, sizeof p, "%s/%.*s.txt", dir, (int)strlen(names[b]) - 6, names[b]);
        FILE *f = fopen(p, "r");
        while (f && fgets(line, sizeof line, f)) if (!strncmp(line, "pages ", 6) && atoi(line + 6) > 0) pages = atoi(line + 6);
        if (f) fclose(f);
        snprintf(p, sizeof p, "%s/%s", dir, names[b]);
        f = fopen(p, "r");
        while (f && fgets(line, sizeof line, f)) {
            line[strcspn(line, "\n")] = 0;
            highlight h;
            if (!strncmp(line, "title ", 6)) snprintf(title, sizeof title, "%.199s", line + 6);
            else if (!strncmp(line, "author ", 7)) snprintf(author, sizeof author, "%.119s", line + 7);
            if (!hl_parse(line, &h)) continue;
            int page = (int)(h.pos * pages) + 1;
            if (author[0]) snprintf(book, sizeof book, "%s (%s)", title, author);
            else snprintf(book, sizeof book, "%s", title);
            clipping(out, book, "Highlight", page, h.added, h.text);
            entries++;
            if (h.note[0]) { clipping(out, book, "Note", page, h.added, h.note); entries++; }
        }
        if (f) fclose(f);
        free(names[b]);
    }
    return entries;
}

/* Exports dir's highlights to the file at path. 0 when it worked. */
static int clippings_export(const char *dir, const char *path) {
    FILE *f = save_begin(path);
    if (!f) return -1;
    fputs("\xEF\xBB\xBF", f); /* UTF-8, as the Kindle's own file starts */
    clippings_write(f, dir);
    return save_end(f, path, 1);
}

#endif
