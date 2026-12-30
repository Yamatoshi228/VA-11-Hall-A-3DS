/* Plays the whole game many times with drinks picked at random, and watches the picture: whoever talks has to be there,
 * unless the game itself lets them talk from another room (they are not there in the script read from top to bottom either).
 * It also names the scenes the story table asks for that no game ever reached. */
#include <assert.h>
#include <stdlib.h>
#include "../source/bar.h"
#include "../source/sunday.h"
#include "who.h"

static MixRule R[128]; static int NR;
typedef struct { char name[30]; Script s; char *quiet, *played; } Loaded;      /* quiet: lines spoken from off stage; played: by scene number */
static Loaded L[40]; static int NL;
static unsigned rs = 12345; static unsigned rnd(unsigned n) { rs = rs * 1103515245u + 12345u; return (rs >> 16) % n; }

static Loaded *get(const char *data, const char *name) {
    for (int i = 0; i < NL; i++) if (!strcmp(L[i].name, name)) return &L[i];
    Loaded *x = &L[NL++]; assert(NL < 40); snprintf(x->name, sizeof x->name, "%s", name);
    char p[300]; snprintf(p, sizeof p, "%s/scripts/eng/%s.txt", data, name); assert(script_load(&x->s, p) > 0);
    x->quiet = calloc((size_t)x->s.count, 1); x->played = calloc(256, 1);
    int keep = nwon, kept[16]; memcpy(kept, won, sizeof kept); nwon = 0;
    for (int i = 0; i < x->s.count; i++) { int n = nwseen; who_line(&x->s.lines[i], name, i); x->quiet[i] = nwseen > n; nwseen = n; }
    nwon = keep; memcpy(won, kept, sizeof kept);
    return x;
}

/* the moments at which the goal's conditions are decided, looked up once per goal */
static struct { int day, client, stage; char key[24], val[24]; } dec[400]; static int ndec;
static void aim(const StoryTable *st, const StoryRow *g) {
    char c[400]; snprintf(c, sizeof c, "%s", g->conds); ndec = 0;
    for (char *t = strtok(c, ","); t; t = strtok(NULL, ",")) {
        char *q = strstr(t, "=="), set[120]; if (!q || q[2] == '@') continue;
        *q = 0; snprintf(set, sizeof set, "%s=%s", t, q + 2);
        for (int i = 0; i < st->n && ndec < 400; i++) { const StoryRow *r = &st->rows[i];
            if (r->kind == 'm' && strstr(r->sets, set)) { dec[ndec].day = r->day; dec[ndec].client = r->client; dec[ndec].stage = r->stage; snprintf(dec[ndec].key, 24, "%.23s", t); snprintf(dec[ndec].val, 24, "%.23s", q + 2); ndec++; } }
    }
}
/* 1 = this drink led away from the goal although a better one may exist */
static int wants(const StoryRow *g, const Bar *was, const Bar *now) {
    if (g->kind == 'm' && g->day == was->day && g->client == was->client && g->stage == was->stage) return now->phase != BAR_SCENE || now->pointer != g->pointer || strcmp(now->script, g->script);
    for (int i = 0; i < ndec; i++) if (dec[i].day == was->day && dec[i].client == was->client && dec[i].stage == was->stage) {
        const char *v = ctx_get(&now->ctx, dec[i].key); return !v || strcmp(v, dec[i].val); }
    return 0;
}

/* a scene somebody can get to: days 6 and 13 have a test of their own (test_sunday) */
static int asked(const StoryRow *r) {
    if (!r->script[0] || r->pointer <= 0 || r->pointer > 255 || r->day == 6 || r->day == 13) return 0;
    if (r->day == 7 && ((r->pointer == 45 && strstr(r->conds, "mod_e")) || strstr(r->conds, "jilldrunk1==1"))) return 0;      /* the game never fills in mod_e; the other needs the beers of day 6 */
    if (r->day == 0 && r->stage > 0) return 0;                       /* the demo with Anna, left in the game's files; the dream has only steps 0 to -3 */
    return r->day != 3 || r->pointer != 30;                          /* every scene before it goes straight past it */
}

int main(int argc, char **argv) {
    const char *data = argc > 1 ? argv[1] : "build_data/romfs"; int games = argc > 2 ? atoi(argv[2]) : 40000;
    char p[300]; StoryTable story; snprintf(p, sizeof p, "%s/story.tsv", data); assert(story_load(&story, p) > 1000);
    snprintf(p, sizeof p, "%s/drinks.tsv", data); NR = mix_load_rules(R, 128, p); assert(NR == 59);
    static const char *const BOTTLE[4] = { "abs", "rum", "fed", "tea" };
    for (int i = 0; i < 4; i++) { memset(&R[NR], 0, sizeof R[NR]); snprintf(R[NR].id, sizeof R[NR].id, "%s", BOTTLE[i]); snprintf(R[NR].alcohol, sizeof R[NR].alcohol, "%s", i == 3 ? "no" : "yes"); NR++; }
    who_load(data); assert(NWC > 30);
    static Bar b; int bad = 0, unplayed = 0;
    static const int DAYS[] = { -2, -3, -4, 0, 1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12, 14, 15, 16, 17, 18, 19 };
    const StoryRow *goal = NULL;
    for (int g = 0; g < games; g++) { goal = NULL;
      if (g >= 500 && g % 50 == 0) {                                 /* everything seen? then that is enough */
        int left = 0;
        for (int i = 0; i < story.n && !left; i++) { const StoryRow *r = &story.rows[i]; left = asked(r) && !get(data, r->script)->played[r->pointer]; }
        if (!left) games = g;
      }
      if (g > 60) for (int t = 0; t < 4000 && !goal; t++) {          /* aim at something nobody has seen yet */
        const StoryRow *r = &story.rows[rnd((unsigned)story.n)];
        if (r->script[0] && r->pointer > 0 && r->pointer < 256 && r->day != 6 && r->day != 13 && !get(data, r->script)->played[r->pointer]) { goal = r; aim(&story, r); }
      }
      for (int di = 0; di < 21; di++) {
        int day = DAYS[di], guard = 0;
        if (goal && (goal->day <= 0 ? day != goal->day : day < 1 || day > goal->day)) continue;      /* only as much of the game as it takes to get there */
        if (day == -2 || day == 0 || day == 1) memset(&b, 0, sizeof b);
        if (day == 0 && g % 2) ctx_set(&b.ctx, "ngplus_flag", "1");
        bar_next_day(&b, &story, day, day == 1 ? 0 : 1, day == 0 ? 0 : 1); nwon = 0;
        for (int first = 1; b.phase != BAR_DONE && guard++ < 800; ) {
            if (b.phase == BAR_BREAK) { nwon = 0; bar_break_done(&b); continue; }
            if (b.phase == BAR_MIX) {
                assert(!first);                                       /* nobody orders before a word has been said */
                MixState m[2]; const MixRule *r[2];
                for (int k = 0; k < 2; k++) { mix_reset(&m[k]); r[k] = &R[rnd((unsigned)NR)];
                    m[k].amount[ING_KARMOTRINE] = (int)rnd(21); m[k].total = 5 + (int)rnd(16); m[k].age = (int)rnd(2); m[k].otr = (int)rnd(2); }
                b.fails = 0;
                Bar was = b;                                          /* half the time play for the goal: what it asks for, or the scene itself */
                const StoryRow *pick = NULL;                          /* or give each of the guest's answers the same chance */
                if (g % 3 == 0) { int n = 0; for (int i = 0; i < story.n; i++) { const StoryRow *q = &story.rows[i]; if (q->kind == 'm' && q->day == day && q->client == b.client && q->stage == b.stage && !rnd((unsigned)++n)) pick = q; } }
                for (int t = 0; t < 120; t++) {
                    if (t) { for (int k = 0; k < 2; k++) { r[k] = &R[rnd((unsigned)NR)]; m[k].amount[ING_KARMOTRINE] = (int)rnd(21); m[k].total = 5 + (int)rnd(16); } if (rnd(4) == 0) { r[1] = r[0]; } b = was; }
                    if (bar_slots(&b) == 2) bar_serve2(&b, r[0], &m[0], r[1], &m[1]); else bar_serve(&b, r[0], &m[0]);
                    if (pick ? b.phase == BAR_SCENE && b.pointer == pick->pointer : !goal || !wants(goal, &was, &b)) break;
                }
                continue;
            }
            first = 0;
            Loaded *x = get(data, b.script); int a, e, mix = -1, call = sunday_is_call(b.day, b.client, b.stage);
            if (b.pointer < 256) x->played[b.pointer] = 1;
            if (script_segment(&x->s, b.pointer, &a, &e) == 0) {
                for (int l = a; l < e; l++) {
                    const DLine *d = &x->s.lines[l]; int n = nwseen;
                    if (call) nwon = 0; else { who_line(d, b.script, l); if (x->quiet[l]) nwseen = n; }
                    if (d->has_step) bar_note_step(&b, d->next_step);
                    if (d->has_client) bar_note_client(&b, d->next_client);
                    if (d->juke) bar_note_juke(&b);
                }
                mix = x->s.lines[e - 1].mix;
            }
            bar_scene_done(&b, mix == 1);
        }
        if (b.phase != BAR_DONE) { bad++; printf("day %d does not end\n", day); }
    } }
    for (int i = 0; i < story.n; i++) {                              /* what does the table ask for that nobody saw? */
        const StoryRow *r = &story.rows[i];
        if (!asked(r)) continue;
        Loaded *x = get(data, r->script);
        if (!x->played[r->pointer]) { x->played[r->pointer] = 2; unplayed++; printf("  never reached: %s scene %d (day %d, guest %d, step %d, %s)\n", r->script, r->pointer, r->day, r->client, r->stage, r->conds); }
    }
    /* guests who call out as they come in, a line or two before the game shows them (a different scene stands above in the script) */
    static const char *const KNOWN[] = { "script7 line 271", "script10 line 272", "script15 line 631", "script15 line 652", "script18 line 48", "script18 line 218",
        "script18 line 495", "script18 line 496", "script18 line 497", "script18 line 498",
        "anna_script line 719", "anna_script line 720" };
        for (int i = 0; i < nwseen; i++) for (unsigned k = 0; k < sizeof KNOWN / sizeof *KNOWN; k++) { size_t n = strlen(KNOWN[k]); if (!strncmp(wseen[i] + 10, KNOWN[k], n) && wseen[i][10 + n] == ':') { nwseen--; if (i < nwseen) memcpy(wseen[i], wseen[nwseen], 96); i--; break; } }
    printf("%d games: %d lines spoken by guests, %d by someone who should be there and is not; %d scenes never reached\n", games, wspoken, nwseen, unplayed);
    for (int i = 0; i < nwseen; i++) printf("  %s\n", wseen[i]);
    for (int i = 0; i < NL; i++) { script_free(&L[i].s); free(L[i].quiet); free(L[i].played); }
    story_free(&story);
    return bad || nwseen || unplayed;
}
