/* The endings, being sent home, and what a served drink does to the count, the pay and how drunk a customer is.
 * With "cli" as the first argument it answers tools/endingsvm.py, which compares it with the game's own code. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../source/bar.h"
#include "../source/endings.h"
#include "../source/script.h"

static StoryTable T; static Bar b;
static void moment(const char *tips, int day, int client, int stage, int slots) {
    static char tsv[400]; story_free(&T);
    snprintf(tsv, sizeof tsv, "kind\tday\tclient\tstage\tconds\tscript\tpointer\torders\tdrunk\tsets\ttips\nmix\t%d\t%d\t%d\t\tscript1\t5\t\t\t\t%s\n", day, client, stage, tips);
    assert(story_parse(&T, tsv) == 1);
    memset(&b, 0, sizeof b); b.story = &T; b.day = day; b.client = client; b.stage = stage; b.phase = BAR_MIX; b.drunk = -1;
    if (slots == 2) ctx_set(&b.ctx, "slotamount", "2");
}
static MixRule drink(const char *id, int score) { MixRule r; memset(&r, 0, sizeof r); snprintf(r.id, sizeof r.id, "%s", id); r.score = score; return r; }
static void again(int client, int stage) { b.client = client; b.stage = stage; b.phase = BAR_MIX; }

static int cli(void) {
    static char line[1024];
    while (fgets(line, sizeof line, stdin)) {
        char *tok = strtok(line, " \n"); if (!tok) continue;
        if (*tok == 'G') { int d, c, s; if (sscanf(tok + 2, "%d,%d,%d", &d, &c, &s) != 3) return 2; printf("%d\n", gameover_scene(d, c, s)); }
        else if (*tok == 'Q') { MixRule r = drink(tok + 2, 10); moment("1/0/0/0", 1, 1, 1, 1); bar_serve(&b, &r, NULL); printf("%d\n", b.fails); }
        else if (*tok == 'M') {                                          /* who has had a Flaming Moai */
            char w; int d, c, s; if (sscanf(tok + 2, "%c,%d,%d,%d", &w, &d, &c, &s) != 4) return 2;
            MixRule m = drink("fmoai", 150), o = drink("beer", 200); MixState x; mix_reset(&x); x.total = 1;
            moment("0/0/0/0", d, c, s, w == 'b' ? 2 : 1);
            if (w == 'b') bar_serve2(&b, &o, &x, &m, &x); else bar_serve(&b, &m, &x);
            printf("%d%d%d\n", ctx_get(&b.ctx, "ft_any") != NULL, ctx_get(&b.ctx, "ft_alma") != NULL, ctx_get(&b.ctx, "ft_stella") != NULL);
        }
        else {
            StoryCtx c; ctx_clear(&c); int rent = tok[2] == '1', p, guard = 0; Endings e;
            while ((tok = strtok(NULL, " \n"))) { char *eq = strchr(tok, '='); *eq = 0; ctx_set(&c, tok, eq + 1); }
            static const int NEXT[7] = { 0, 5, 7, 11, 9, 13, 13 };       /* [XS:ph] at the end of each scene */
            endings_start(&e, &c, rent);
            while (endings_next(&e, &p) != END_NONE && guard++ < 9) { printf("%d ", p); endings_scene_done(&e, 1, NEXT[p]); }
            printf("\n");
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "cli")) return cli();
    const char *data = argc > 1 ? argv[1] : "build_data/romfs";
    char path[300]; snprintf(path, sizeof path, "%s/scripts/eng/epilogues.txt", data);
    Script sc; assert(script_load(&sc, path) > 0);
    static const char *const PIC[7] = { "", "bad_end_obj", "curry_end_obj", "concert_end_obj", "hair_end_obj", "doro_end_obj", "vacation_end_obj" };
    static const char *const FLAG[14][2] = { {"sei5","good"}, {"sei6","good"}, {"stel1","right"}, {"stel2","right"}, {"stel4","right"}, {"stel5","right"},
                                             {"miki1","tea"}, {"alma7","btini"}, {"dorodrink1","pwman"}, {"dorodrink7","woman"}, {"seidrunk1","drunk"}, {"miki5","tea"}, {"truevirgilio2","right"}, {"almadrunk2","1"} };
    int runs = 0; unsigned seen = 0;
    for (int m = 0; m < 1 << 15; m++) {
        StoryCtx c; ctx_clear(&c);
        for (int i = 0; i < 14; i++) if (m >> i & 1) ctx_set(&c, FLAG[i][0], FLAG[i][1]);
        Endings e; int p, n = 0; EndPic k, last = END_NONE;
        endings_start(&e, &c, m >> 14 & 1);
        while ((k = endings_next(&e, &p)) != END_NONE) {
            int a, z, has = 0, step = 0, shown = 0;
            assert(script_segment(&sc, p, &a, &z) == 0 && z > a);
            for (int l = a; l < z; l++) {
                if (sc.lines[l].has_step) { has = 1; step = sc.lines[l].next_step; }
                for (int i = 0; i < sc.lines[l].nshow; i++) { assert(!strcmp(sc.lines[l].show[i].obj, PIC[k])); shown++; }
            }
            assert(has && shown == 1 && ++n <= 5);
            seen |= 1u << k; last = k; endings_scene_done(&e, has, step);
        }
        assert(last == (m >> 14 & 1 ? END_GOOD : END_BAD) && (last == END_GOOD || n == 1));
        runs++;
    }
    assert(seen == 0x7e);
    printf("endings: %d sets of choices, all six endings reached, each with its own picture OK\n", runs);
    script_free(&sc);

    snprintf(path, sizeof path, "%s/scripts/eng/gameover.txt", data); assert(script_load(&sc, path) > 0);
    for (int d = -4; d < 20; d++) for (int c = -4; c < 16; c++) for (int g = 0; g < 32; g++) {
        int a, z, leaves = 0; assert(script_segment(&sc, gameover_scene(d, c, g), &a, &z) == 0 && z > a);
        for (int l = a; l < z; l++) if (sc.lines[l].has_client && sc.lines[l].next_client == -10) leaves = 1;
        assert(leaves);
    }
    MixRule sugar = drink("srush", 150), beer = drink("beer", 200), pm = drink("pman", 320); MixState mx; mix_reset(&mx); mx.amount[ING_KARMOTRINE] = 7;
    moment("1/0/0/0", 7, 1, 1, 1);
    bar_serve(&b, &sugar, NULL); again(1, 1); bar_serve(&b, &beer, NULL); again(1, 1); bar_serve(&b, &sugar, NULL);     /* other wrong drinks neither count nor clear */
    assert(b.fails == 2 && !b.fired && b.mistakes == 3 && !strcmp(b.script, "script1"));
    again(1, 1); bar_serve(&b, &sugar, NULL);
    assert(b.fired && b.phase == BAR_SCENE && !strcmp(b.script, "gameover") && b.pointer == 1);
    bar_note_client(&b, -10); bar_scene_done(&b, 0); assert(b.phase == BAR_DONE && b.fired);
    moment("1/1/0/0", 7, 1, 1, 1); b.fails = 2; bar_serve(&b, &sugar, NULL); assert(b.fails == 0 && b.earned == 150);
    moment("0/0/0/0", 7, 1, 1, 1); b.fails = 2; bar_serve(&b, &sugar, NULL); assert(b.fails == 2 && !b.fired);           /* a drink nobody pays for */
    printf("three wrong easy drinks: sent home OK\n");

    moment("1/1/1/1/1/150", 2, 1, 1, 2); bar_serve2(&b, &sugar, &mx, &beer, &mx); assert(b.earned == 550 && b.tips == 150 && b.mistakes == 0 && b.drunk == -1);
    moment("1/1/0/0/0/0", 2, 1, 1, 2); bar_serve2(&b, &sugar, &mx, &beer, &mx); assert(b.earned == 150 && b.mistakes == 1 && b.fails == 0);
    moment("1/0/1/0/1/0", 2, 1, 1, 2); bar_serve2(&b, &sugar, &mx, &beer, &mx); assert(b.earned == 300 && b.mistakes == 1 && b.fails == 0);
    moment("1/0/0/0/0/0", 2, 1, 1, 2); bar_serve2(&b, &beer, &mx, &sugar, &mx); assert(b.earned == 0 && b.mistakes == 2 && b.fails == 1);
    moment("1/1/1/1/1/0", 2, 1, 1, 2); bar_serve2(&b, &pm, &mx, &beer, &mx); assert(b.earned == 520);
    moment("1/1/0/0", 1, 1, 1, 1); bar_serve(&b, &beer, &mx); again(1, 1); bar_serve(&b, &beer, &mx);
    assert(b.drunk == 14 && !strcmp(ctx_get(&b.ctx, "drunklevel_a"), "14"));
    printf("two-drink orders pay, and karmotrine adds up OK\n");
    script_free(&sc); story_free(&T);

    snprintf(path, sizeof path, "%s/story.tsv", data); assert(story_load(&T, path) > 0);
    static const char *const KIM[3] = { "sweet", "bitter", "sour" }; static const int SAYS[3] = { 75, 76, 77 };
    for (int i = 0; i < 3; i++) {                              /* day 1: what Kim got decides what they say next */
        MixRule r = drink("btini", 250); snprintf(r.flavor, sizeof r.flavor, "%s", KIM[i]);
        memset(&b, 0, sizeof b); b.story = &T; b.day = 1; b.client = 4; b.stage = 2; b.phase = BAR_MIX; b.drunk = -1;
        bar_serve(&b, &r, NULL); assert(!strcmp(ctx_get(&b.ctx, "kim1"), KIM[i]));
        b.client = 4; b.stage = 4; bar_step(&b); assert(b.phase == BAR_SCENE && b.pointer == SAYS[i]);
    }
    story_free(&T);
    printf("day 1: the drink is remembered OK\n");
    return 0;
}
