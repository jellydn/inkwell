/* lookup.h: the dictionary card in Books. It lies over the top or the
 * bottom of the page and shows the word, the dictionary and the entry.
 * More shows the rest of a long entry and then the next dictionary's,
 * Look up asks for a word to type, a finger held on a word in the entry
 * looks that word up in the same card, and a tap beside the card closes it.
 * With no dictionary yet, Download fetches WordNet over Wi-Fi.
 * The text size and font are Card text's, in readerstyle.h.
 * Needs ui.h, readerstyle.h and stardict.h. */
#ifndef LOOKUP_H
#define LOOKUP_H

#define CARD_LINES_MAX 800
#define HOLD_MS 500 /* how long a finger rests on a word to look it up, on the page or the card */
enum { CARD_CLOSED, CARD_TYPE };

/* Free StarDict dictionaries Books can download, from KOReader's list
 * (frontend/ui/data/dictionaries.lua): name, size, archive, its SHA-256
 * and the folder it unpacks to. The first, WordNet 1.7, is what the card
 * offers when there are no dictionaries yet. Each is checked against its
 * SHA-256 before it is unpacked, so one the source changes stops
 * downloading until its line here is updated. */
static const struct { const char *name, *size, *url, *sha256, *folder; } DICT_GET[] = {
    {"WordNet 1.7 (English)", "10 MB",
     "https://gitlab.com/avsej/dicts-stardict-form-xdxf/raw/d636cc5e8d4a47e22ac7466f4af6d435a8a3f650/001/stardict-comn_dictd03_wn-2.4.2.tar.gz",
     "f7570f98c18214d73210f67aba9b3daa1555ef74a10c02b42c2286a24292140c", "stardict-comn_dictd03_wn-2.4.2"},
    {"Open English WordNet 2026", "9 MB",
     "https://github.com/globalwordnet/english-wordnet/releases/download/2026-edition/english-wordnet-2026-plus-stardict.zip",
     "6bee2d6a633cb10b52b0331c58a26c2b9c9a279373aa64b8b5cc90c8d438a425", "english-wordnet-2026-plus-stardict"},
    {"GNU Collaborative Dictionary of English", "15 MB", "https://build.koreader.rocks/download/dict/gcide.tar.gz",
     "be3c1293e3ebcd9bfbfea24b0a73381def27be665dec4c23c03896d4b42ab7f1", "gcide"},
    {"Online Etymology Dictionary", "6 MB",
     "https://gitlab.com/koreader/stardict-dictionaries/uploads/ce281fd8b5e83751d5c7b82d1e07a663/etymonline.tar.gz",
     "e1aaf29fda77dafff4d171cf9bb136ce5f688c23cded3669e9ae85e6591d32da", "etymonline"},
    {"English Idioms", "1 MB",
     "https://gitlab.com/avsej/dicts-stardict-form-xdxf/raw/d636cc5e8d4a47e22ac7466f4af6d435a8a3f650/002c/stardict-comn_sdict05_idioms_eng_eng-2.4.2.tar.gz",
     "0d7c7aecd0abaf023c537067b90f253dc210360dffde2191710772d9b8474df4", "stardict-idioms_eng_eng-2.4.2"},
    {"English-Vietnamese", "13 MB", "https://khoicandev.github.io/ovdp-mirror/en-vi.tar.gz",
     "0d85c3317efcbdad18988887aacee31ff24ca32afad3205ab158bef1c21f1e2a", "en-vi"},
    {"Vietnamese-English", "2 MB", "https://khoicandev.github.io/ovdp-mirror/vi-en.tar.gz",
     "627c33d2d3526e9ba0afc4331e15b654507d1b61b31b0630f56b935ea8bcdf4b", "vi-en"},
    {"Vietnamese-English Wiktionary", "1 MB",
     "https://github.com/Vuizur/Wiktionary-Dictionaries/raw/master/Vietnamese-English%20Wiktionary%20dictionary%20stardict.tar.gz",
     "fc5ea9c7c5d1ff51c3d28966bd230e1e78f02cf241c4fa290da1a5ae42230e42", "Vietnamese-English Wiktionary dictionary stardict"},
    {"Japanese-English Wiktionary", "6 MB",
     "https://github.com/Vuizur/Wiktionary-Dictionaries/raw/master/Japanese-English%20Wiktionary%20dictionary%20stardict.tar.gz",
     "041339f3f772d8d25afdd94ddfbff3a6c7b800f031bd73bb007fff26fff9b00d", "Japanese-English Wiktionary dictionary stardict"},
    {"Japanese-Vietnamese", "12 MB", "https://khoicandev.github.io/ovdp-mirror/ja-vi.tar.gz",
     "2bd6d7654fd5a12ee31d74404111bc9566abaffe0de42098008673cd87149948", "ja-vi"},
};
#define DOWNLOAD_DIR "/mnt/us/documents/dictionaries"

/* Runs script with sh, its arguments as $1..., and waits. With size set,
 * such as "6 MB", a toast shows how much of DOWNLOAD_DIR/.get/part has
 * arrived, short enough to fit.
 * Taps made meanwhile are dropped, so they do not act on the screen after
 * it. 0 when it worked. */
static int dict_sh(const char *script, const char *a, const char *b, const char *c, const char *d, const char *size) {
    pid_t pid = fork();
    if (pid == 0) {
        int null = open("/dev/null", O_WRONLY);
        dup2(null, 1);
        dup2(null, 2);
        execl("/bin/sh", "sh", "-c", script, "sh", a, b, c, d, (char *)0);
        _exit(127);
    }
    if (pid < 0) return -1;
    int st = 0;
    long shown = -1;
    for (pid_t r; (r = waitpid(pid, &st, WNOHANG)) != pid;) {
        if (r < 0 && errno != EINTR) return -1;
        struct stat sb;
        long kb = stat(DOWNLOAD_DIR "/.get/part", &sb) ? 0 : (long)(sb.st_size / 1024);
        if (size && kb / 200 != shown) {
            char msg[80];
            shown = kb / 200;
            if (kb >= 200) snprintf(msg, sizeof msg, "Downloading %.1f of %s", kb / 1024.0, size);
            else snprintf(msg, sizeof msg, "Downloading...");
            toast(msg);
        }
        usleep(300000);
    }
    input_drain();
    return WIFEXITED(st) && WEXITSTATUS(st) == 0 ? 0 : -1;
}

/* Downloads DICT_GET[k] into DOWNLOAD_DIR. It unpacks in a hidden folder,
 * which dicts_scan skips, and only its own folder moves into place. Its
 * .ifo then takes the list's name, as some are named like "star_vietanh".
 * 0 when it worked. */
static int dict_download(int k, const char *size) {
    static const char script[] =
        "mkdir -p " DOWNLOAD_DIR " && cd " DOWNLOAD_DIR " && rm -rf .get && mkdir .get && cd .get && "
        "curl -sfL --proto =https --proto-redir =https --max-time 600 -o part \"$1\" && echo \"$2  part\" | sha256sum -c - && "
        "python3 -c 'import tarfile, zipfile; "
        "z=zipfile.ZipFile(\"part\") if zipfile.is_zipfile(\"part\") else None; "
        "t=None if z else tarfile.open(\"part\"); "
        "assert z or all(m.isfile() or m.isdir() for m in t.getmembers()); "
        "z.extractall() if z else t.extractall(filter=\"data\")' && "
        "[ -d \"$3\" ] && sed -i \"s/^bookname=.*/bookname=$4/\" \"$3\"/*.ifo && "
        "[ ! -e \"../$3\" ] && mv \"$3\" ..; s=$?; cd .. && rm -rf .get; sync; exit $s";
    return dict_sh(script, DICT_GET[k].url, DICT_GET[k].sha256, DICT_GET[k].folder, DICT_GET[k].name, size);
}

static int dict_installed(int k) {
    char p[300];
    struct stat st;
    snprintf(p, sizeof p, DOWNLOAD_DIR "/%s", DICT_GET[k].folder);
    return !stat(p, &st) && S_ISDIR(st.st_mode);
}

static void dict_remove(int k) {
    dict_sh("cd " DOWNLOAD_DIR " && rm -rf \"$1\" && sync", DICT_GET[k].folder, "", "", "", 0);
}

/* The card's font: Inter, or the regular file of a family in fonts. A
 * change of file drops its glyphs from the cache, which knows a font only
 * by its address. */
static font f_card;
static char card_file[300];
static font *card_font(void) {
    const char *file = style.dict_font ? font_file(&fonts[DICT_FONT0 + style.dict_font], REGULAR) : 0;
    if (!file) {
        if (card_file[0]) {
            font_release(&f_card);
            card_file[0] = 0;
        }
        return &f_ui;
    }
    if (strcmp(card_file, file)) {
        font_release(&f_card);
        snprintf(card_file, sizeof card_file, "%s", file);
        f_card = (font){.file = card_file};
    }
    return &f_card;
}

typedef struct { const char *start; int len; } card_line;
static card_line card_lines[CARD_LINES_MAX];
static int card_nlines;

static void card_add_line(const char *line, int n, void *ctx) {
    (void)ctx;
    if (card_nlines < CARD_LINES_MAX) card_lines[card_nlines++] = (card_line){line, n};
}

/* The word in line under dx, the distance from the line's left edge, as a
 * dictionary writes it, or "" for none. Words are what the spaces split. */
static void card_word_at(font *f, int px, const char *line, int dx, char *out, int n) {
    char part[400];
    out[0] = 0;
    for (int s = 0, e; line[s]; s = e) {
        while (line[s] == ' ') s++;
        for (e = s; line[e] && line[e] != ' '; e++) {}
        if (e == s) break;
        snprintf(part, sizeof part, "%.*s", s, line);
        int x0 = text_width(f, px, part);
        snprintf(part, sizeof part, "%.*s", e, line);
        if (dx >= x0 - 8 && dx < text_width(f, px, part) + 8) {
            snprintf(part, sizeof part, "%.*s", e - s, line + s);
            dict_clean_word(part, out, n);
            return;
        }
    }
}

/* Shows the entries for word in a card at the top or bottom of the page,
 * which is view_h high, and waits. whole refreshes the whole screen with
 * the card, for when the page under it is not on the screen yet. Returns
 * CARD_TYPE when Look up is tapped, CARD_CLOSED when the card is closed;
 * the caller draws the page again. A word held in the entry takes word's
 * place, which is WORD_MAX long, so Look up starts from it. */
static int lookup_card(char *word, int at_top, int view_h, int whole) {
    definition defs[DICT_MAX];
    char title[WORD_MAX * 2], line[400];
    int ndefs = dict_lookup(word, defs, DICT_MAX), shown = 0, top = 0;
    int h = view_h * 45 / 100, x = 24, w = W - 48, y = at_top ? 24 : view_h - h - 24;
    const rect card = {x, y, w + 8, h + 10}; /* with its shadow */
    const rect type_b = {x + 30, y + h - 110, 240, 84}, more_b = {x + w - 270, y + h - 110, 240, 84};
    font *body_f = card_font();
    int px = DICT_SIZES[style.dict_size], line_h = px * 7 / 5; /* 30 and 42 before Card text */
    int body_y = y + 124, per = (type_b.y - 12 - body_y) / line_h, more = 0, downloading = 0;
    const char *none = dicts_load() ? "This word is not in your dictionaries."
                                    : "No dictionaries yet. Tap Download for WordNet, an English dictionary (10 MB, over "
                                      "Wi-Fi), or copy a StarDict dictionary (its .ifo, .idx and .dict or .dict.dz files) "
                                      "into a dictionaries folder in documents.";
    for (int layout = 1;; ) {
        if (layout) {
            card_nlines = 0;
            text_wrap(body_f, px, ndefs ? defs[shown].text : none, w - 72, card_add_line, 0);
            layout = 0;
        }
        int can_download = !dicts_load() && !downloading;
        more = top + per < card_nlines || ndefs > 1 || can_download;
        rrect_fill(x + 8, y + 10, w, h, 28, 0x80);
        rrect_fill(x, y, w, h, 28, WHITE);
        rrect_line(x + 2, y + 2, w - 4, h - 4, 26, 4, BLACK);
        const char *dict = ndefs ? defs[shown].dict : "";
        int dict_w = dict[0] ? text_width(&f_ui, 26, dict) + 30 : 0;
        if (dict_w > w / 2) dict_w = w / 2;
        if (ndefs) snprintf(line, sizeof line, "%s", defs[shown].head);
        else dict_clean_word(word, line, sizeof line);
        text_fit(&f_ui_bold, 44, line, w - 72 - dict_w, title, sizeof title);
        text(&f_ui_bold, 44, x + 36, y + 34, title, BLACK);
        text_fit(&f_ui, 26, dict, dict_w - 30, line, sizeof line);
        text_right(&f_ui, 26, x + w - 36, y + 48, line, 0x50);
        fill(x + 36, y + 104, w - 72, 2, 0xB0);
        for (int i = 0; i < per && top + i < card_nlines; i++) {
            snprintf(line, sizeof line, "%.*s", card_lines[top + i].len, card_lines[top + i].start);
            text(body_f, px, x + 36, body_y + i * line_h, line, BLACK);
        }
        pill(type_b, "Look up", 0);
        if (more) pill(more_b, can_download ? "Download" : "More", 0);
        if (whole) refresh(0, 0, W, H, WF_GC16, 0, 0);
        else refresh(card.x, card.y, card.w, card.h, WF_GC16, 0, 0);
        whole = 0;
        if (downloading) { /* the card says so while it runs */
            int failed = dict_download(0, 0);
            dicts_forget();
            ndefs = dict_lookup(word, defs, DICT_MAX);
            none = failed ? "The download failed. Is Wi-Fi on?" : "This word is not in your dictionaries.";
            downloading = 0;
            layout = 1;
            continue;
        }
        for (int redraw = 0; !redraw;) {
            event e = input_wait(-1);
            if (e.type == EV_POWER) { sleep_now(); continue; }
            if (e.type == EV_DOWN && ndefs && e.y >= body_y && e.y < body_y + per * line_h && hit(card, e.x, e.y)) {
                event next = input_wait(HOLD_MS);
                int li = top + (e.y - body_y) / line_h;
                char held[WORD_MAX] = "";
                if (next.type == EV_NONE && li < card_nlines) {
                    snprintf(line, sizeof line, "%.*s", card_lines[li].len, card_lines[li].start);
                    card_word_at(body_f, px, line, e.x - x - 36, held, sizeof held);
                }
                if (!held[0]) { /* a tap on the entry, which does nothing, or no word there */
                    if (next.type == EV_POWER) sleep_now();
                    continue;
                }
                /* Cancel the hold if power is pressed before the finger lifts. */
                while (next.type != EV_TAP && next.type != EV_POWER) next = input_wait(-1);
                if (next.type == EV_POWER) { sleep_now(); continue; }
                definitions_free(defs, ndefs);
                snprintf(word, WORD_MAX, "%s", held);
                ndefs = dict_lookup(word, defs, DICT_MAX);
                shown = top = 0;
                layout = redraw = 1;
                continue;
            }
            if (e.type == EV_DOWN) {
                if (hit(type_b, e.x, e.y)) press_on(type_b);
                else if (more && hit(more_b, e.x, e.y)) press_on(more_b);
                continue;
            }
            if (e.type != EV_TAP) continue;
            if (hit(type_b, e.x, e.y) || !hit(card, e.x, e.y)) {
                press_forget();
                definitions_free(defs, ndefs);
                return hit(type_b, e.x, e.y) ? CARD_TYPE : CARD_CLOSED;
            }
            if (more && hit(more_b, e.x, e.y)) {
                press_forget();
                if (can_download) { none = "Downloading WordNet (10 MB)..."; downloading = 1; top = 0; layout = 1; }
                else if (top + per < card_nlines) top += per;
                else { shown = (shown + 1) % (ndefs ? ndefs : 1); top = 0; layout = 1; }
                redraw = 1;
            } else {
                press_off();
            }
        }
    }
}

#endif
