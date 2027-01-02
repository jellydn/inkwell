/* Offline regression tests for the arXiv screens and metadata worker. */
#undef NDEBUG
#include <assert.h>
#define main arxiv_main
#define FETCH "./worker"
#include "../ui/arxiv.c"
#undef main

int main(void) {
    char id[64];
    assert(!normalise("  arXiv:1706.03762v2 ", id, sizeof id) && !strcmp(id, "1706.03762v2"));
    assert(!normalise("https://arxiv.org/pdf/hep-th/9901001.pdf", id, sizeof id) && !strcmp(id, "hep-th/9901001"));
    assert(!normalise("https://arxiv.org/abs/2001.1234#page=3", id, sizeof id) && !strcmp(id, "2001.1234"));
    assert(normalise("solar wind", id, sizeof id));
    assert(normalise("1706.03762 more terms", id, sizeof id));
    assert(normalise("../../1706.03762", id, sizeof id));

    show(TRENDING, "");
    for (int i = 0; i < 200 && !finished(); i++) usleep(10000);
    assert(!failed && !worker && stale && total() == 2);
    assert(!strcmp(results[1].id, "hep-th/9901001"));
    assert(!strcmp(summaries[0], "First abstract") && !strcmp(summaries[1], "Second abstract"));
    saved[0] = results[1];
    nsaved = 1;
    assert(find_saved(results[1].id) == 0);
    show(SEARCH, "solar wind");
    assert(worker > 0);
    show(SAVED, "");
    assert(!worker && !batch && total() == 1 && !top);
    show(SUBJECTS, "");
    assert(total() == NSUBJECTS);
    puts("PASS arXiv lookups, results, cache status and cancellation");

    /* arxiv.conf: EPUBs stay off unless it gives a usable converter. */
    signal(SIGPIPE, SIG_IGN);
    static const struct { const char *text; int on; } confs[] = {
        {"epub_url = https://example.com/arxiv/%s.epub\nepub_token = abc-123\n", 1},
        {"epub_url = http://192.168.1.5:8766/arxiv/%s.epub\n", 1},
        {"epub_url = http://192.168.1.5:8766/arxiv/%s.epub\nepub_token = abc\n", 0}, /* a token needs https */
        {"epub_url = https://example.com/arxiv/paper.epub\n", 0},
        {"epub_url = https://example.com/%s/%s.epub\n", 0},
        {"epub_url = https://example.com/arxiv/%d.epub\n", 0},
        {"epub_url = https://example.com/arxiv?paper=%s\n", 0},
        {"epub_url = https://%s.example.com/x\n", 0},
        {"epub_url = https://user:pw@example.com/%s\n", 0},
        {"epub_url = ftp://example.com/%s\n", 0},
        {"epub_url = https://example.com/%s\nepub_token = two words\n", 0},
        {"epub_url = https://example.com/%s\nepub_token = a\"b\n", 0},
        {"# epub_url = https://example.com/%s\n", 0},
    };
    char conf_path[] = CONF;
    unlink(conf_path);
    load_conf();
    assert(!epub_url[0]); /* no file */
    for (size_t i = 0; i < sizeof confs / sizeof *confs; i++) {
        FILE *f = fopen(conf_path, "w");
        fputs(confs[i].text, f);
        fclose(f);
        load_conf();
        if (!!epub_url[0] != confs[i].on) { fprintf(stderr, "conf %zu: %s", i, confs[i].text); assert(0); }
    }
    char url[600];
    snprintf(epub_url, sizeof epub_url, "https://h.example/a/%%s.epub?k=1");
    assert(!paper_url("hep-th/9901001", url, sizeof url) && !strcmp(url, "https://h.example/a/hep-th/9901001.epub?k=1"));
    assert(!paper_url("1706.03762v2", url, sizeof url) && !strcmp(url, "https://h.example/a/1706.03762v2.epub?k=1"));
    assert(paper_url("../1706.03762", url, sizeof url) && paper_url("1706.03762 x", url, sizeof url));

    /* Getting EPUBs from the stand-in converter. A saved PDF is never touched. */
    paper a = {"1706.03762", "A", "", ""}, b = {"hep-th/9901001", "B", "", ""}, c = {"2001.01234", "C", "", ""}, d = {"2002.00002", "D", "", ""}, truncated = {"2003.00003", "E", "", ""};
    char path[200], pdf[200];
    epub_url[0] = 0;
    assert(get_epub(&a, 0) && !have_epub(a.id)); /* no converter: nothing is contacted */
    snprintf(epub_url, sizeof epub_url, "http://127.0.0.1:%s/arxiv/%%s.epub", getenv("PORT"));
    paper *all[] = {&a, &b, &c, &d, &truncated};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        pdf_path(all[i]->id, pdf, sizeof pdf);
        FILE *f = fopen(pdf, "w");
        fputs("%PDF-1.5 saved", f);
        fclose(f);
    }
    snprintf(epub_token, sizeof epub_token, "s3cret"); /* to see that it arrives; arxiv.conf allows tokens only over https */
    assert(!get_epub(&a, 0) && have_epub(a.id));
    read_path(&a, 0, path, sizeof path);
    epub_path(a.id, pdf, sizeof pdf);
    assert(!strcmp(path, pdf)); /* Read opens the EPUB, without Wi-Fi */
    read_path(&a, 1, path, sizeof path);
    pdf_path(a.id, pdf, sizeof pdf);
    assert(!strcmp(path, pdf)); /* PDF opens the original */
    epub_token[0] = 0;
    assert(get_epub(&b, 0) && !have_epub(b.id)); /* 200, but not an EPUB */
    assert(get_epub(&c, 0) && !have_epub(c.id)); /* 404: the converter had only the PDF */
    snprintf(epub_token, sizeof epub_token, "s3cret");
    assert(get_epub(&d, 0) && !have_epub(d.id)); /* a redirect is not followed */
    assert(get_epub(&truncated, 0) && !have_epub(truncated.id)); /* leading ZIP entry alone is not an EPUB */
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        epub_path(all[i]->id, path, sizeof path);
        strcat(path, ".part");
        assert(access(path, F_OK)); /* no partial file is left */
        pdf_path(all[i]->id, pdf, sizeof pdf);
        FILE *f = fopen(pdf, "r");
        char got[40] = "";
        assert(f && fgets(got, sizeof got, f) && !strcmp(got, "%PDF-1.5 saved"));
        fclose(f);
    }
    read_path(&b, 0, path, sizeof path);
    pdf_path(b.id, pdf, sizeof pdf);
    assert(!strcmp(path, pdf)); /* without an EPUB, Read opens the PDF */
    snprintf(epub_url, sizeof epub_url, "http://127.0.0.1:1/arxiv/%%s.epub");
    assert(get_epub(&c, 0) && !have_epub(c.id)); /* the converter is down */
    puts("PASS arXiv EPUBs: arxiv.conf checks, converter answers, PDF kept");
    return 0;
}
