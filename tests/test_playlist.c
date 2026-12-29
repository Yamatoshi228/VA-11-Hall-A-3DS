#ifndef TMPD
#define TMPD "/tmp"      /* where the test keeps its scratch files */
#endif
#include "../source/playlist.h"
#include <unistd.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv) {
    int part = argc > 2 ? atoi(argv[1]) : 0, parts = argc > 2 ? atoi(argv[2]) : 1; assert(parts > 0 && part >= 0 && part < parts); /* the slow file loops can be shared by several runs: "<part> <parts>"; together they cover every case */
    Playlist p; pl_init(&p);
    assert(pl_count(&p) == 0 && p.sel == -1);
    assert(pl_add(&p, "a") == 0 && pl_add(&p, "b") == 1 && pl_add(&p, "c") == 2 && pl_count(&p) == 3);
    assert(pl_add(&p, "") == -1 && pl_add(&p, "bad name") == -1 && pl_add(&p, "x|y") == -1);
    char too_long[80]; memset(too_long, 'a', 79); too_long[79] = 0; assert(pl_add(&p, too_long) == -1);
    /* editing rule: select, swap, remove */
    assert(pl_tap(&p, 5) == PL_NOTHING && p.sel == -1);              /* an empty slot cannot be picked up */
    assert(pl_tap(&p, 0) == PL_SELECTED && p.sel == 0);
    assert(pl_tap(&p, 2) == PL_SWAPPED && !strcmp(p.slot[0], "c") && !strcmp(p.slot[2], "a") && p.sel == -1);
    assert(pl_tap(&p, 1) == PL_SELECTED && pl_tap(&p, 7) == PL_SWAPPED);            /* moving into an empty slot */
    assert(!p.slot[1][0] && !strcmp(p.slot[7], "b"));
    assert(pl_tap(&p, 7) == PL_SELECTED && pl_tap(&p, 7) == PL_REMOVED && !p.slot[7][0] && pl_count(&p) == 2);
    assert(pl_tap(&p, -1) == PL_NOTHING && pl_tap(&p, PL_SLOTS) == PL_NOTHING);
    /* fill it up */
    pl_init(&p); for (int i = 0; i < PL_SLOTS; i++) assert(pl_add(&p, "song") == i);
    assert(pl_add(&p, "one_more") == -1 && pl_count(&p) == PL_SLOTS);                 /* full: refused, nothing changes */
    /* the same song may sit in many slots (the game's default playlist does) */
    char names[PL_SLOTS][PL_NAME]; assert(pl_names(&p, names, PL_SLOTS) == PL_SLOTS && !strcmp(names[11], "song"));
    /* names are compacted in slot order */
    pl_init(&p); pl_add(&p, "x"); pl_add(&p, "y"); pl_add(&p, "z"); pl_tap(&p, 1); pl_tap(&p, 1);
    assert(pl_names(&p, names, PL_SLOTS) == 2 && !strcmp(names[0], "x") && !strcmp(names[1], "z"));
    /* save / load */
    char path[] = TMPD "/va11ds_pl_XXXXXX"; int fd = mkstemp(path); assert(fd >= 0); close(fd);
    Playlist a, b; pl_init(&a); pl_add(&a, "alpha_one"); pl_add(&a, "beta-2"); a.slot[5][0] = 0; pl_add(&a, "gamma"); a.sel = 3;
    assert(pl_save(&a, path) == 0 && pl_load(&b, path) == 0 && b.sel == -1);
    for (int i = 0; i < PL_SLOTS; i++) assert(!strcmp(a.slot[i], b.slot[i]));
    /* damaged files are rejected and leave the target untouched */
    const char *bad[] = { "", "nonsense\n", "VA11DS-PLAYLIST 2\nend\n", "VA11DS-PLAYLIST 1\n0=a\n", "VA11DS-PLAYLIST 1\n99=a\nend\n", "VA11DS-PLAYLIST 1\n0=a b\nend\n",
        "VA11DS-PLAYLIST 1\nx=a\nend\n", "VA11DS-PLAYLIST 1\n0\nend\n" };
    Playlist keep = b;
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) { FILE *f = fopen(path, "wb"); fwrite(bad[i], 1, strlen(bad[i]), f); fclose(f); assert(pl_load(&b, path) == -1 && !memcmp(&b, &keep, sizeof b)); }
    FILE *f = fopen(path, "wb"); for (int i = 0; i < 5000; i++) fputc('a', f); fclose(f); assert(pl_load(&b, path) == -1);
    /* fuzz: corrupted saves never crash, and whatever loads is valid */
    assert(pl_save(&a, path) == 0);
    f = fopen(path, "rb"); char good[400]; size_t gn = fread(good, 1, sizeof good, f); fclose(f);
    srand(5); int ok = 0;
    for (int it = 0; it < 20000; it++) {
        char m[400]; memcpy(m, good, gn); for (int k = 0, c = 1 + rand() % 5; k < c; k++) m[rand() % gn] = (char)rand();
        if (it % parts != part) continue;                         /* same random sequence in every part */
        f = fopen(path, "wb"); fwrite(m, 1, gn, f); fclose(f);
        Playlist t; pl_init(&t);
        if (pl_load(&t, path) == 0) { ok++; for (int i = 0; i < PL_SLOTS; i++) assert(strlen(t.slot[i]) < PL_NAME); }
    }
    remove(path);
    printf("playlist tests OK (part %d of %d, 20000 corrupted files in all: %d still loaded, all valid)\n", part + 1, parts, ok);
    return 0;
}
