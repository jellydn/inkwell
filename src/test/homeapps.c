/* Host regression test for the home screen's app list: up to MAX_APPS apps
 * read from /etc/own/apps and laid out inside the grid without overlapping,
 * and the list written back after a drag in its new order, with comments
 * and the apps past MAX_APPS kept. A list that inkwell-apps replaces while
 * home runs is read again; the list home writes itself is not. Usage: homeapps <scratch dir> */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static FILE *fixture_fopen(const char *, const char *);
static int fixture_rename(const char *, const char *);
static int fixture_stat(const char *, struct stat *);
#define fopen fixture_fopen
#define rename fixture_rename
#define stat(p, s) fixture_stat(p, s)
#define main home_main
#include "../ui/home.c"
#undef main
#undef stat
#undef rename
#undef fopen

static const char *dir;

/* /etc/own/... is the scratch dir's own/... */
static const char *moved(const char *path, char *out, size_t n) {
    if (strncmp(path, "/etc/own/", 9)) return path;
    snprintf(out, n, "%s/own/%s", dir, path + 9);
    return out;
}
static FILE *fixture_fopen(const char *path, const char *mode) {
    char p[600];
    return fopen(moved(path, p, sizeof p), mode);
}
static int fixture_rename(const char *from, const char *to) {
    char a[600], b[600];
    return rename(moved(from, a, sizeof a), moved(to, b, sizeof b));
}

static int fixture_stat(const char *path, struct stat *s) {
    char p[600];
    return stat(moved(path, p, sizeof p), s);
}

static unsigned checks;
static void check(int ok, const char *what) {
    ++checks;
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); exit(1); }
}

/* An apps file: a comment, a line that is not an app, then n apps named
 * A0, A1, ... */
static void write_apps(int n) {
    char p[600];
    snprintf(p, sizeof p, "%s/own/apps", dir);
    FILE *f = fopen(p, "w");
    if (!f) { perror(p); exit(2); }
    fputs("# Label|icon|command\n", f);
    fputs("Broken|no command\n", f);
    for (int i = 0; i < n; i++) fprintf(f, "A%d|book|/bin/a%d\n", i, i);
    fclose(f);
}

static void load(int n) {
    write_apps(n);
    napps = 0;
    load_config();
    layout();
}

static int overlap(rect a, rect b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static void grid_fits(void) {
    for (int i = 0; i < napps; i++) {
        rect r = apps[i].r;
        check(r.x >= MARGIN && r.x + r.w <= W - MARGIN, "a cell inside the margins");
        check(r.y >= GRID_Y && r.y + r.h <= GRID_BOTTOM, "a cell above the slider");
        for (int j = 0; j < i; j++) check(!overlap(r, apps[j].r), "cells do not overlap");
    }
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    dir = argv[1];
    char p[600];
    snprintf(p, sizeof p, "%s/own", dir);
    mkdir(p, 0755);
    W = 1072; H = 1448;

    load(17); /* the stock list, Library and Verso */
    check(napps == 17 && !strcmp(apps[0].label, "A0") && !strcmp(apps[16].label, "A16"), "seventeen apps are all shown, and a line with one | is not an app");
    grid_fits();

    load(MAX_APPS + 2);
    check(napps == MAX_APPS, "the list stops at MAX_APPS");
    grid_fits();
    check(apps[MAX_APPS - 1].r.y + apps[MAX_APPS - 1].r.h > GRID_BOTTOM - apps[0].r.h, "the last row reaches the bottom of the grid");

    /* A drag of the first app to the end, then the list written back. */
    app first = apps[0];
    memmove(&apps[0], &apps[1], sizeof *apps * (napps - 1));
    apps[napps - 1] = first;
    save_config();
    snprintf(p, sizeof p, "%s/own/apps", dir);
    FILE *f = fopen(p, "r");
    check(f != 0, "the list is written back");
    char line[300], want[300];
    int k = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        if (k == 0) snprintf(want, sizeof want, "# Label|icon|command");
        else if (k <= MAX_APPS) { int i = k == MAX_APPS ? 0 : k; snprintf(want, sizeof want, "A%d|book|/bin/a%d", i, i); }
        else snprintf(want, sizeof want, "A%d|book|/bin/a%d", k - 1, k - 1);
        if (strcmp(line, want)) fprintf(stderr, "line %d: got \"%s\", want \"%s\"\n", k, line, want);
        check(!strcmp(line, want), "the comment, the apps in their new order, then the apps not shown");
        k++;
    }
    fclose(f);
    check(k == 1 + MAX_APPS + 2, "no line lost or added");
    snprintf(p, sizeof p, "%s/own/apps.new", dir);
    check(access(p, F_OK) != 0, "the new list replaced the old one");

    /* inkwell-apps adds an app the way it writes: a new file renamed over
     * the old one. Home's own write after a drag is not a change. */
    load(5);
    apps_changed();
    check(!reload_if_changed(), "an unchanged list is not read again");
    char tmp[600];
    snprintf(tmp, sizeof tmp, "%s/own/apps.tmp", dir);
    snprintf(p, sizeof p, "%s/own/apps", dir);
    f = fopen(tmp, "w");
    fputs("A0|book|/bin/a0\nNew|terminal|/usr/local/apps/new/run\n", f);
    fclose(f);
    rename(tmp, p);
    check(reload_if_changed() && napps == 2 && !strcmp(apps[1].label, "New"), "a replaced list is read again");
    check(apps[1].r.w > 0 && apps[1].r.y >= GRID_Y, "the new app gets a cell");
    check(!reload_if_changed(), "it is read once");
    save_config();
    apps_changed();
    check(!reload_if_changed(), "home's own write is not read again");

    printf("PASS home apps: %u checks\n", checks);
    return 0;
}
