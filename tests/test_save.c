#ifndef TMPD
#define TMPD "/tmp"      /* where the test keeps its scratch files */
#endif
/* Save-game tests. Usage: test_save <data_dir>  (pack.py output, for the story tables) */
#include "../source/save.h"
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char dir[128];

static void put(const char *name, const void *data, size_t n) {
    char p[256]; snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "wb"); assert(f); fwrite(data, 1, n, f); fclose(f);
}
static char *slurp(int slot, size_t *n) {
    char p[256]; snprintf(p, sizeof p, "%s/slot%02d.sav", dir, slot + 1);
    FILE *f = fopen(p, "rb"); assert(f); fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc(*n + 1); assert(fread(b, 1, *n, f) == *n); b[*n] = 0; fclose(f); return b;
}
static void sample(SaveData *d) {
    memset(d, 0, sizeof *d);
    d->day = 7; d->client = 3; d->stage = 9; d->phase = BAR_SCENE; snprintf(d->script, sizeof d->script, "script7"); d->pointer = 42;
    snprintf(d->orders, sizeof d->orders, "odstr12"); d->drunk = 2; d->fails = 2; d->tips = 12345; d->earned = 777; d->funds = 4200; d->owned = 0x2A5A5A5u; d->served = 17; d->stage_set = 1; d->volume = 192; d->when = 1733954157LL;
    ctx_set(&d->ctx, "bevid_a", "srush"); ctx_set(&d->ctx, "otr_a", "1"); ctx_set(&d->ctx, "sei7", "icecohol"); ctx_set(&d->ctx, "empty", "");
    d->nactors = 2;
    snprintf(d->actors[0].obj, sizeof d->actors[0].obj, "sprite_gil"); d->actors[0].x = 185; snprintf(d->actors[0].face, sizeof d->actors[0].face, "fucked");
    snprintf(d->actors[1].obj, sizeof d->actors[1].obj, "sprite_jill"); d->actors[1].x = 90; d->actors[1].face[0] = 0;
}
static int same(const SaveData *a, const SaveData *b) {
    if (a->day != b->day || a->client != b->client || a->stage != b->stage || a->phase != b->phase || strcmp(a->script, b->script) || a->pointer != b->pointer
        || strcmp(a->orders, b->orders) || a->drunk != b->drunk || a->fails != b->fails || a->tips != b->tips || a->earned != b->earned || a->funds != b->funds || a->owned != b->owned || a->served != b->served || a->stage_set != b->stage_set
        || a->volume != b->volume || a->when != b->when || a->ctx.n != b->ctx.n || a->nactors != b->nactors) return 0;
    for (int i = 0; i < a->ctx.n; i++) { const char *v = ctx_get(&b->ctx, a->ctx.v[i].key); if (!v || strcmp(v, a->ctx.v[i].val)) return 0; }
    for (int i = 0; i < a->nactors; i++) if (strcmp(a->actors[i].obj, b->actors[i].obj) || a->actors[i].x != b->actors[i].x || strcmp(a->actors[i].face, b->actors[i].face)) return 0;
    return 1;
}
static void invariants(const SaveData *d) {                      /* anything save_read accepts must be safe to apply */
    assert(d->day >= 0 && d->day <= 19 && d->client >= -10 && d->client <= 15 && d->stage >= -3 && d->stage <= 31);
    assert(d->phase >= 0 && d->phase <= 3 && d->volume >= 0 && d->volume <= 256 && d->ctx.n <= CTX_MAX && d->nactors <= SAVE_MAX_ACTORS);
    assert(strlen(d->script) < sizeof d->script && strlen(d->orders) < sizeof d->orders);
    if (d->phase == BAR_SCENE) assert(d->script[0] && d->pointer > 0);
}

/* the exact game flow for a scripted sequence of actions; returns a compact trace */
static MixRule R[128]; static int NR;
static const MixRule *drink(const char *id) { for (int i = 0; i < NR; i++) if (!strcmp(R[i].id, id)) return &R[i]; return NULL; }
static void trace(Bar *b, char *out, size_t n, int steps) {
    MixState mx; mix_reset(&mx);
    out[0] = 0;
    static const char *menu[] = { "beer", "srush", "pman", "fmoai" };
    for (int i = 0; i < steps && b->phase != BAR_DONE; i++) {
        char one[96];
        snprintf(one, sizeof one, "[%d %d %d p%d %s/%d %s t%d s%d d%d]", b->day, b->client, b->stage, (int)b->phase, b->script, b->pointer, b->orders, b->tips, b->served, b->drunk);
        strncat(out, one, n - strlen(out) - 1);
        if (b->phase == BAR_SCENE) bar_scene_done(b, i % 3 == 0);
        else bar_serve(b, drink(menu[i % 4]), &mx);
    }
}

int main(int argc, char **argv) {
    const char *data = argc > 1 ? argv[1] : "build_data/romfs";
    int part = argc > 3 ? atoi(argv[2]) : 0, parts = argc > 3 ? atoi(argv[3]) : 1; assert(parts > 0 && part >= 0 && part < parts); /* the slow file loops can be shared by several runs: "<part> <parts>"; together they cover every case */
    snprintf(dir, sizeof dir, TMPD "/va11ds_save_XXXXXX"); assert(mkdtemp(dir));
    char sub[200]; snprintf(sub, sizeof sub, "%s/a/b/saves", dir);       /* nested directories are created on demand */

    SaveData a, b; sample(&a);
    assert(save_write(sub, 5, &a) == 0 && save_read(sub, 5, &b) == 0 && same(&a, &b));
    SaveInfo inf; save_info(sub, 5, &inf); assert(inf.valid && inf.day == 7 && inf.when == a.when);
    save_info(sub, 6, &inf); assert(!inf.valid);
    char t[64], st[64]; SaveInfo ok = { 1, 5, BAR_MIX, 0 }; save_title(&ok, t, sizeof t); assert(!strcmp(t, "Day 5- Bar"));
    save_title(&inf, t, sizeof t); assert(!strcmp(t, "-- empty --")); save_stamp(1733954157LL, st, sizeof st); assert(strlen(st) == 19);
    assert(save_write(sub, -1, &a) == -1 && save_write(sub, SAVE_SLOTS, &a) == -1 && save_read(sub, 99, &b) == -1);

    /* all 24 slots, overwrite, delete, and no temp files left behind */
    for (int i = 0; i < SAVE_SLOTS; i++) { a.day = i % 20; a.tips = i * 10; assert(save_write(sub, i, &a) == 0); }
    for (int i = 0; i < SAVE_SLOTS; i++) { assert(save_read(sub, i, &b) == 0 && b.tips == i * 10 && b.day == i % 20); }
    a.tips = 5; assert(save_write(sub, 3, &a) == 0 && save_read(sub, 3, &b) == 0 && b.tips == 5);
    assert(save_delete(sub, 3) == 0 && save_read(sub, 3, &b) == -1);
    DIR *dd = opendir(sub); assert(dd);
    for (struct dirent *e; (e = readdir(dd)); ) assert(!strstr(e->d_name, "tmp"));
    closedir(dd);

    /* damaged files: every one of these must be rejected, not crash */
    sample(&a); assert(save_write(dir, 0, &a) == 0);
    size_t n; char *good = slurp(0, &n);
    const char *bad[] = { "", "garbage\n", "VA11DS-SAVE 2\nday=1\nphase=0\nend\n", "VA11DS-SAVE 1\nday=99\nphase=0\nend\n", "VA11DS-SAVE 1\nday=1\nphase=7\nend\n",
        "VA11DS-SAVE 1\nday=1\nphase=0\n", "VA11DS-SAVE 1\nday=x\nphase=0\nend\n", "VA11DS-SAVE 1\nday=1\nphase=0\nvolume=999\nend\n",
        "VA11DS-SAVE 1\nday=1\nphase=0\nend\n" /* scene phase without a scene */, "VA11DS-SAVE 1\nday=1\nphase=1\nactor=a|b|c\nend\n",
        "VA11DS-SAVE 1\nday=1\nphase=1\nctx.a=b|c\nend\n", "VA11DS-SAVE 1\nday=-9\nphase=1\nend\n", "VA11DS-SAVE 1\nphase=1\nend\n" };
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) { put("slot02.sav", bad[i], strlen(bad[i])); assert(save_read(dir, 1, &b) == -1); }
    char *huge = malloc(20000); memset(huge, 'x', 20000); put("slot03.sav", huge, 20000); assert(save_read(dir, 2, &b) == -1);
    memcpy(huge, "VA11DS-SAVE 1\nday=1\nphase=1\nk=", 30); memset(huge + 30, 'v', 4000); huge[4030] = '\n'; put("slot04.sav", huge, 4031); assert(save_read(dir, 3, &b) == -1);
    free(huge);
    for (size_t cut = 0; cut + 1 < n; cut++) {                   /* every truncation of a good file */
        if ((int)(cut % (size_t)parts) != part) continue;
        put("slot05.sav", good, cut);
        int rc = save_read(dir, 4, &b);
        if (rc == 0) { assert(cut >= n - 2); invariants(&b); }   /* only the file minus its final newline can still be complete */
    }
    srand(11);                                                    /* random corruption: never crash, anything accepted must be sane */
    int accepted = 0;
    for (int it = 0; it < 30000; it++) {
        char *m = malloc(n); memcpy(m, good, n);
        int k = 1 + rand() % 6; for (int j = 0; j < k; j++) m[rand() % n] = (char)(rand() % 256);
        if (it % parts != part) { free(m); continue; }            /* same random sequence in every part */
        put("slot06.sav", m, n); free(m);
        if (save_read(dir, 5, &b) == 0) { invariants(&b); accepted++; }
    }
    printf("save file fuzz, part %d of %d (30000 corrupted files in all): %d still parse, all passed the sanity checks\n", part + 1, parts, accepted);
    free(good);

    /* resuming a shift: a loaded game must continue exactly like the original */
    char p[256]; StoryTable story; snprintf(p, sizeof p, "%s/story.tsv", data); assert(story_load(&story, p) > 1000);
    snprintf(p, sizeof p, "%s/drinks.tsv", data); NR = mix_load_rules(R, 128, p); assert(NR == 59);
    int compared = 0;
    for (int day = 0; day < 4; day++) {
        Bar o; bar_init(&o, &story, day, day == 1 ? 0 : 1, 1);
        MixState mx; mix_reset(&mx);
        for (int step = 0; step < 40 && o.phase != BAR_DONE; step++) {
            SaveData sd; save_capture(&sd, &o, 256, 1700000000LL + step);
            assert(save_write(dir, step % SAVE_SLOTS, &sd) == 0);
            SaveData rd; assert(save_read(dir, step % SAVE_SLOTS, &rd) == 0 && same(&sd, &rd));
            Bar l; assert(save_apply(&rd, &l, &story) == 0);
            Bar o2 = o;                                           /* run both forward from the same point */
            char ta[2400], tb[2400]; trace(&o2, ta, sizeof ta, 12); trace(&l, tb, sizeof tb, 12);
            if (strcmp(ta, tb)) { printf("DIFFERENT after load (day %d step %d)\n%s\n%s\n", day, step, ta, tb); return 1; }
            compared++;
            if (o.phase == BAR_SCENE) bar_scene_done(&o, step % 2); else bar_serve(&o, drink(step % 2 ? "beer" : "srush"), &mx);
        }
    }
    printf("shift resume: %d save/load points compared, each continues identically for 12 steps\n", compared);
    story_free(&story);
    char cmd[300]; snprintf(cmd, sizeof cmd, "rm -rf %s", dir); assert(system(cmd) == 0);
    puts("save tests OK");
    return 0;
}
