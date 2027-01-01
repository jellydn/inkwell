/* Host regression test for the Library app's OPDS reading: a BookOrbit
 * style acquisition feed and a Calibre-Web style navigation feed, the
 * download Books opens best, links made absolute, the search address, file
 * names safe for the Kindle's drive, and text too long for its buffer.
 * Usage: opds */
#define _GNU_SOURCE
#include "../ui/opds.h"

static unsigned checks;
static void check(int ok, const char *what) {
    ++checks;
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); exit(1); }
}
static void same(const char *got, const char *want, const char *what) {
    if (strcmp(got, want)) fprintf(stderr, "got  \"%s\"\nwant \"%s\"\n", got, want);
    check(!strcmp(got, want), what);
}

static opds_feed feed;
static char xml[1 << 16];

static void parse(const char *text) {
    snprintf(xml, sizeof xml, "%s", text);
    check(!opds_parse(xml, &feed), "an Atom feed parses");
}

static void acquisition_feed(void) {
    parse("<?xml version=\"1.0\"?>\n"
          "<feed xmlns=\"http://www.w3.org/2005/Atom\" xmlns:opensearch=\"http://a9.com/-/spec/opensearch/1.1/\">\n"
          "  <title>Catalog</title>\n"
          "  <author><name>bookorbit</name></author>\n"
          "  <opensearch:totalResults>38</opensearch:totalResults>\n"
          "  <link rel=\"search\" href=\"/api/v1/opds/catalog?q={searchTerms}\" type=\"application/atom+xml\" title=\"Search\"/>\n"
          "  <link rel=\"search\" href=\"/api/v1/opds/search.opds\" type=\"application/opensearchdescription+xml\"/>\n"
          "  <link rel=\"next\" href=\"/api/v1/opds/catalog?page=2&amp;size=50\" type=\"application/atom+xml;profile=opds-catalog;kind=acquisition\"/>\n"
          "<entry>\n"
          "  <title>Tidy First?</title>\n"
          "  <id>urn:bookorbit:book:38</id>\n"
          "  <author><name>Kent Beck</name></author>\n"
          "  <content type=\"text\">A guide to\n   small   tidyings &amp; when to make them.</content>\n"
          "  <link rel=\"http://opds-spec.org/sort/series\" href=\"/api/v1/opds/catalog?seriesId=1\" title=\"Tidy #1\"/>\n"
          "  <link rel=\"http://opds-spec.org/image\" href=\"/api/v1/opds/38/cover?t=x\" type=\"image/jpeg\"/>\n"
          "  <link rel=\"http://opds-spec.org/acquisition\" href=\"/api/v1/opds/38/download?fileId=2\" type=\"application/pdf\" title=\"PDF\"/>\n"
          "  <link rel=\"http://opds-spec.org/acquisition\" href=\"/api/v1/opds/38/download?fileId=3&amp;variant=audioless_epub\" type=\"application/epub+zip\"/>\n"
          "  <link rel=\"http://opds-spec.org/acquisition\" href=\"/api/v1/opds/38/download?fileId=3&amp;variant=original\" type=\"application/epub+zip\"/>\n"
          "  <link rel=\"http://opds-spec.org/acquisition\" href=\"/api/v1/opds/38/download?fileId=4\" type=\"application/pdf\"/>\n"
          "</entry>\n"
          "<entry>\n"
          "  <title>Caf&#233; &#x2018;Stories&#x2019; &lt;2&gt;</title>\n"
          "  <author><name>Ann Lee</name></author><author><name>Bo Ng</name></author>\n"
          "  <summary type=\"text\">Short.</summary>\n"
          "  <content type=\"xhtml\"><div xmlns=\"http://www.w3.org/1999/xhtml\"><p>Long</p></div></content>\n"
          "  <link rel=\"http://opds-spec.org/acquisition/buy\" href=\"/buy/7\" type=\"application/epub+zip\"/>\n"
          "  <link rel='http://opds-spec.org/acquisition/open-access' type='application/x-mobipocket-ebook' href='/get/7.mobi'/>\n"
          "</entry>\n"
          "<entry>\n"
          "  <title>Only for sale</title>\n"
          "  <link rel=\"http://opds-spec.org/acquisition/buy\" href=\"/buy/8\" type=\"application/epub+zip\"/>\n"
          "  <link rel=\"http://opds-spec.org/acquisition/borrow\" href=\"/borrow/8\" type=\"application/epub+zip\"/>\n"
          "</entry>\n"
          "<entry>\n"
          "  <title>An audiobook</title>\n"
          "  <link rel=\"http://opds-spec.org/acquisition\" href=\"/get/9.m4b\" type=\"audio/mp4\"/>\n"
          "</entry>\n"
          "<entry>\n"
          "  <id>urn:no-title</id>\n"
          "  <link rel=\"http://opds-spec.org/acquisition\" href=\"/get/10.epub\" type=\"application/epub+zip\"/>\n"
          "</entry>\n"
          "</feed>\n");
    same(feed.title, "Catalog", "the feed's title, not an entry's");
    check(feed.total == 38, "opensearch:totalResults");
    same(feed.next, "/api/v1/opds/catalog?page=2&size=50", "the next page, with &amp; decoded");
    same(feed.search, "/api/v1/opds/catalog?q={searchTerms}", "the search template, not the OpenSearch description");
    check(feed.n == 2, "books without a title or a file Books opens are left out");

    opds_entry *b = &feed.e[0];
    same(b->title, "Tidy First?", "title");
    same(b->author, "Kent Beck", "an entry's author, not the feed's");
    same(b->summary, "A guide to small tidyings & when to make them.", "content as the summary, white space joined");
    same(b->href, "/api/v1/opds/38/download?fileId=3&variant=audioless_epub", "the first EPUB, over PDFs listed before and after it");
    same(b->type, "application/epub+zip", "the type of the chosen file");
    check(!b->shelf, "a book is not a shelf");

    b = &feed.e[1];
    same(b->title, "Caf\xC3\xA9 \xE2\x80\x98Stories\xE2\x80\x99 <2>", "numeric and named entities become UTF-8");
    same(b->author, "Ann Lee, Bo Ng", "every author");
    same(b->summary, "Short.", "summary is taken over content");
    same(b->href, "/get/7.mobi", "an open-access download in single quotes, not the one for sale");
}

static void navigation_feed(void) {
    parse("<feed xmlns=\"http://www.w3.org/2005/Atom\"><title>Calibre-Web</title>\n"
          "<link rel=\"start\" href=\"/opds\" type=\"application/atom+xml;profile=opds-catalog\"/>\n"
          "<entry><title>Authors</title><id>authors</id>\n"
          "  <content type=\"xhtml\"><div xmlns=\"http://www.w3.org/1999/xhtml\"><p>Every</p><p>author</p></div></content>\n"
          "  <link rel=\"subsection\" type=\"application/atom+xml;profile=opds-catalog\" href=\"author\"/></entry>\n"
          "<entry><title>Newest</title>\n"
          "  <link rel=\"http://opds-spec.org/image/thumbnail\" type=\"application/atom+xml\" href=\"/thumb\"/>\n"
          "  <link type=\"application/atom+xml;profile=opds-catalog;kind=acquisition\" href=\"/opds/new\"/></entry>\n"
          "<entry><title>Not a shelf</title><link rel=\"alternate\" type=\"text/html\" href=\"/web\"/></entry>\n"
          "</feed>");
    same(feed.title, "Calibre-Web", "navigation feed title");
    check(!feed.total && !feed.next[0] && !feed.search[0], "no total, next page or search when the feed has none");
    check(feed.n == 2, "two shelves");
    check(feed.e[0].shelf && feed.e[1].shelf, "entries without a download are shelves");
    same(feed.e[0].href, "author", "the shelf's link");
    same(feed.e[0].summary, "Every author", "XHTML content as text");
    same(feed.e[1].href, "/opds/new", "a link with no rel, not the thumbnail");
}

static void limits(void) {
    static char big[1 << 16];
    int k = snprintf(big, sizeof big, "<feed>");
    for (int i = 0; i < OPDS_MAX + 5; i++)
        k += snprintf(big + k, sizeof big - k, "<entry><title>B%d</title><link rel=\"http://opds-spec.org/acquisition\" href=\"/%d\" type=\"application/pdf\"/></entry>", i, i);
    snprintf(big + k, sizeof big - k, "</feed>");
    check(!opds_parse(big, &feed) && feed.n == OPDS_MAX, "a long feed stops at OPDS_MAX");
    same(feed.e[OPDS_MAX - 1].title, "B99", "the last entry kept");

    char html[] = "<html><body>Login</body></html>";
    check(opds_parse(html, &feed) == -1, "a login page is not a feed");

    char out[8];
    const char *s = "\xE2\x80\x98\xE2\x80\x98\xE2\x80\x98";
    opds_text(s, s + strlen(s), out, sizeof out);
    check(strlen(out) < sizeof out, "text stays inside a small buffer");
    const char *amp = "a & b &unknown; &#;";
    char t[40];
    opds_text(amp, amp + strlen(amp), t, sizeof t);
    same(t, "a & b &unknown; &#;", "a bare & and unknown entities stay as they are");
}

static void resolve(void) {
    char out[200];
    const char *base = "http://10.0.0.2:8083/opds/books/letter?page=2";
    check(opds_same_origin(base, "http://10.0.0.2:8083/other"), "same origin can use configured login");
    check(!opds_same_origin(base, "http://10.0.0.2:8084/other"), "different port gets no login");
    check(!opds_same_origin(base, "https://10.0.0.2:8083/other"), "different scheme gets no login");
    check(!opds_same_origin(base, "http://10.0.0.2:8083@other/"), "userinfo cannot disguise a host");
    check(!opds_origin_len("file:///etc/passwd"), "non-HTTP links are refused");
    opds_resolve(base, "https://other/x.epub", out, sizeof out);
    same(out, "https://other/x.epub", "an absolute link");
    opds_resolve(base, "//cdn.example/x.epub", out, sizeof out);
    same(out, "http://cdn.example/x.epub", "a link without a scheme");
    opds_resolve(base, "/download/3/epub", out, sizeof out);
    same(out, "http://10.0.0.2:8083/download/3/epub", "a link from the root");
    opds_resolve(base, "author", out, sizeof out);
    same(out, "http://10.0.0.2:8083/opds/books/author", "a link beside the feed");
    opds_resolve(base, "?page=3", out, sizeof out);
    same(out, "http://10.0.0.2:8083/opds/books/letter?page=3", "a query alone");
    opds_resolve("http://10.0.0.2:8083", "opds", out, sizeof out);
    same(out, "http://10.0.0.2:8083/opds", "a link beside a feed at the root");
}

static void search(void) {
    char out[200];
    opds_search_url("http://h/opds/catalog?q={searchTerms}&page={startPage?}", "caf\xC3\xA9 & tea", out, sizeof out);
    same(out, "http://h/opds/catalog?q=caf%C3%A9%20%26%20tea&page=", "words encoded, other parameters empty");
    opds_search_url("http://h/opds/search/{searchTerms}", "Kent_Beck-2.0~", out, sizeof out);
    same(out, "http://h/opds/search/Kent_Beck-2.0~", "unreserved characters kept");
    char small[12];
    opds_search_url("http://h/{searchTerms}", "aaaaaaaaaaaaaaaaaa", small, sizeof small);
    check(strlen(small) < sizeof small, "the search address stays inside its buffer");
}

static void file_names(void) {
    char out[200];
    opds_file_name("Tidy First?", "application/epub+zip", out, sizeof out);
    same(out, "Tidy First.epub", "a forbidden character and the space before the ending");
    opds_file_name("..AC/DC: \"Live\"  at <Donington>", "application/pdf", out, sizeof out);
    same(out, "AC DC Live at Donington.pdf", "forbidden characters, runs of spaces and leading dots");
    opds_file_name("Caf\xC3\xA9", "application/x-mobipocket-ebook", out, sizeof out);
    same(out, "Caf\xC3\xA9.mobi", "UTF-8 kept");
    opds_file_name("???", "application/vnd.comicbook+zip", out, sizeof out);
    same(out, "book.cbz", "a title with nothing left");
    opds_file_name("x", "text/plain", out, sizeof out);
    same(out, "x.txt", "text ending");

    char title[300];
    memset(title, 'a', 117);
    snprintf(title + 117, sizeof title - 117, "\xE2\x80\x98 and more");
    opds_file_name(title, "application/epub+zip", out, sizeof out);
    check(strlen(out) == 117 + 5 && out[116] == 'a' && out[117] == '.', "a long title is cut before a character cut in two");
}

static void refresh_link(void) {
    static opds_feed old, fresh;
    char out[OPDS_URL];
    parse("<feed><entry><id>urn:book:1</id><title>One</title><link rel='http://opds-spec.org/acquisition' href='/get?book=1&amp;sig=old' type='application/epub+zip'/></entry></feed>");
    old = feed;
    parse("<feed><entry><id>urn:book:2</id><title>Two</title><link rel='http://opds-spec.org/acquisition' href='/get?book=2' type='application/epub+zip'/></entry><entry><id>urn:book:1</id><title>One updated</title><link rel='http://opds-spec.org/acquisition' href='/get?book=1&amp;sig=new' type='application/epub+zip'/></entry></feed>");
    fresh = feed;
    same(old.e[0].id, "urn:book:1", "Atom entry ID is retained");
    check(opds_refresh_link("https://example.com/opds", &old.e[0], &fresh, out, sizeof out), "retry finds the same book despite a shared path and changed title");
    same(out, "https://example.com/get?book=1&sig=new", "retry URL identifies the selected book");
    fresh.n = 1;
    check(!opds_refresh_link("https://example.com/opds", &old.e[0], &fresh, out, sizeof out), "another book on the same path is not retried");
    fresh.n = 2;
    fresh.e[0] = fresh.e[1];
    check(!opds_refresh_link("https://example.com/opds", &old.e[0], &fresh, out, sizeof out), "duplicate candidates are not retried");
    fresh.n = 1;
    strcpy(fresh.e[0].href, old.e[0].href);
    check(!opds_refresh_link("https://example.com/opds", &old.e[0], &fresh, out, sizeof out), "unchanged links are not retried");
    old.e[0].id[0] = fresh.e[0].id[0] = 0;
    strcpy(fresh.e[0].title, old.e[0].title);
    strcpy(fresh.e[0].href, "/get?book=1&sig=new");
    check(opds_refresh_link("https://example.com/opds", &old.e[0], &fresh, out, sizeof out), "unique legacy entry with matching metadata can be retried");
    strcpy(fresh.e[0].type, "application/pdf");
    check(!opds_refresh_link("https://example.com/opds", &old.e[0], &fresh, out, sizeof out), "changed format is not retried");
}

int main(void) {
    acquisition_feed();
    navigation_feed();
    limits();
    resolve();
    search();
    file_names();
    refresh_link();
    printf("PASS opds: %u checks\n", checks);
    return 0;
}
