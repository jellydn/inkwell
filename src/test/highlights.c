/* Host regression test for Books' highlights: a passage found again on a
 * page laid out another way (other line breaks and hyphens, split across
 * two pages, said twice), the .notes file written and read back, and the
 * My Clippings style export. Usage: highlights <scratch dir> */
#define _GNU_SOURCE
#include "../ui/ui.h"
#include "../ui/wordsel.h"
#include "../ui/highlights.h"

static unsigned checks;
static void check(int ok, const char *what) {
    ++checks;
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); exit(1); }
}

/* A page from words split by spaces, with | between lines. */
static page_words pw;
static page_tokens pt;
static void page(const char *layout) {
    char copy[2000];
    int line = 0;
    snprintf(copy, sizeof copy, "%s", layout);
    pw.n = 0;
    for (char *w = strtok(copy, " "); w; w = strtok(0, " ")) {
        if (!strcmp(w, "|")) { line++; continue; }
        words_add(&pw, w, line, (rect){pw.n * 10, line * 10, 9, 9});
    }
    tokens_build(&pw, &pt);
}

static int find(const char *text, double pos, int pg, int pages, selection *s) {
    highlight h = {pos, 0, "", ""};
    snprintf(h.text, sizeof h.text, "%s", text);
    *s = (selection){-1, -1};
    return hl_find(&pt, pw.n, &h, pg, pages, s);
}

static char *slurp(const char *path) {
    static char buf[8192];
    FILE *f = fopen(path, "r");
    size_t n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
    if (f) fclose(f);
    buf[n] = 0;
    return f ? buf : 0;
}

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f) { perror(path); exit(2); }
    fputs(text, f);
    fclose(f);
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    const char *dir = argv[1];
    char path[600], state[600];
    selection s;
    setenv("TZ", "UTC", 1);
    tzset();

    /* Selected on page 10 of 40, as words 2 to 6 of 9; the hyphenated
     * extra-ordinarily is one word. */
    page("The quick brown | fox jumps extra- | ordinarily far over | the dog");
    char text[HL_TEXT];
    selection_text(&pw, (selection){1, 6}, text, sizeof text);
    check(!strcmp(text, "quick brown fox jumps extraordinarily"), "a selection's text joins a hyphenated word");
    double pos = page_pos(10, 40, 1, pw.n);
    check((int)(pos * 40) == 10, "a place in the book counts back to its page");
    check(find(text, pos, 10, 40, &s) && s.first == 1 && s.last == 6, "the passage is found where it was selected");

    /* A new font size: the same words on page 21 of 80, broken elsewhere. */
    page("dog. The | quick brown fox | jumps extraordi- | narily far");
    check(find(text, pos, 21, 80, &s) && s.first == 2 && s.last == 7, "found after a reflow with other breaks");
    check(!find(text, pos, 30, 80, &s), "not looked for far from its place");
    /* A long book reflows unevenly: on a PW4 a passage was 5 pages of 1041
     * before where its fraction put it. */
    check(find(text, 48.4 / 1041, 43, 1041, &s) && s.first == 2, "found 5 pages away in a long book");

    /* A compound word broken across lines in one layout and not the other. */
    page("a well- | known name");
    check(find("a well-known name", 0.5, 0, 1, &s) && s.first == 0 && s.last == 3, "same word but for hyphens");
    check(same_word("co-op", "coop") && !same_word("coop", "coops"), "only hyphens are ignored");

    /* Split across two pages by the new layout. */
    page("one two three | quick brown");
    check(find(text, 0.5, 0, 1, &s) && s.first == 3 && s.last == 4, "its start at the end of a page");
    page("fox jumps extraordinarily | after that");
    check(find(text, 0.5, 0, 1, &s) && s.first == 0 && s.last == 2, "its end at the top of a page");
    check(!find(text, 0.5, 0, 10, &s), "but not on a page far from its place");
    page("one two three | four quick");
    check(!find(text, 0.5, 0, 1, &s), "one word at the end of a page is not a match");

    /* Said twice on a page: the place it was saved picks one. */
    page("the end | of it the | end of | it");
    double second = page_pos(3, 10, 4, pw.n);
    check(find("the end", second, 3, 10, &s) && s.first == 4 && s.last == 5, "the nearer of two places");
    check(find("the end", page_pos(3, 10, 0, pw.n), 3, 10, &s) && s.first == 0, "and the other one");

    /* The store keeps the book's order and one line per highlight. */
    nhls = 0;
    hl_add(0.75, "later\tpassage", "with a\nnote");
    hl_add(0.25, "earlier passage", "");
    check(nhls == 2 && hls[0].pos == 0.25 && !strcmp(hls[1].text, "later passage"), "in the book's order");
    check(!strcmp(hls[1].note, "with a note"), "tabs and line breaks go");
    hls[0].added = 1766059445; /* Thursday 18 December 2025 12:04:05 UTC */
    hls[1].added = 1766073600; /* 16:00:00 */
    snprintf(path, sizeof path, "%s/0000beef.notes", dir);
    check(!hl_save(path, "A Book", "An Author"), "saved");
    nhls = 0;
    hl_load(path);
    check(nhls == 2 && hls[0].added == 1766059445 && !strcmp(hls[1].note, "with a note") && hls[1].pos == 0.75,
          "read back");
    hl_delete(0);
    check(nhls == 1 && !strcmp(hls[0].text, "later passage"), "deleted");

    /* The export counts pages in the book's last layout, from its state. */
    nhls = 2;
    hls[1] = hls[0];
    hls[0] = (highlight){0.25, 1766059445, "earlier passage", ""};
    check(!hl_save(path, "A Book", "An Author"), "saved again");
    snprintf(state, sizeof state, "%s/0000beef.txt", dir);
    write_file(state, "path /mnt/us/documents/a.epub\npages 200\n");
    snprintf(path, sizeof path, "%s/0000cafe.notes", dir);
    write_file(path, "title Untitled\nauthor \nh\t0.001\t1766059445\tfirst words\t\n");
    snprintf(path, sizeof path, "%s/clippings.txt", dir);
    check(!clippings_export(dir, path), "exported");
    const char *want =
        "\xEF\xBB\xBF"
        "A Book (An Author)\n- Your Highlight on page 51 | Added on Thursday, December 18, 2025 12:04:05 PM\n\n"
        "earlier passage\n==========\n"
        "A Book (An Author)\n- Your Highlight on page 151 | Added on Thursday, December 18, 2025 4:00:00 PM\n\n"
        "later passage\n==========\n"
        "A Book (An Author)\n- Your Note on page 151 | Added on Thursday, December 18, 2025 4:00:00 PM\n\n"
        "with a note\n==========\n"
        "Untitled\n- Your Highlight on page 1 | Added on Thursday, December 18, 2025 12:04:05 PM\n\n"
        "first words\n==========\n";
    const char *got = slurp(path);
    if (got && strcmp(got, want)) fprintf(stderr, "got:\n%s\n", got);
    check(got && !strcmp(got, want), "the export reads like My Clippings.txt");

    nhls = 0;
    snprintf(path, sizeof path, "%s/0000beef.notes", dir);
    check(!hl_save(path, "A Book", "") && access(path, F_OK), "a book with no highlights has no file");

    printf("PASS: %u highlight checks\n", checks);
    return 0;
}
