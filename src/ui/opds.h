/* opds.h: reads OPDS catalogues, the Atom feeds that library servers such as
 * Calibre-Web, Kavita and BookOrbit serve to e-readers. A feed is small and
 * regular, so this finds tags and attributes in the text instead of parsing
 * the XML in full. Each entry becomes a book (title, authors, summary and
 * the download that Books opens best) or a shelf (a link to another feed).
 * The feed's own links give the next page and the search address. */
#ifndef OPDS_H
#define OPDS_H
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OPDS_MAX 100
#define OPDS_URL 1024

typedef struct { char title[300], author[200], summary[1500], href[OPDS_URL], type[100], id[OPDS_URL]; int shelf; } opds_entry;
typedef struct {
    char title[200], next[OPDS_URL], search[OPDS_URL];
    int total; /* opensearch:totalResults, 0 when the feed does not say */
    int n;
    opds_entry e[OPDS_MAX];
} opds_feed;

static int opds_utf8(unsigned long c, char *o) {
    if (c < 0x80) { o[0] = (char)c; return 1; }
    if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 63)); o[2] = (char)(0x80 | (c & 63)); return 3; }
    o[0] = (char)(0xF0 | c >> 18); o[1] = (char)(0x80 | (c >> 12 & 63)); o[2] = (char)(0x80 | (c >> 6 & 63)); o[3] = (char)(0x80 | (c & 63));
    return 4;
}

/* The character an entity from & to ; stands for, or 0 when it is not one. */
static unsigned long opds_entity(const char *s, const char *semi) {
    static const char names[][5] = {"amp", "lt", "gt", "quot", "apos"};
    static const char chars[] = "&<>\"'";
    if (s[1] == '#') {
        unsigned long c = s[2] == 'x' || s[2] == 'X' ? strtoul(s + 3, 0, 16) : strtoul(s + 2, 0, 10);
        return c <= 0x10FFFF ? c : 0;
    }
    for (int i = 0; i < 5; i++)
        if ((size_t)(semi - s - 1) == strlen(names[i]) && !strncmp(s + 1, names[i], semi - s - 1)) return (unsigned char)chars[i];
    return 0;
}

/* Plain text from the XML between s and e: entities decoded, markup such as
 * an XHTML summary's dropped, and each run of white space made one space. */
static void opds_text(const char *s, const char *e, char *out, int n) {
    int k = 0, space = 0;
    while (s < e && k < n - 5) {
        unsigned long c = (unsigned char)*s;
        const char *next = s + 1;
        if (c == '<') {
            const char *gt = memchr(s, '>', e - s);
            c = ' ';
            next = gt ? gt + 1 : e;
        } else if (c == '&') {
            const char *semi = memchr(s, ';', e - s < 12 ? e - s : 12);
            unsigned long ent = semi ? opds_entity(s, semi) : 0;
            if (ent) { c = ent; next = semi + 1; }
        }
        s = next;
        if (c <= ' ') {
            if (!space && k) out[k++] = ' ';
            space = 1;
            continue;
        }
        space = 0;
        k += opds_utf8(c, out + k);
    }
    while (k && out[k - 1] == ' ') k--;
    out[k] = 0;
}

/* The text of the first <name>...</name> from p. Returns the end of it, or
 * 0 when there is none. */
static const char *opds_tag(const char *p, const char *name, char *out, int n) {
    char open[40], close[40];
    snprintf(open, sizeof open, "<%s", name);
    snprintf(close, sizeof close, "</%s>", name);
    *out = 0;
    const char *a = strstr(p, open), *gt = a ? strchr(a, '>') : 0;
    if (!gt) return 0;
    const char *b = strstr(gt + 1, close);
    if (!b) return 0;
    opds_text(gt + 1, b, out, n);
    return b + strlen(close);
}

/* The value of the attribute name in the tag from a to gt, in either kind
 * of quotes. 0 when it is there. */
static int opds_attr(const char *a, const char *gt, const char *name, char *out, int n) {
    size_t l = strlen(name);
    *out = 0;
    for (const char *p = a; p + l + 2 < gt; p++) {
        if (strncmp(p + 1, name, l) || p[l + 1] != '=') continue;
        char q = p[l + 2];
        if (q != '"' && q != '\'') continue;
        const char *v = p + l + 3, *end = memchr(v, q, gt - v);
        if (!end) return -1;
        opds_text(v, end, out, n);
        return 0;
    }
    return -1;
}

/* The files Books opens, best first, by a piece of their media type. */
static const char *const opds_types[][2] = {
    {"epub", "epub"}, {"pdf", "pdf"}, {"mobipocket", "mobi"}, {"fb2", "fb2"}, {"cbz", "cbz"}, {"comicbook+zip", "cbz"}, {"text/plain", "txt"},
};
#define OPDS_NTYPES (int)(sizeof opds_types / sizeof *opds_types)

/* How much Books wants a file of this media type: 0 when it can't open it. */
static int opds_rank(const char *type) {
    for (int i = 0; i < OPDS_NTYPES; i++) if (strstr(type, opds_types[i][0])) return OPDS_NTYPES - i;
    return 0;
}

static const char *opds_ext(const char *type) {
    for (int i = 0; i < OPDS_NTYPES; i++) if (strstr(type, opds_types[i][0])) return opds_types[i][1];
    return "bin";
}

/* One <entry>, ended with a 0 where its </entry> was. 0 when it is a book
 * Books can open or a shelf. */
static int opds_entry_parse(const char *p, opds_entry *b) {
    char rel[200], type[100], href[OPDS_URL], shelf[OPDS_URL] = "", name[200];
    int best = 0;
    memset(b, 0, sizeof *b);
    opds_tag(p, "title", b->title, sizeof b->title);
    opds_tag(p, "id", b->id, sizeof b->id);
    if (!opds_tag(p, "summary", b->summary, sizeof b->summary)) opds_tag(p, "content", b->summary, sizeof b->summary);
    for (const char *q = p; (q = opds_tag(q, "name", name, sizeof name));) {
        size_t l = strlen(b->author);
        snprintf(b->author + l, sizeof b->author - l, "%s%s", l ? ", " : "", name);
    }
    for (const char *q = p; (q = strstr(q, "<link")); q++) {
        const char *gt = strchr(q, '>');
        if (!gt) break;
        opds_attr(q, gt, "rel", rel, sizeof rel);
        opds_attr(q, gt, "type", type, sizeof type);
        if (opds_attr(q, gt, "href", href, sizeof href)) continue;
        /* Plain and open-access downloads only: borrow and buy need more than a link. */
        if (!strcmp(rel, "http://opds-spec.org/acquisition") || !strcmp(rel, "http://opds-spec.org/acquisition/open-access")) {
            int r = opds_rank(type);
            if (r > best) {
                best = r;
                snprintf(b->href, sizeof b->href, "%s", href);
                snprintf(b->type, sizeof b->type, "%s", type);
            }
        } else if (!shelf[0] && strstr(type, "application/atom+xml") && !strstr(rel, "image"))
            snprintf(shelf, sizeof shelf, "%s", href);
    }
    if (!b->title[0]) return -1;
    if (best) return 0;
    if (!shelf[0]) return -1;
    b->shelf = 1;
    snprintf(b->href, sizeof b->href, "%s", shelf);
    return 0;
}

/* Reads the feed in xml, which it changes while it reads. 0, or -1 when it
 * is not an Atom feed. */
static int opds_parse(char *xml, opds_feed *f) {
    memset(f, 0, sizeof *f);
    if (!strstr(xml, "<feed")) return -1;
    opds_tag(xml, "title", f->title, sizeof f->title);
    const char *total = strstr(xml, "totalResults>"); /* any namespace prefix */
    if (total) f->total = atoi(total + 13);
    char rel[64], href[OPDS_URL];
    for (const char *q = xml; (q = strstr(q, "<link")); q++) {
        const char *gt = strchr(q, '>');
        if (!gt) break;
        opds_attr(q, gt, "rel", rel, sizeof rel);
        if (opds_attr(q, gt, "href", href, sizeof href)) continue;
        if (!strcmp(rel, "next")) snprintf(f->next, sizeof f->next, "%s", href);
        /* The search link with a template in it, not the OpenSearch description. */
        if (!strcmp(rel, "search") && strstr(href, "{searchTerms}")) snprintf(f->search, sizeof f->search, "%s", href);
    }
    for (char *p = strstr(xml, "<entry"); p && f->n < OPDS_MAX; p = strstr(p, "<entry")) {
        char *end = strstr(p, "</entry>");
        if (!end) break;
        *end = 0; /* bound every search below to this entry */
        if (!opds_entry_parse(p, &f->e[f->n])) f->n++;
        *end = '<';
        p = end + 8;
    }
    return 0;
}

/* Only HTTP(S) links with a literal authority are accepted. Credentials
 * belong to the configured origin, including its scheme and port. */
static size_t opds_origin_len(const char *url) {
    const char *host;
    if (!strncmp(url, "http://", 7)) host = url + 7;
    else if (!strncmp(url, "https://", 8)) host = url + 8;
    else return 0;
    const char *end = host + strcspn(host, "/?#");
    if (end == host) return 0;
    for (const char *p = host; p < end; p++) {
        unsigned char c = (unsigned char)*p;
        if (!(isalnum(c) || strchr(".-:[]", c))) return 0;
    }
    return (size_t)(end - url);
}

static int opds_same_origin(const char *base, const char *url) {
    size_t n = opds_origin_len(base);
    return n && n == opds_origin_len(url) && !strncmp(base, url, n);
}

/* href made absolute against base, the address of the feed it came from. */
static void opds_resolve(const char *base, const char *href, char *out, int n) {
    if (strstr(href, "://")) { snprintf(out, n, "%s", href); return; }
    const char *host = strstr(base, "://");
    host = host ? host + 3 : base;
    if (href[0] == '/' && href[1] == '/') { snprintf(out, n, "%.*s%s", (int)(host - 2 - base), base, href); return; }
    const char *path = host + strcspn(host, "/?#");
    if (href[0] == '/') { snprintf(out, n, "%.*s%s", (int)(path - base), base, href); return; }
    const char *end = path + strcspn(path, "?#");
    if (href[0] == '?') { snprintf(out, n, "%.*s%s", (int)(end - base), base, href); return; }
    while (end > path && end[-1] != '/') end--;
    snprintf(out, n, "%.*s%s%s", (int)(end - base), base, end == path ? "/" : "", href);
}

/* An expired acquisition link can only be replaced by a unique entry for
 * the same book and format. Some servers share one download path across
 * their whole catalogue and identify the book in its query string. */
static int opds_refresh_link(const char *base, const opds_entry *old,
                             const opds_feed *feed, char *url, int n) {
    size_t path = strcspn(old->href, "?");
    if (!path) return 0;
    const opds_entry *match = NULL;
    for (int i = 0; i < feed->n; i++) {
        const opds_entry *e = &feed->e[i];
        if (e->shelf || strcmp(e->type, old->type) ||
            strcspn(e->href, "?") != path || strncmp(e->href, old->href, path)) continue;
        if (old->id[0] || e->id[0]) {
            if (!old->id[0] || strcmp(old->id, e->id)) continue;
        } else if (strcmp(old->title, e->title) || strcmp(old->author, e->author)) continue;
        if (match) return 0;
        match = e;
    }
    if (!match || !strcmp(match->href, old->href)) return 0;
    opds_resolve(base, match->href, url, n);
    return 1;
}

/* The search address: the template with {searchTerms} replaced by the
 * encoded words and other {...} parameters left empty. */
static void opds_search_url(const char *tmpl, const char *words, char *out, int n) {
    int k = 0;
    for (const char *t = tmpl; *t && k < n - 4;) {
        const char *close = *t == '{' ? strchr(t, '}') : 0;
        if (!close) { out[k++] = *t++; continue; }
        if (!strncmp(t, "{searchTerms}", 13))
            for (const unsigned char *w = (const unsigned char *)words; *w && k < n - 4; w++) {
                if (isalnum(*w) || strchr("-_.~", *w)) out[k++] = (char)*w;
                else k += snprintf(out + k, n - k, "%%%02X", *w);
            }
        t = close + 1;
    }
    out[k] = 0;
}

/* A file name for a book on the Kindle's FAT drive: its title without the
 * characters FAT forbids, cut short on a whole character, and the ending
 * for its media type. */
static void opds_file_name(const char *title, const char *type, char *out, int n) {
    char name[120];
    int k = 0;
    const unsigned char *c = (const unsigned char *)title;
    for (; *c && k < (int)sizeof name - 1; c++) {
        if (*c > ' ' && !strchr("\"*/:<>?\\|", *c) && (k || *c != '.')) name[k++] = (char)*c;
        else if (k && name[k - 1] != ' ') name[k++] = ' ';
    }
    if (*c) { /* cut short: drop the last character, which may be cut in two */
        while (k && ((unsigned char)name[k - 1] & 0xC0) == 0x80) k--;
        if (k && (unsigned char)name[k - 1] >= 0x80) k--;
    }
    while (k && (name[k - 1] == ' ' || name[k - 1] == '.')) k--;
    name[k] = 0;
    snprintf(out, n, "%s.%s", k ? name : "book", opds_ext(type));
}

#endif
