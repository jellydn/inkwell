/* highlightui.h: marking passages in Books. After the half-second hold
 * on a word, a drag stretches the selection to the word under the finger.
 * A lift on the first word looks it up as before; a lift after a stretch
 * offers Highlight, Note and Look up. Highlights are shaded grey on the
 * page, with a dot after those that have a note. Highlights in the menu
 * lists them, to go to one, edit its note or delete it, and exports every
 * book's to Inkwell Clippings.txt in documents.
 * Part of books.c: include it there after look_up(). It uses the open
 * book (bk), the page's words, pick() and the book's state path. */
#ifndef HIGHLIGHTUI_H
#define HIGHLIGHTUI_H

#define CLIPPINGS DOCS "/Inkwell Clippings.txt"

static page_tokens page_toks;

static void notes_load(void) {
    char p[600];
    state_path(bk.path, ".notes", p, sizeof p);
    hl_load(p);
}

static void notes_save(void) {
    char p[600];
    mkdir(STATE_DIR, 0755);
    state_path(bk.path, ".notes", p, sizeof p);
    if (hl_save(p, bk.title, bk.author)) toast("The highlights could not be saved.");
}

static int in_sel(selection s, int k) { return k >= s.first && k <= s.last; }

/* Shows now in place of was: only the words that change are inverted and
 * refreshed. */
static void show_selection(selection was, selection now) {
    int empty = was.last < was.first;
    int lo = empty || now.first < was.first ? now.first : was.first, hi = empty || now.last > was.last ? now.last : was.last;
    for (int k = lo; k <= hi; k++) {
        if (in_sel(was, k) == in_sel(now, k)) continue;
        rect r = words.w[k].r;
        invert(r.x, r.y, r.w, r.h);
        refresh(r.x, r.y, r.w, r.h, WF_A2, 0, 0);
    }
}

/* The finger rests on word anchor, which turns black, and a drag stretches
 * the selection from it to the word under the finger. Returns when the
 * finger lifts: 1 when it went to another word on the way, 0 when it
 * stayed on the first. */
static int drag_selection(int anchor, selection *out) {
    const selection a = word_selection(&words, anchor);
    selection s = a;
    int stretched = 0;
    show_selection((selection){0, -1}, s);
    want_moves = coalesce_moves = 1;
    for (event e; (e = input_wait(-1)).type != EV_TAP;) {
        int j = e.type == EV_MOVE ? word_at(&words, e.x, e.y) : -1;
        if (j < 0) continue;
        selection b = word_selection(&words, j), now = {a.first < b.first ? a.first : b.first, a.last > b.last ? a.last : b.last};
        stretched |= b.first != a.first;
        show_selection(s, now);
        s = now;
    }
    want_moves = coalesce_moves = 0;
    *out = s;
    return stretched;
}

/* Shades the highlights on the page grey, with the gaps between words on
 * a line, and puts a dot after one that has a note. */
static void paint_highlights(void) {
    int near = 0;
    for (int i = 0; i < nhls && !near; i++) near = hl_near(&hls[i], bk.page, bk.pages);
    if (bk.comic || !near) return;
    load_words();
    tokens_build(&words, &page_toks);
    for (int i = 0; i < nhls; i++) {
        selection s;
        if (!hl_find(&page_toks, words.n, &hls[i], bk.page, bk.pages, &s)) continue;
        for (int k = s.first; k <= s.last; k++) {
            rect r = words.w[k].r;
            if (k < s.last && words.w[k + 1].line == words.w[k].line && words.w[k + 1].r.x > r.x) r.w = words.w[k + 1].r.x - r.x;
            for (int y = r.y < 0 ? 0 : r.y; y < r.y + r.h && y < VIEW_H; y++)
                for (int x = r.x < 0 ? 0 : r.x; x < r.x + r.w && x < W; x++) fb[y * PITCH + x] = fb[y * PITCH + x] * 3 / 4;
        }
        rect last = words.w[s.last].r;
        if (hls[i].note[0]) disc(last.x + last.w + 6, last.y + 4, 6, BLACK);
    }
}

/* Asks for a note, starting from note. 1 when one was typed. */
static int ask_note(char *note) {
    return text_entry("Note", "Type a note for this passage.", note, HL_NOTE, 0);
}

/* The selection s, whose text is text, is on the page: a bar over the
 * other half offers Highlight, Note and Look up. A tap beside it cancels. */
static void passage_menu(selection s, const char *text) {
    static const char *const labels[] = {"Highlight", "Note", "Look up"};
    int at_top = words.w[s.last].r.y > VIEW_H / 2, h = 150, x = 24, w = W - 48, y = at_top ? 24 : VIEW_H - h - 24;
    int bw = (w - 4 * 30) / 3, chosen = -1;
    rect b[3];
    rrect_fill(x + 8, y + 10, w, h, 28, 0x80);
    rrect_fill(x, y, w, h, 28, WHITE);
    rrect_line(x + 2, y + 2, w - 4, h - 4, 26, 4, BLACK);
    for (int i = 0; i < 3; i++) {
        b[i] = (rect){x + 30 + i * (bw + 30), y + 28, bw, 94};
        pill(b[i], labels[i], 0);
    }
    refresh(x, y, w + 8, h + 10, WF_GC16, 0, 0);
    for (;;) {
        event e = input_wait(-1);
        if (e.type == EV_POWER) { sleep_now(); continue; }
        if (e.type == EV_DOWN) { for (int i = 0; i < 3; i++) if (hit(b[i], e.x, e.y)) press_on(b[i]); continue; }
        if (e.type != EV_TAP) continue;
        for (int i = 0; i < 3; i++) if (hit(b[i], e.x, e.y)) chosen = i;
        break;
    }
    press_forget();
    char note[HL_NOTE] = "";
    double pos = page_pos(bk.page, bk.pages, s.first, words.n);
    if (chosen == 2) { look_up(text, at_top, 0); return; }
    if (chosen == 0 || (chosen == 1 && ask_note(note) && note[0])) {
        if (hl_add(pos, text, note) < 0) toast("This book has as many highlights as it can keep.");
        else notes_save();
    }
    draw_page();
    flip();
}

/* ---- the list ------------------------------------------------------------------ */

static int wrap_y;
static void wrap_line(const char *line, int n, void *ctx) {
    char t[400];
    font *f = ctx;
    if (wrap_y > H - 260) return;
    snprintf(t, sizeof t, "%.*s", n, line);
    text(f, 36, MARGIN, wrap_y, t, BLACK);
    wrap_y += 52;
}

/* One highlight, with its note, and Go to, Note and Delete, which asks
 * again. Returns 1 for Go to, 0 for Back or once it is deleted. */
static int highlight_screen(int i) {
    const int bw = (W - 2 * MARGIN - 40) / 3;
    const rect go_b = {MARGIN, H - 130, bw, 96}, note_b = {MARGIN + bw + 20, H - 130, bw, 96}, del_b = {W - MARGIN - bw, H - 130, bw, 96};
    for (int sure = 0;;) {
        header("Highlight");
        wrap_y = LIST_Y + 20;
        text_wrap(&f_serif, 36, hls[i].text, W - 2 * MARGIN, wrap_line, &f_serif);
        if (hls[i].note[0]) {
            wrap_y += 30;
            fill(MARGIN, wrap_y, W - 2 * MARGIN, 2, 0xB0);
            wrap_y += 30;
            text_wrap(&f_ui, 36, hls[i].note, W - 2 * MARGIN, wrap_line, &f_ui);
        }
        pill(go_b, "Go to", 0);
        pill(note_b, hls[i].note[0] ? "Edit note" : "Add note", 0);
        pill(del_b, sure ? "Delete it?" : "Delete", sure);
        flip();
        for (int redraw = 0; !redraw;) {
            event e = input_wait(-1);
            if (e.type == EV_POWER) { sleep_now(); continue; }
            const rect *bs[] = {&back_btn, &go_b, &note_b, &del_b};
            if (e.type == EV_DOWN) { for (int k = 0; k < 4; k++) if (hit(*bs[k], e.x, e.y)) press_on(*bs[k]); continue; }
            if (e.type != EV_TAP) continue;
            press_forget();
            if (hit(back_btn, e.x, e.y)) return 0;
            if (hit(go_b, e.x, e.y)) return 1;
            if (hit(note_b, e.x, e.y)) {
                char note[HL_NOTE];
                snprintf(note, sizeof note, "%s", hls[i].note);
                if (ask_note(note)) { snprintf(hls[i].note, sizeof hls[i].note, "%s", note); hl_clean(hls[i].note); notes_save(); }
                redraw = 1;
            } else if (hit(del_b, e.x, e.y)) {
                if (sure) { hl_delete(i); notes_save(); return 0; }
                sure = redraw = 1;
            } else press_off();
        }
    }
}

/* The page highlight i is on now: its saved place, and for a book that
 * reflows, the nearest page around it where its words are. */
static int highlight_page(int i) {
    int est = (int)(hls[i].pos * bk.pages), was = bk.page, at = est, reach = (int)hl_reach(bk.pages);
    if (bk.reflow) toast("Finding the highlight...");
    for (int d = 0, found = 0; bk.reflow && d <= 2 * reach && !found; d++) {
        selection s;
        bk.page = est + (d % 2 ? (d + 1) / 2 : -d / 2); /* est, est + 1, est - 1, est + 2, ... */
        if (bk.page < 0 || bk.page >= bk.pages) continue;
        load_words();
        tokens_build(&words, &page_toks);
        found = hl_find(&page_toks, words.n, &hls[i], bk.page, bk.pages, &s);
        if (found) at = bk.page;
    }
    bk.page = was;
    return at < 0 ? 0 : at >= bk.pages ? bk.pages - 1 : at;
}

/* The book's highlights, after a row that exports every book's. Returns
 * the page to go to, or -1. */
static int show_highlights(void) {
    static item it[HL_MAX + 1];
    for (;;) {
        int n = 0;
        if (nhls) it[n++] = (item){"Export to Inkwell Clippings.txt", "", -1, 0};
        for (int i = 0; i < nhls; i++, n++) {
            it[n] = (item){"", "", i, 1};
            snprintf(it[n].label, sizeof it[n].label, "%s", hls[i].text);
            snprintf(it[n].sub, sizeof it[n].sub, "%spage %d", hls[i].note[0] ? "note  " : "", (int)(hls[i].pos * bk.pages) + 1);
        }
        int k = pick("Highlights", it, n, "No highlights yet. Hold a word, drag over a passage and lift.", -1);
        if (k < 0) return -1;
        if (it[k].value < 0) {
            toast(clippings_export(STATE_DIR, CLIPPINGS) ? "The export failed." : "Saved as Inkwell Clippings.txt in documents.");
            sleep(2);
        } else if (highlight_screen(it[k].value)) {
            return highlight_page(it[k].value);
        }
    }
}

#endif
