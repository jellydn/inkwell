/* Host regression test for Books' reader style: font files grouped into
 * families by name, the nearest file for a missing style, the CSS sent to
 * MuPDF, and settings.txt read back. Usage: bookstyle <scratch dir> */
#define _GNU_SOURCE
#define STATE_DIR "/nonexistent"
#include "../ui/ui.h"
#include "../ui/readerstyle.h"

static unsigned checks;
static void check(int ok, const char *what) {
    ++checks;
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); exit(1); }
}

static void touch(const char *dir, const char *name) {
    char p[600];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "w");
    if (f) fclose(f);
}

static int family(const char *name) {
    for (int i = 0; i < nfonts; i++) if (!strcmp(fonts[i].name, name)) return i;
    return -1;
}

static int ends(const char *s, const char *tail) {
    size_t a = s ? strlen(s) : 0, b = strlen(tail);
    return a >= b && !strcmp(s + a - b, tail);
}

static char *css(void) {
    static char buf[4096];
    FILE *f = fmemopen(buf, sizeof buf, "w");
    style_css(f);
    fclose(f);
    return buf;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    const char *dir = argv[1];
    const char *files[] = {"Literata-SemiBold.ttf", "Literata-Regular.ttf", "Literata-Bold.ttf", "Literata-Italic.otf",
                           "Gentium.TTF", "Lexend-Light.ttf", "notes.txt", "Bad\"Name-Regular.ttf",
                           "Lora[wght].ttf", "Lora-Italic[wght].ttf"};
    for (int i = 0; i < COUNT(files); i++) touch(dir, files[i]);
    /* the stock Kindle reader's layout: a folder per family */
    char sub[600];
    snprintf(sub, sizeof sub, "%s/EB Garamond", dir);
    mkdir(sub, 0755);
    touch(sub, "EBGaramond[wght].ttf");
    touch(sub, "EBGaramond-Italic[wght].ttf");
    touch(sub, "OFL.txt");
    font_families_scan(dir);

    check(nfonts == 8, "Book's own, Serif, Inter, EB Garamond, Gentium, Lexend, Literata, Lora");
    check(!strcmp(fonts[0].name, "Book's own") && !strcmp(fonts[1].name, "Serif") && !strcmp(fonts[2].name, "Inter"),
          "the built-in choices come first");
    check(family("EB Garamond") == 3 && family("Gentium") == 4 && family("Lexend") == 5 && family("Literata") == 6 &&
              family("Lora") == 7,
          "the drive's families by name");
    const font_family *eb = &fonts[family("EB Garamond")], *lora = &fonts[family("Lora")];
    check(ends(font_file(eb, REGULAR), "/EB Garamond/EBGaramond[wght].ttf") &&
              ends(font_file(eb, ITALIC), "/EB Garamond/EBGaramond-Italic[wght].ttf"),
          "a folder is one family named after it");
    check(ends(font_file(lora, REGULAR), "/Lora[wght].ttf") && ends(font_file(lora, BOLD_ITALIC), "/Lora-Italic[wght].ttf"),
          "a variable font's axes are not part of its name");
    const font_family *lit = &fonts[family("Literata")], *inter = &fonts[2], *lex = &fonts[family("Lexend")];
    check(ends(font_file(lit, BOLD), "/Literata-Bold.ttf"), "Bold wins over SemiBold");
    font_add(dir, "Literata-SemiBold.ttf", 0); /* readdir's order is not fixed, so both orders again */
    check(ends(font_file(lit, BOLD), "/Literata-Bold.ttf"), "SemiBold after Bold keeps Bold");
    font_add(dir, "Merri-SemiBold.ttf", 0);
    font_add(dir, "Merri-Bold.ttf", 0);
    check(ends(font_file(&fonts[family("Merri")], BOLD), "/Merri-Bold.ttf"), "Bold after SemiBold replaces it");
    check(ends(font_file(lit, ITALIC), "/Literata-Italic.otf"), "OTF files count");
    check(ends(font_file(lit, BOLD_ITALIC), "/Literata-Bold.ttf"), "no bold italic: the bold");
    check(ends(font_file(inter, BOLD), "/Inter-SemiBold.ttf"), "Inter's bold is its SemiBold");
    check(ends(font_file(lex, BOLD), "/Lexend-Light.ttf"), "a single Light file serves every style");
    check(ends(font_file(&fonts[family("Gentium")], REGULAR), "/Gentium.TTF"), "a file without a dash is regular");
    check(!font_file(&fonts[1], REGULAR), "Serif has no file");

    check(!strcmp(css(), "@page { margin: 60px 60px !important; }\n"), "the defaults add only the Normal margins, in pixels");
    style.font = family("Literata");
    style.spacing = 3;
    style.margins = 0;
    char *c = css();
    check(strstr(c, "font-weight: bold; font-style: italic; src: url(\"") && strstr(c, "/Literata-Bold.ttf\"); }"),
          "a font face for each style");
    check(strstr(c, "* { font-family: inkwell-text !important; }") != 0, "the font replaces the book's");
    check(strstr(c, "pre, code, tt, kbd, samp { font-family: monospace !important; }") != 0, "code stays monospace");
    check(strstr(c, "line-height: 1.6 !important") != 0, "line spacing");
    check(strstr(c, "@page { margin: 36px 30px !important; }") != 0, "narrow margins");
    check(!strstr(c, "text-align"), "Book's own alignment adds no rule");
    style.justify = 1;
    check(strstr(css(), "p { text-align: justify !important; }") != 0, "Justify On overrides the book");
    style.justify = 0;
    style.font = 1;
    c = css();
    check(!strstr(c, "@font-face") && strstr(c, "font-family: serif !important"), "Serif uses MuPDF's own");

    char conf[600];
    snprintf(conf, sizeof conf, "%s/settings.txt", dir);
    FILE *f = fopen(conf, "w");
    fputs("font Literata\nspacing 9\nmargins 2\njustify 1\nweight 1\nflash 4\nbogus\n", f);
    fclose(f);
    style.font = style.spacing = style.weight = style.flash = 0;
    style.margins = 1;
    settings_load(conf);
    check(style.font == family("Literata"), "the font by name");
    check(style.spacing == 0, "a value out of range keeps the default");
    check(style.margins == 2 && style.justify == 1 && style.weight == 1, "margins, justify and weight");
    check(FLASHES[style.flash] == 4 && flash_pages == 4 && flash_every() == 4, "the page flash overrides display.conf");
    check(EMS[style.size] == 30 && style.turn == 0 && COMIC_VIEWS[style.comic].mode == 2,
          "an older file without em, turn or comic starts books as before: 30, upright, Panels");

    f = fopen(conf, "w");
    fputs("em 38\nturn 2\ncomic 0\n", f);
    fclose(f);
    settings_load(conf);
    check(EMS[style.size] == 38 && style.turn == 2 && COMIC_VIEWS[style.comic].mode == 0, "new books' size, orientation, view");
    f = fopen(conf, "w");
    fputs("em 31\nturn 3\ncomic 1\n", f);
    fclose(f);
    settings_load(conf);
    check(EMS[style.size] == 38 && style.turn == 2 && style.comic == 1, "a size, orientation or view not on the list is ignored");

    f = fopen(conf, "w");
    fputs("font Gone\nflash 5\n", f);
    fclose(f);
    style.font = 0;
    settings_load(conf);
    check(style.font == 0, "a font that is gone keeps the book's own");
    check(FLASHES[style.flash] == 4, "an interval not on the list is ignored");

    check(DICT_SIZES[style.dict_size] == 30 && style.dict_font == 0, "the dictionary card starts at 30 in Inter, as before");
    f = fopen(conf, "w");
    fputs("dict_size 44\ndict_font Lora\n", f);
    fclose(f);
    settings_load(conf);
    check(DICT_SIZES[style.dict_size] == 44 && DICT_FONT0 + style.dict_font == family("Lora"), "the card's size and font");
    f = fopen(conf, "w");
    fputs("dict_size 31\ndict_font Serif\n", f);
    fclose(f);
    settings_load(conf);
    check(DICT_SIZES[style.dict_size] == 44 && DICT_FONT0 + style.dict_font == family("Lora"),
          "a card size not on the list, or a font without a file, is ignored");

    if (argc > 2) {
        font face = {.file = argv[2]};
        check(use(&face)->loaded && face.mapped_size > 0, "absolute font path is mapped");
        const glyph *g = glyph_get(&face, 38, 'A');
        check(g->bm && g->f == &face, "card glyph is cached");
        font_release(&face);
        check(!face.loaded && !face.mapped_size && !g->bm, "releasing a font discards its mapping and glyphs");
    }

    ink_set(WEIGHTS[2].gamma);
    check(ink[0] == 0 && ink[255] == 255 && ink[128] < 128 && ink[200] < 200, "weight darkens greys, not paper or ink");

    printf("PASS book style: %u checks\n", checks);
    return 0;
}
