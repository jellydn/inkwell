/* stardict.h: looks words up in StarDict dictionaries, the format KOReader
 * and GoldenDict use. A dictionary is three files with one name: .ifo (its
 * name and how entries are stored), .idx (every word with where its entry
 * is) and .dict, or .dict.dz, which is gzip cut into chunks by dictzip so
 * one entry can be read without the rest. They are found in the folders of
 * DICT_DIRS, two levels deep, so each dictionary can keep its own folder.
 * Needs third_party/puff/puff.c, which inflates the chunks. */
#ifndef STARDICT_H
#define STARDICT_H
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "puff.h"

#ifndef DICT_DIRS
#define DICT_DIRS "/mnt/us/documents/dictionaries", "/mnt/us/koreader/data/dict"
#endif
/* The order of the dictionaries, one name a line, with "-" before one that
 * is off. Others are added after them, on, by name. */
#ifndef DICT_ORDER
#define DICT_ORDER "/mnt/us/linux/reader/dictionaries.txt"
#endif
#define DICT_MAX 16
#define WORD_MAX 64

typedef struct {
    char name[120], idx_path[600], dict_path[600];
    char types[16];   /* sametypesequence: the fields of every entry, or "" when each entry names its own */
    int offset_bytes; /* of an entry's place in the .dict: 4, or 8 with idxoffsetbits=64 */
    char *idx;        /* the whole .idx, read on the first lookup */
    long idx_len;
    /* .dict.dz only: the chunk length and where each chunk starts in the file */
    int dz, chunks;
    long chunk_len;
    long long *chunk_at;
    int off, rank; /* off: not looked up; rank: its place in DICT_ORDER */
} dictionary;

static dictionary dicts[DICT_MAX];
static int ndicts;

typedef struct { char dict[120], head[WORD_MAX * 2]; char *text; } definition;

static int ends_with(const char *s, const char *tail) {
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && !strcmp(s + a - b, tail);
}

static int file_exists(const char *path) {
    struct stat st;
    return !stat(path, &st) && S_ISREG(st.st_mode);
}

/* Adds the dictionary described by an .ifo file. 0 when it is one. */
static int dict_add(const char *ifo) {
    char line[700];
    if (ndicts >= DICT_MAX || !ends_with(ifo, ".ifo")) return -1;
    FILE *f = fopen(ifo, "r");
    if (!f) return -1;
    dictionary d = {.offset_bytes = 4};
    int ok = fgets(line, sizeof line, f) && !strncmp(line, "StarDict's dict ifo file", 24);
    while (ok && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *v = strchr(line, '=');
        if (!v) continue;
        *v++ = 0;
        if (!strcmp(line, "bookname")) snprintf(d.name, sizeof d.name, "%s", v);
        else if (!strcmp(line, "sametypesequence")) snprintf(d.types, sizeof d.types, "%s", v);
        else if (!strcmp(line, "idxoffsetbits") && atoi(v) == 64) d.offset_bytes = 8;
    }
    fclose(f);
    int base = (int)strlen(ifo) - 4;
    snprintf(d.idx_path, sizeof d.idx_path, "%.*s.idx", base, ifo);
    snprintf(d.dict_path, sizeof d.dict_path, "%.*s.dict.dz", base, ifo);
    d.dz = file_exists(d.dict_path);
    if (!d.dz) snprintf(d.dict_path, sizeof d.dict_path, "%.*s.dict", base, ifo);
    if (!ok || !file_exists(d.idx_path) || !file_exists(d.dict_path)) return -1;
    if (!d.name[0]) { /* the file name, when the .ifo gives none */
        const char *slash = strrchr(ifo, '/');
        slash = slash ? slash + 1 : ifo;
        snprintf(d.name, sizeof d.name, "%.*s", (int)(ifo + base - slash), slash);
    }
    dicts[ndicts++] = d;
    return 0;
}

static int dict_cmp(const void *a, const void *b) { return strcasecmp(((const dictionary *)a)->name, ((const dictionary *)b)->name); }

/* Adds every dictionary in dir and its folders, in the order of their names. */
static void dicts_scan(const char *dir, int depth) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        char p[600];
        struct stat st;
        if (de->d_name[0] == '.') continue;
        snprintf(p, sizeof p, "%s/%s", dir, de->d_name);
        if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode) && depth < 2) dicts_scan(p, depth + 1);
        else if (S_ISREG(st.st_mode)) dict_add(p);
    }
    closedir(d);
    if (depth == 0) qsort(dicts, ndicts, sizeof *dicts, dict_cmp);
}

static int dict_rank_cmp(const void *a, const void *b) { return ((const dictionary *)a)->rank - ((const dictionary *)b)->rank; }

/* Puts the dictionaries in the order of the file at path and turns off the
 * ones it marks. One it does not name keeps its place by name, after them. */
static void dicts_order(const char *path) {
    char line[200];
    int n = 0;
    for (int i = 0; i < ndicts; i++) dicts[i].rank = 1000 + i;
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        int off = line[0] == '-';
        for (int i = 0; i < ndicts; i++)
            if (dicts[i].rank >= 1000 && !strcmp(dicts[i].name, line + off)) { dicts[i].rank = n; dicts[i].off = off; }
        n++;
    }
    if (f) fclose(f);
    qsort(dicts, ndicts, sizeof *dicts, dict_rank_cmp);
}

/* Writes the order and the on and off of the dictionaries. 0 when it worked. */
static int dicts_order_save(FILE *f) {
    for (int i = 0; i < ndicts; i++) fprintf(f, "%s%s\n", dicts[i].off ? "-" : "", dicts[i].name);
    return ferror(f) ? -1 : 0;
}

static int dicts_scanned;

/* Finds the dictionaries once. Returns how many there are. */
static int dicts_load(void) {
    static const char *const dirs[] = {DICT_DIRS};
    if (!dicts_scanned++) {
        for (int i = 0; i < (int)(sizeof dirs / sizeof *dirs); i++) dicts_scan(dirs[i], 0);
        dicts_order(DICT_ORDER);
    }
    return ndicts;
}

/* Forgets the dictionaries, so the next lookup finds them again (after a
 * download). */
static void dicts_forget(void) {
    for (int i = 0; i < ndicts; i++) { free(dicts[i].idx); free(dicts[i].chunk_at); }
    ndicts = dicts_scanned = 0;
}

/* ---- reading entries ---------------------------------------------------- */

static long long big_endian(const unsigned char *p, int n) {
    long long v = 0;
    while (n-- > 0) v = v << 8 | *p++;
    return v;
}

static int idx_load(dictionary *d) {
    if (d->idx) return 0;
    FILE *f = fopen(d->idx_path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    d->idx = n > 0 ? malloc(n) : 0;
    if (d->idx && fread(d->idx, 1, n, f) == (size_t)n) d->idx_len = n;
    else { free(d->idx); d->idx = 0; }
    fclose(f);
    return d->idx ? 0 : -1;
}

/* Finds word in the index, ignoring the case of ASCII letters but taking
 * the entry written exactly so when there is one. Each index entry is the
 * word, a zero byte, then its place and size in the .dict, big-endian. */
static int idx_find(const dictionary *d, const char *word, char *head, int head_n, long long *at, long *size) {
    const char *p = d->idx, *end = d->idx + d->idx_len;
    int found = 0;
    while (p < end) {
        const char *z = memchr(p, 0, end - p);
        if (!z || end - z - 1 < d->offset_bytes + 4) break;
        const unsigned char *n = (const unsigned char *)z + 1;
        int exact = !strcmp(p, word);
        if (exact || (!found && !strcasecmp(p, word))) {
            snprintf(head, head_n, "%s", p);
            *at = big_endian(n, d->offset_bytes);
            *size = (long)big_endian(n + d->offset_bytes, 4);
            found = 1;
            if (exact) break;
        }
        p = (const char *)n + d->offset_bytes + 4;
    }
    return found;
}

/* Reads where dictzip keeps its chunks, from the extra field of the gzip
 * header: subfield "RA" holds the chunk length, the count and the
 * compressed size of each chunk. */
static int dz_open(dictionary *d, FILE *f) {
    unsigned char h[12], *extra = 0;
    if (d->chunk_at) return 0;
    if (fread(h, 1, 12, f) != 12 || h[0] != 0x1f || h[1] != 0x8b || h[2] != 8 || !(h[3] & 4)) return -1;
    int xlen = h[10] | h[11] << 8, flags = h[3];
    extra = malloc(xlen);
    if (!extra || fread(extra, 1, xlen, f) != (size_t)xlen) { free(extra); return -1; }
    for (int i = 0; i + 4 <= xlen;) {
        int len = extra[i + 2] | extra[i + 3] << 8;
        const unsigned char *s = extra + i + 4;
        if (extra[i] == 'R' && extra[i + 1] == 'A' && len >= 6 && i + 4 + len <= xlen) {
            int count = s[4] | s[5] << 8;
            if (6 + 2 * count > len) break;
            d->chunk_len = s[2] | s[3] << 8;
            d->chunk_at = malloc(sizeof *d->chunk_at * (count + 1));
            if (!d->chunk_at) break;
            d->chunks = count;
            for (int k = 0; k < count; k++) d->chunk_at[k + 1] = s[6 + 2 * k] | s[7 + 2 * k] << 8;
            break;
        }
        i += 4 + len;
    }
    free(extra);
    if (!d->chunk_at) return -1;
    if (flags & 8) while (fgetc(f) > 0) {} /* the file name */
    if (flags & 16) while (fgetc(f) > 0) {} /* a comment */
    if (flags & 2) fseek(f, 2, SEEK_CUR);  /* the header's checksum */
    d->chunk_at[0] = ftello(f);
    for (int k = 0; k < d->chunks; k++) d->chunk_at[k + 1] += d->chunk_at[k];
    return 0;
}

/* Copies size bytes from place at in the inflated .dict.dz into out. Each
 * chunk ends on a full flush, so it inflates on its own once it is given
 * an empty last block. */
static int dz_read(dictionary *d, FILE *f, long long at, long size, unsigned char *out) {
    static const unsigned char last_block[5] = {1, 0, 0, 0xff, 0xff};
    if (dz_open(d, f) || d->chunk_len <= 0) return -1;
    unsigned char *chunk = malloc(d->chunk_len), *packed = 0;
    int ok = chunk != 0;
    for (long long k = at / d->chunk_len; ok && size > 0; k++) {
        if (k >= d->chunks) { ok = 0; break; }
        unsigned long packed_n = (unsigned long)(d->chunk_at[k + 1] - d->chunk_at[k]), source_n = packed_n + 5;
        unsigned long chunk_n = (unsigned long)d->chunk_len;
        unsigned char *grown = realloc(packed, source_n);
        if (!grown) { ok = 0; break; }
        packed = grown;
        ok = !fseeko(f, d->chunk_at[k], SEEK_SET) && fread(packed, 1, packed_n, f) == packed_n;
        memcpy(packed + packed_n, last_block, 5);
        ok = ok && puff(chunk, &chunk_n, packed, &source_n) == 0;
        long from = (long)(at - k * d->chunk_len), n = (long)chunk_n - from;
        if (n > size) n = size;
        if (!ok || n <= 0) { ok = 0; break; }
        memcpy(out, chunk + from, n);
        out += n;
        at += n;
        size -= n;
    }
    free(chunk);
    free(packed);
    return ok ? 0 : -1;
}

/* The entry at place at, size bytes long, from the .dict. */
static unsigned char *dict_read(dictionary *d, long long at, long size) {
    FILE *f = fopen(d->dict_path, "rb");
    unsigned char *data = size >= 0 ? malloc(size + 1) : 0;
    int ok = f && data;
    if (ok && d->dz) ok = !dz_read(d, f, at, size, data);
    else if (ok) ok = !fseeko(f, at, SEEK_SET) && fread(data, 1, size, f) == (size_t)size;
    if (f) fclose(f);
    if (!ok) { free(data); return 0; }
    data[size] = 0;
    return data;
}

/* ---- the text of an entry ------------------------------------------------ */

static void put_utf8(FILE *o, unsigned c) {
    if (c < 0x80) fputc(c, o);
    else if (c < 0x800) fprintf(o, "%c%c", 0xC0 | c >> 6, 0x80 | (c & 63));
    else if (c < 0x10000) fprintf(o, "%c%c%c", 0xE0 | c >> 12, 0x80 | (c >> 6 & 63), 0x80 | (c & 63));
    else if (c < 0x110000) fprintf(o, "%c%c%c%c", 0xF0 | c >> 18, 0x80 | (c >> 12 & 63), 0x80 | (c >> 6 & 63), 0x80 | (c & 63));
}

/* Writes HTML, XDXF or Pango markup as plain text: tags are dropped, the
 * ones that end a line or paragraph become line breaks, and character
 * references become the characters. In HTML a line break in the source is
 * only a space. */
static void markup_text(FILE *o, const char *s, long n, int html) {
    static const char *const breaks[] = {"br", "p", "/p", "div", "/div", "li", "/li", "tr", "/tr", "/h1", "/h2", "/h3", "/h4", "blockquote", "/blockquote"};
    static const struct { const char *name; unsigned c; } names[] = {{"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '}};
    for (long i = 0; i < n; i++) {
        const char *rest = s + i, *close;
        if (*rest == '<' && (close = memchr(rest, '>', n - i))) {
            char tag[16] = "";
            int k = 0;
            for (const char *t = rest + 1; t < close && k < 15 && (isalnum((unsigned char)*t) || (!k && *t == '/')); t++) tag[k++] = (char)tolower((unsigned char)*t);
            tag[k] = 0;
            for (int b = 0; b < (int)(sizeof breaks / sizeof *breaks); b++) if (!strcmp(tag, breaks[b])) { fputc('\n', o); break; }
            i = close - s;
        } else if (*rest == '&' && (close = memchr(rest, ';', n - i < 10 ? n - i : 10))) {
            unsigned c = 0;
            if (rest[1] == '#') c = (unsigned)strtoul(rest + 2 + (rest[2] == 'x'), 0, rest[2] == 'x' ? 16 : 10);
            for (int e = 0; !c && e < (int)(sizeof names / sizeof *names); e++)
                if ((long)strlen(names[e].name) == close - rest - 1 && !strncmp(rest + 1, names[e].name, close - rest - 1)) c = names[e].c;
            if (c) { put_utf8(o, c); i = close - s; }
            else fputc('&', o);
        } else {
            fputc(html && *rest == '\n' ? ' ' : *rest, o);
        }
    }
}

/* Tidies text in place: runs of spaces become one, lines lose the spaces
 * at their ends, at most one blank line is kept, and the text has no
 * blank start or end. */
static void tidy(char *s) {
    char *w = s;
    int newlines = 0, space = 0;
    for (const char *r = s; *r; r++) {
        if (*r == '\n') { newlines++; space = 0; continue; }
        if (*r == ' ' || *r == '\t' || *r == '\r') { space = 1; continue; }
        if (w > s && newlines) for (int k = 0; k < (newlines > 2 ? 2 : newlines); k++) *w++ = '\n';
        else if (w > s && space) *w++ = ' ';
        newlines = space = 0;
        *w++ = *r;
    }
    *w = 0;
}

/* The readable text of an entry. Its fields follow the types of the
 * dictionary's sametypesequence, or each starts with its own type letter.
 * A lower-case type is text ending in a zero byte, an upper-case one is
 * data after its 4-byte size, and the last field of a sametypesequence
 * entry has neither: it runs to the end. Pictures and sounds are skipped. */
static char *entry_text(const char *types, const unsigned char *data, long size) {
    char *text = 0;
    size_t text_n = 0;
    FILE *o = open_memstream(&text, &text_n);
    if (!o) return 0;
    const unsigned char *p = data, *end = data + size;
    const char *next = types;
    while (p < end) {
        int type = *types ? (unsigned char)*next++ : *p++;
        if (!type) break;
        int last = *types && !*next;
        long len = end - p;
        if (islower(type) && !last) len = (long)strnlen((const char *)p, end - p);
        else if (isupper(type) && !last) {
            len = end - p < 4 ? 0 : (long)big_endian(p, 4);
            p += end - p < 4 ? end - p : 4;
            if (len > end - p) len = end - p;
        }
        if (type == 't') { fputs("/", o); fwrite(p, 1, len, o); fputs("/\n", o); }
        else if (strchr("hgxk", type)) { markup_text(o, (const char *)p, len, type == 'h'); fputc('\n', o); }
        else if (islower(type) && type != 'r') { fwrite(p, 1, len, o); fputc('\n', o); }
        p += len + (islower(type) && !last);
    }
    fclose(o);
    if (text) tidy(text);
    return text;
}

/* ---- words ------------------------------------------------------------------ */

/* The length of the punctuation mark at s, or 0 for anything else. */
static int punctuation_at(const char *s) {
    static const char *const marks[] = {"\xE2\x80\x98", "\xE2\x80\x99", "\xE2\x80\x9C", "\xE2\x80\x9D", "\xE2\x80\x93", "\xE2\x80\x94",
                                        "\xE2\x80\xA6", "\xC2\xAB", "\xC2\xBB", "\xC2\xBF", "\xC2\xA1"};
    if ((unsigned char)*s < 0x80) return ispunct((unsigned char)*s) ? 1 : 0;
    for (int i = 0; i < (int)(sizeof marks / sizeof *marks); i++)
        if (!strncmp(s, marks[i], strlen(marks[i]))) return (int)strlen(marks[i]);
    return 0;
}

/* The word in text, as a dictionary writes it: without the punctuation
 * around it, and with a curly apostrophe inside it straight. */
static void dict_clean_word(const char *text, char *out, int n) {
    int k = 0, m;
    while (*text && (m = punctuation_at(text))) text += m;
    for (; *text && k < n - 1; text++) {
        if (!strncmp(text, "\xE2\x80\x99", 3)) { out[k++] = '\''; text += 2; }
        else out[k++] = *text;
    }
    out[k] = 0;
    while (k > 0) { /* the punctuation at the end */
        int start = k - 1;
        while (start > 0 && ((unsigned char)out[start] & 0xC0) == 0x80) start--;
        if (!punctuation_at(out + start)) break;
        out[k = start] = 0;
    }
}

/* The forms to try for an English word, the word itself first: without
 * 's, plural, past and -ing endings, and -ly. Returns how many. */
static int dict_forms(const char *word, char forms[][WORD_MAX], int max) {
    static const struct { const char *end, *add; int keep_double; } rules[] = {
        {"'s", "", 1}, {"ies", "y", 1}, {"es", "", 1}, {"s", "", 1}, {"ied", "y", 1}, {"ed", "", 0}, {"ed", "e", 1},
        {"ing", "", 0}, {"ing", "e", 1}, {"ly", "", 1},
    };
    int n = 0, len = (int)strlen(word);
    if (len >= WORD_MAX) return 0;
    snprintf(forms[n++], WORD_MAX, "%s", word);
    for (int i = 0; i < (int)(sizeof rules / sizeof *rules) && n < max; i++) {
        int cut = len - (int)strlen(rules[i].end);
        if (cut < 2 || strcasecmp(word + cut, rules[i].end) || (!strcmp(rules[i].end, "s") && tolower((unsigned char)word[cut - 1]) == 's')) continue;
        snprintf(forms[n++], WORD_MAX, "%.*s%s", cut, word, rules[i].add);
        /* stopped, running: the stem doubled its last letter */
        if (!rules[i].keep_double && cut >= 3 && word[cut - 1] == word[cut - 2] && n < max) snprintf(forms[n++], WORD_MAX, "%.*s", cut - 1, word);
    }
    return n;
}

/* Drops the lines at the start of text that only repeat the headword
 * (WordNet repeats it twice), since the card shows it above. An entry that
 * is nothing but the headword is kept. */
static void drop_headword(char *text, const char *head) {
    size_t n = strlen(head);
    char *p = text;
    while (!strncasecmp(p, head, n) && (p[n] == '\n' || !p[n])) {
        p += n;
        while (*p == '\n') p++;
    }
    if (*p) memmove(text, p, strlen(p) + 1);
}

/* Looks a word from a page up in every dictionary. Fills out with the
 * entries for the first of its forms that any dictionary has and returns
 * how many; free them with definitions_free. */
static int dict_lookup(const char *text, definition *out, int max) {
    char word[WORD_MAX], forms[24][WORD_MAX];
    dict_clean_word(text, word, sizeof word);
    int nforms = word[0] ? dict_forms(word, forms, 24) : 0, n = 0;
    for (int f = 0; f < nforms && !n; f++)
        for (int i = 0; i < dicts_load() && n < max; i++) {
            long long at;
            if (dicts[i].off) continue;
            long size;
            definition *def = &out[n];
            if (idx_load(&dicts[i]) || !idx_find(&dicts[i], forms[f], def->head, sizeof def->head, &at, &size)) continue;
            unsigned char *data = dict_read(&dicts[i], at, size);
            def->text = data ? entry_text(dicts[i].types, data, size) : 0;
            free(data);
            if (!def->text) continue;
            drop_headword(def->text, def->head);
            snprintf(def->dict, sizeof def->dict, "%s", dicts[i].name);
            n++;
        }
    return n;
}

static void definitions_free(definition *defs, int n) {
    for (int i = 0; i < n; i++) { free(defs[i].text); defs[i].text = 0; }
}

#endif
