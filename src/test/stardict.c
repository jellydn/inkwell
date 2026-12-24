/* Host regression test for Books' dictionary lookup: StarDict files found
 * in nested folders, the .ifo read, the index searched with and without
 * case, an entry read from a plain .dict and across the chunks of a
 * .dict.dz, the entry's markup turned into text, the forms of an English
 * word, and the word picked and joined from a page.
 * Build with -DDICT_DIRS='"<scratch dir>"'. Usage: stardict <scratch dir> */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../ui/stardict.h"
typedef struct { int x, y, w, h; } rect; /* as in ui.h */
#include "../ui/wordsel.h"

static unsigned checks;
static void check(int ok, const char *what) {
    ++checks;
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); exit(1); }
}

static const char *dir;

static FILE *create(const char *name) {
    char p[700];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "wb");
    if (!f) { perror(p); exit(2); }
    return f;
}

static void put_be(FILE *f, long long v, int n) {
    while (n-- > 0) fputc((int)(v >> (8 * n) & 0xff), f);
}
static void put_le16(FILE *f, int v) { fputc(v & 0xff, f); fputc(v >> 8 & 0xff, f); }

/* An index entry and its data at the end of the .dict being built. */
static char data[4096];
static long data_n;
static void entry(FILE *idx, int offset_bytes, const char *word, const char *bytes, long n) {
    fwrite(word, 1, strlen(word) + 1, idx);
    put_be(idx, data_n, offset_bytes);
    put_be(idx, n, 4);
    memcpy(data + data_n, bytes, n);
    data_n += n;
}

/* data as dictzip writes it: gzip whose extra field lists the chunks, each
 * chunk here a stored deflate block ended by a full flush. */
static void write_dz(FILE *f, int chunk_len) {
    int count = (int)((data_n + chunk_len - 1) / chunk_len);
    static const unsigned char head[10] = {0x1f, 0x8b, 8, 4 | 8, 0, 0, 0, 0, 2, 3}; /* FEXTRA and FNAME */
    fwrite(head, 1, 10, f);
    put_le16(f, 4 + 6 + 2 * count);
    fputs("RA", f);
    put_le16(f, 6 + 2 * count);
    put_le16(f, 1);
    put_le16(f, chunk_len);
    put_le16(f, count);
    for (int k = 0; k < count; k++) {
        long n = data_n - (long)k * chunk_len < chunk_len ? data_n - (long)k * chunk_len : chunk_len;
        put_le16(f, (int)(5 + n + 5));
    }
    fwrite("alpha.dict", 1, 11, f);
    for (int k = 0; k < count; k++) {
        long n = data_n - (long)k * chunk_len < chunk_len ? data_n - (long)k * chunk_len : chunk_len;
        fputc(0, f);
        put_le16(f, (int)n);
        put_le16(f, (int)~n & 0xffff);
        fwrite(data + (long)k * chunk_len, 1, n, f);
        fwrite("\0\0\0\xff\xff", 1, 5, f);
    }
    put_be(f, 0, 8); /* CRC and size: not read */
}

static void fixtures(void) {
    char p[700];
    snprintf(p, sizeof p, "%s/en", dir);
    mkdir(p, 0755);

    /* Alpha: HTML in a .dict.dz, 16-byte chunks so entries cross them */
    FILE *f = create("en/alpha.ifo");
    fputs("StarDict's dict ifo file\nversion=2.4.2\nbookname=Alpha Dict\nsametypesequence=h\n", f);
    fclose(f);
    FILE *idx = create("en/alpha.idx");
    data_n = 0;
    const char *e1 = "<b>run</b><br>to move fast &amp; far", *e2 = "<p>first</p>\n<p>caf&#233; second</p>", *e3 = "a large town",
               *e4 = "<k>dog</k><br>Dog<br><br>a domestic animal; dogged";
    entry(idx, 4, "city", e3, strlen(e3));
    entry(idx, 4, "dog", e4, strlen(e4));
    entry(idx, 4, "echo", "<b>echo</b>", 11);
    entry(idx, 4, "Run", e1, strlen(e1));
    entry(idx, 4, "run", e2, strlen(e2));
    fclose(idx);
    f = create("en/alpha.dict.dz");
    write_dz(f, 16);
    fclose(f);

    /* Beta: a plain .dict with 64-bit offsets and a type letter per field */
    f = create("beta.ifo");
    fputs("StarDict's dict ifo file\nversion=3.0.0\nbookname=Beta\nidxoffsetbits=64\n", f);
    fclose(f);
    idx = create("beta.idx");
    data_n = 0;
    static const char b1[] = "mto move\0t\xC9\xB9\xCA\x8Cn\0";
    entry(idx, 8, "run", b1, sizeof b1 - 1);
    fclose(idx);
    f = create("beta.dict");
    fwrite(data, 1, data_n, f);
    fclose(f);

    /* not dictionaries: no .idx, and not an .ifo */
    f = create("broken.ifo");
    fputs("StarDict's dict ifo file\nbookname=Broken\n", f);
    fclose(f);
    fclose(create("broken.dict"));
    f = create("en/notes.ifo");
    fputs("hello\n", f);
    fclose(f);
}

static int has_form(const char *word, const char *form) {
    char forms[24][WORD_MAX];
    int n = dict_forms(word, forms, 24);
    for (int i = 0; i < n; i++) if (!strcmp(forms[i], form)) return 1;
    return 0;
}

static void test_dictionaries(void) {
    definition d[DICT_MAX];
    check(dicts_load() == 2, "two dictionaries, nested or not; broken ones are skipped");
    check(!strcmp(dicts[0].name, "Alpha Dict") && !strcmp(dicts[1].name, "Beta"), "in the order of their names");
    check(dicts[0].dz && !dicts[1].dz && dicts[1].offset_bytes == 8, ".dict.dz and idxoffsetbits=64");

    int n = dict_lookup("run", d, DICT_MAX);
    check(n == 2, "run is in both");
    check(!strcmp(d[0].head, "run") && !strcmp(d[0].text, "first\n\ncaf\xC3\xA9 second"),
          "the entry written exactly so wins, read across chunks, paragraphs and references");
    check(!strcmp(d[0].dict, "Alpha Dict") && !strcmp(d[1].dict, "Beta"), "each entry names its dictionary");
    check(!strcmp(d[1].text, "to move\n/\xC9\xB9\xCA\x8Cn/"), "fields named by type letters, phonetics in slashes");
    definitions_free(d, n);

    n = dict_lookup("RUN", d, DICT_MAX);
    check(n == 2 && !strcmp(d[0].head, "Run") && !strcmp(d[0].text, "to move fast & far"),
          "no exact entry: the first one in any case; <br> and &amp;; the headword line dropped");
    definitions_free(d, n);

    n = dict_lookup("\xE2\x80\x9C" "Cities," "\xE2\x80\x9D", d, DICT_MAX);
    check(n == 1 && !strcmp(d[0].text, "a large town"), "quotes and a comma dropped, cities to city");
    definitions_free(d, n);
    n = dict_lookup("dog\xE2\x80\x99s.", d, DICT_MAX);
    check(n == 1 && !strcmp(d[0].head, "dog") && !strcmp(d[0].text, "a domestic animal; dogged"),
          "a curly 's and a full stop; every line that only repeats the headword dropped, as WordNet has them");
    definitions_free(d, n);
    n = dict_lookup("echo", d, DICT_MAX);
    check(n == 1 && !strcmp(d[0].text, "echo"), "an entry that is only the headword keeps it");
    definitions_free(d, n);
    n = dict_lookup("running", d, DICT_MAX);
    check(n == 2 && !strcmp(d[0].head, "run"), "running to run");
    definitions_free(d, n);
    check(dict_lookup("zebra", d, DICT_MAX) == 0 && dict_lookup("...", d, DICT_MAX) == 0, "nothing for a missing word or none");

    check(has_form("stopped", "stop") && has_form("liked", "like") && has_form("quickly", "quick"), "past and -ly forms");
    check(!has_form("class", "clas") && has_form("boxes", "box"), "a double s is not a plural");
    check(!has_form("falls", "fal") && has_form("running", "run"), "only -ed and -ing undo a doubled letter");
}

static void test_selection(void) {
    page_words pw = {.n = 0};
    words_add(&pw, "The", 0, (rect){40, 50, 60, 30});
    words_add(&pw, "extra-", 0, (rect){110, 50, 100, 30});
    words_add(&pw, "ordinary", 1, (rect){40, 90, 140, 30});
    words_add(&pw, "well-", 1, (rect){190, 90, 80, 30});
    words_add(&pw, "known", 1, (rect){280, 90, 90, 30});
    char t[128];

    check(word_at(&pw, 60, 60) == 0 && word_at(&pw, 105, 60) == 1, "the word under the finger, the nearer between two");
    check(word_at(&pw, 60, 90 + 30 + WORD_REACH - 1) == 2 && word_at(&pw, 60, 90 + 30 + WORD_REACH + 1) == -1,
          "a finger just within reach picks the word, just beyond picks none");

    selection s = word_selection(&pw, 2);
    selection_text(&pw, s, t, sizeof t);
    check(s.first == 1 && s.last == 2 && !strcmp(t, "extraordinary"), "the second half of a hyphenated word takes the first");
    s = word_selection(&pw, 1);
    check(s.first == 1 && s.last == 2, "and the first half the second");
    s = word_selection(&pw, 3);
    check(s.first == 3 && s.last == 3, "a hyphen inside a line is not a break");
    selection_text(&pw, (selection){0, 4}, t, sizeof t);
    check(!strcmp(t, "The extraordinary well- known"), "a passage keeps its spaces");
    selection_text(&pw, (selection){0, 4}, t, 8);
    check(!strcmp(t, "The ext"), "a short buffer cuts the text");
}

/* dictionaries.txt: its order first, a "-" turns one off, a name that is
 * gone is skipped, and a dictionary it does not name comes after, on. */
static void test_order(void) {
    definition d[DICT_MAX];
    FILE *f = fopen(DICT_ORDER, "w");
    fputs("-Beta\nGone\n", f);
    fclose(f);
    dicts_forget();
    check(dicts_load() == 2 && !strcmp(dicts[0].name, "Beta") && dicts[0].off && !dicts[1].off,
          "the file's order first, off as marked, an unnamed one after it and on");
    int n = dict_lookup("run", d, DICT_MAX);
    check(n == 1 && !strcmp(d[0].dict, "Alpha Dict"), "a dictionary that is off is not looked up");
    definitions_free(d, n);
    char buf[200] = "";
    f = fmemopen(buf, sizeof buf, "w");
    dicts_order_save(f);
    fclose(f);
    check(!strcmp(buf, "-Beta\nAlpha Dict\n"), "saved in order, without the name that is gone");
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    dir = argv[1];
    fixtures();
    test_dictionaries();
    test_order();
    test_selection();
    for (int i = 0; i < ndicts; i++) { free(dicts[i].idx); free(dicts[i].chunk_at); }
    printf("PASS stardict: %u checks\n", checks);
    return 0;
}
