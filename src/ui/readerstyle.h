/* readerstyle.h: Books' text and display settings, the same for every
 * book. Font, line spacing and margins go to MuPDF as CSS in STYLE_CSS,
 * which Books passes to render.js on open. The weight is a grey curve
 * applied as a page is drawn, and the page flash sets eink.h's
 * flash_pages. The defaults add only the Normal margins. Font size, orientation and comic view are only where a
 * new book starts. Include it once, after ui.h, with STATE_DIR defined. */
#ifndef READERSTYLE_H
#define READERSTYLE_H
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <strings.h>

#define SETTINGS STATE_DIR "/settings.txt"
#define STYLE_CSS "/tmp/inkwell.css"
#define READER_FONTS "/mnt/us/fonts"
#define INKWELL_FONTS "/usr/share/fonts/inkwell"

/* A font family has a file for each of its styles that it comes with.
 * MuPDF fakes the bold or italic of a style that has to borrow a file. */
enum { REGULAR, BOLD, ITALIC, BOLD_ITALIC };
static const char *const STYLE_NAMES[] = {"regular", "bold", "italic", "bolditalic"};
typedef struct { char name[64], file[4][300]; } font_family;
static font_family fonts[32];
static int nfonts;

static const char *const SPACINGS[] = {"Book's own", "1.2", "1.4", "1.6", "1.8"};
/* In pixels, as Books lays a book out in screen pixels, so a margin stays
 * the same at every font size. MuPDF's own, 3em 2em, grew with the text:
 * 132 and 88 pixels at size 44. Top and bottom are a little less than the
 * sides, as the footer is below the page. */
static const struct { const char *name, *css; } MARGINS[] = {
    {"Narrow", "@page { margin: 36px 30px !important; }\n"},
    {"Normal", "@page { margin: 60px 60px !important; }\n"},
    {"Wide", "@page { margin: 90px 110px !important; }\n"},
};
/* Book's own keeps the book's alignment; render.js only asks for justified
 * paragraphs where the book does not say. */
static const char *const JUSTIFY[] = {"Book's own", "On"};
static const struct { const char *name; float gamma; } WEIGHTS[] = {{"Normal", 1}, {"Dark", 1.4f}, {"Darker", 1.8f}};
static const int FLASHES[] = {0, 1, 2, 3, 4, 6, 8, 12, 16}; /* 0 is display.conf's interval */
static const int EMS[] = {20, 24, 27, 30, 34, 38, 44, 52};
/* Orientation, in the order of eink.h's UPRIGHT, TURNED_RIGHT and TURNED_LEFT. */
static const char *const TURNS[] = {"Upright", "Turned right", "Turned left"};
/* How a new comic opens, and the view mode each choice gives the book. */
static const struct { const char *name; int mode; } COMIC_VIEWS[] = {{"Panels", 2}, {"Whole page", 0}};
#define COUNT(a) (int)(sizeof a / sizeof *a)
#define NEMS COUNT(EMS)
/* The dictionary card's text size. Its font is a family from fonts, from
 * DICT_FONT0 on: Inter, then the downloaded ones, as Book's own and Serif
 * have no file for the card to draw with. */
static const int DICT_SIZES[] = {26, 30, 34, 38, 44, 52};
#define DICT_FONT0 2

/* size, turn and comic are what a book gets the first time it opens; after
 * that it keeps its own. size 3 is 30, Books' size before these settings,
 * and dict_size 1 is 30 in Inter, the card's text before them. */
static struct { int font, spacing, margins, justify, weight, flash, size, turn, comic, dict_size, dict_font; } style = {
    0, 0, 1, 0, 0, 0, 3, 0, 0, 1, 0};

/* Adds a font file to a family: the one named, or else the name before the
 * first dash. The style is what follows the dash, so Literata-BoldItalic.ttf
 * is Literata in bold italic. The axes of a variable font, such as
 * [opsz,wght] in Literata-Italic[opsz,wght].ttf, are not part of either. A
 * style named exactly takes the place of a near one, such as SemiBold for
 * bold or Light for regular. */
static void font_add(const char *dir, const char *file, const char *family) {
    const char *dot = strrchr(file, '.'), *end = file + strcspn(file, "-[.");
    if (!dot || (strcasecmp(dot, ".ttf") && strcasecmp(dot, ".otf")) || strchr(dir, '"') || strchr(file, '"')) return;
    char name[64], st[64];
    int n = 0;
    snprintf(name, sizeof name, "%.*s", (int)(end - file), file);
    if (family) snprintf(name, sizeof name, "%s", family);
    for (const char *c = end + (*end == '-'); c < dot && *c != '[' && n < (int)sizeof st - 1; c++) st[n++] = (char)tolower((unsigned char)*c);
    st[n] = 0;
    if (!name[0]) return;
    int slot = (strstr(st, "bold") ? BOLD : REGULAR) | (strstr(st, "italic") || strstr(st, "oblique") ? ITALIC : 0);
    int exact = !strcmp(st, STYLE_NAMES[slot]) || (slot == REGULAR && !n);
    font_family *f = fonts;
    while (f < fonts + nfonts && strcmp(f->name, name)) f++;
    if (f == fonts + nfonts) {
        if (nfonts == COUNT(fonts)) return;
        snprintf(f->name, sizeof f->name, "%s", name);
        nfonts++;
    }
    if (!f->file[slot][0] || exact) snprintf(f->file[slot], sizeof f->file[slot], "%s/%s", dir, file);
}

/* The file for a style, or the nearest one the family has: the same
 * weight upright, then the same slant, then any. */
static const char *font_file(const font_family *f, int slot) {
    const int near[] = {slot, slot & BOLD, slot & ITALIC, REGULAR, BOLD, ITALIC, BOLD_ITALIC};
    for (int i = 0; i < COUNT(near); i++) if (f->file[near[i]][0]) return f->file[near[i]];
    return 0;
}

static int family_cmp(const void *a, const void *b) {
    return strcasecmp(((const font_family *)a)->name, ((const font_family *)b)->name);
}

/* The fonts to pick from: the book's own, MuPDF's serif, Inkwell's Inter,
 * then each family in dir, by name. A folder in dir is one family named
 * after it, as the stock Kindle reader keeps its fonts in /mnt/us/fonts. */
static void font_families_scan(const char *dir) {
    memset(fonts, 0, sizeof fonts);
    nfonts = 2;
    snprintf(fonts[0].name, sizeof fonts[0].name, "Book's own");
    snprintf(fonts[1].name, sizeof fonts[1].name, "Serif"); /* no file: MuPDF's own */
    font_add(INKWELL_FONTS, "Inter-Regular.ttf", 0);
    font_add(INKWELL_FONTS, "Inter-SemiBold.ttf", 0);
    int first = nfonts;
    DIR *d = opendir(dir);
    struct dirent *de;
    while (d && (de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char sub[300];
        snprintf(sub, sizeof sub, "%s/%s", dir, de->d_name);
        DIR *fd = opendir(sub);
        struct dirent *fe;
        if (!fd) font_add(dir, de->d_name, 0);
        while (fd && (fe = readdir(fd))) if (fe->d_name[0] != '.') font_add(sub, fe->d_name, de->d_name);
        if (fd) closedir(fd);
    }
    if (d) closedir(d);
    qsort(fonts + first, nfonts - first, sizeof *fonts, family_cmp);
}

static void style_css(FILE *f) {
    const font_family *ff = &fonts[style.font];
    if (style.font) {
        int own = font_file(ff, REGULAR) != 0; /* Serif has no file */
        for (int s = 0; own && s < 4; s++)
            fprintf(f, "@font-face { font-family: inkwell-text; font-weight: %s; font-style: %s; src: url(\"%s\"); }\n",
                    s & BOLD ? "bold" : "normal", s & ITALIC ? "italic" : "normal", font_file(ff, s));
        fprintf(f, "* { font-family: %s !important; }\npre, code, tt, kbd, samp { font-family: monospace !important; }\n",
                own ? "inkwell-text" : "serif");
    }
    if (style.spacing) fprintf(f, "* { line-height: %s !important; }\n", SPACINGS[style.spacing]);
    fputs(MARGINS[style.margins].css, f);
    if (style.justify) fputs("p { text-align: justify !important; }\n", f);
}

/* Writes the style for render.js and says where it is, or "" for none. */
static const char *style_file(void) {
    FILE *f = fopen(STYLE_CSS, "w");
    if (!f) return "";
    style_css(f);
    return fclose(f) ? "" : STYLE_CSS;
}

static void settings_save(void) {
    mkdir(STATE_DIR, 0755);
    FILE *f = save_begin(SETTINGS);
    if (!f) return;
    fprintf(f, "font %s\nspacing %d\nmargins %d\njustify %d\nweight %d\nflash %d\nem %d\nturn %d\ncomic %d\ndict_size %d\ndict_font %s\n",
            fonts[style.font].name, style.spacing, style.margins, style.justify, style.weight, FLASHES[style.flash], EMS[style.size], style.turn,
            COMIC_VIEWS[style.comic].mode, DICT_SIZES[style.dict_size], fonts[DICT_FONT0 + style.dict_font].name);
    save_end(f, SETTINGS, 0);
}

/* Reads the settings, after font_families_scan. A font that is gone, or a
 * value out of range, keeps the first choice. */
static void settings_load(const char *path) {
    char line[200];
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        char *v = strchr(line, ' ');
        if (!v) continue;
        *v++ = 0;
        int k = atoi(v);
        if (!strcmp(line, "font")) { for (int i = 0; i < nfonts; i++) if (!strcmp(fonts[i].name, v)) style.font = i; }
        else if (!strcmp(line, "spacing") && k >= 0 && k < COUNT(SPACINGS)) style.spacing = k;
        else if (!strcmp(line, "margins") && k >= 0 && k < COUNT(MARGINS)) style.margins = k;
        else if (!strcmp(line, "justify") && k >= 0 && k < COUNT(JUSTIFY)) style.justify = k;
        else if (!strcmp(line, "weight") && k >= 0 && k < COUNT(WEIGHTS)) style.weight = k;
        else if (!strcmp(line, "flash")) { for (int i = 0; i < COUNT(FLASHES); i++) if (FLASHES[i] == k) style.flash = i; }
        else if (!strcmp(line, "em")) { for (int i = 0; i < NEMS; i++) if (EMS[i] == k) style.size = i; }
        else if (!strcmp(line, "turn") && k >= 0 && k < COUNT(TURNS)) style.turn = k;
        else if (!strcmp(line, "comic")) { for (int i = 0; i < COUNT(COMIC_VIEWS); i++) if (COMIC_VIEWS[i].mode == k) style.comic = i; }
        else if (!strcmp(line, "dict_size")) { for (int i = 0; i < COUNT(DICT_SIZES); i++) if (DICT_SIZES[i] == k) style.dict_size = i; }
        else if (!strcmp(line, "dict_font")) { for (int i = DICT_FONT0; i < nfonts; i++) if (!strcmp(fonts[i].name, v)) style.dict_font = i - DICT_FONT0; }
    }
    if (f) fclose(f);
    flash_pages = FLASHES[style.flash];
}

/* The Weight setting: a curve that darkens the greys at the edges of
 * letters, which makes thin type thicker on the panel. White paper and
 * black ink stay as they are. */
static unsigned char ink[256];
static void ink_set(float gamma) {
    for (int v = 0; v < 256; v++) ink[v] = (unsigned char)(255 * powf(v / 255.0f, gamma) + 0.5f);
}

#endif
