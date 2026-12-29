/* Days 6 and 13 outside the bar: every route ends, every scene exists, and each one is the scene the game's own
 * day6control / day13control choose (romfs/story.tsv is made from them). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../source/sunday.h"
#include "../source/script.h"
#include "../source/story.h"
#include "../source/bar.h"

static Script sc6, sc13; static StoryTable story;
static unsigned seen6, seen13; static int routes, checked;

static void against_game(const Sunday *s, int pointer) {
    static const char *const NAME[] = { "", "doro", "alma", "dana", "gil", "dog" };
    StoryCtx c; ctx_clear(&c);
    ctx_set_int(&c, "room", s->place == SUN_CALL ? 30 : s->place == SUN_BALCONY ? 24 : 25);
    ctx_set_int(&c, "keeptext", 1); ctx_set_int(&c, "cur_beer", s->beers); ctx_set_int(&c, "dogpick", s->dog_done);
    ctx_set(&c, "stel1", s->stella_ok ? "right" : "wrong"); ctx_set(&c, "stel2", "right"); ctx_set(&c, "pickdare", NAME[s->pick]);
    int client = s->day == 6 ? 1 : s->place == SUN_CALL ? 3 : 2;
    const StoryRow *r = story_match_strict(&story, 'd', s->day, client, s->step, &c);
    if (!r || r->pointer != pointer) { printf("day %d step %d beers %d pick %d: game %d, port %d\n", s->day, s->step, s->beers, s->pick, r ? r->pointer : -1, pointer); assert(0); }
    checked++;
}

static void finish(Sunday *s, int pointer) {
    const Script *sc = s->day == 6 ? &sc6 : &sc13;
    int a, e, has = 0, step = 0;
    assert(script_segment(sc, pointer, &a, &e) == 0 && e > a);
    if (s->day == 6) seen6 |= 1u << pointer; else seen13 |= 1u << pointer;
    for (int l = a; l < e; l++) if (sc->lines[l].has_step) { has = 1; step = sc->lines[l].next_step; }
    sunday_scene_done(s, has, step);
}

static void walk(Sunday s, int depth) {
    assert(depth < 40);
    int p; SunStep k = sunday_next(&s, &p);
    if (k == SUN_END) { routes++; return; }
    if (k == SUN_PLAY) { against_game(&s, p); finish(&s, p); walk(s, depth + 1); return; }
    int open = 0;
    for (int w = PICK_DORO; w <= PICK_DOG; w++) {
        Sunday t = s; int q = sunday_pick(&t, (SunPick)w);
        if (!q) { assert(w == PICK_DOG && s.dog_done); continue; }
        open++; finish(&t, q); walk(t, depth + 1);
    }
    assert(open == (s.dog_done ? 4 : 5));
}

int main(int argc, char **argv) {
    const char *data = argc > 1 ? argv[1] : "build_data/romfs"; char p[300];
    snprintf(p, sizeof p, "%s/scripts/eng/script6.txt", data); assert(script_load(&sc6, p) > 300);
    snprintf(p, sizeof p, "%s/scripts/eng/script13.txt", data); assert(script_load(&sc13, p) > 500);
    snprintf(p, sizeof p, "%s/story.tsv", data); assert(story_load(&story, p) > 1000);

    /* the beer: 5 sips a can, 12 cans, then nothing */
    Sunday b; sunday_start(&b, 6, 1); int sips = 0, opened = 0, r;
    while ((r = sunday_drink(&b)) != 0) { if (r == 1) sips++; else opened++; assert(sips + opened < 200); }
    assert(opened == 12 && b.beers == 12 && b.cans == 0 && b.level == 0 && sips == 65);

    for (int beers = 0; beers <= 12; beers++) for (int st = 0; st < 2; st++) {
        Sunday s; sunday_start(&s, 6, st); s.beers = beers; s.cans = 12 - beers; walk(s, 0);
    }
    Sunday s; sunday_start(&s, 13, 0); assert(!sunday_pick(&s, PICK_DANA)); walk(s, 0);
    assert(seen6 == 0x7FFFCu);                                   /* scenes 2..18 */
    assert((seen13 | 1u << 26) == 0xFFFFFFEu);                   /* 1..27; 26 is the scene in the bar */

    /* the tags these scenes use reach the lines */
    int dares = 0, shows = 0, hides = 0, dog = 0;
    for (int i = 0; i < sc13.count; i++) { if (sc13.lines[i].has_dare) dares++; dog += sc13.lines[i].dog_off; }
    for (int i = 0; i < sc6.count; i++) { hides += sc6.lines[i].codec_hide; for (int k = 0; k < sc6.lines[i].nshow; k++) shows += !strncmp(sc6.lines[i].show[k].obj, "codec_", 6); }
    assert(dares == 65 && dog == 3 && shows == 4 && hides == 4);
    printf("days 6 and 13: %d routes walked, %d scene choices match the game's own rules, all scenes reachable OK\n", routes, checked);
    /* the calls in the middle of a shift: the way in, the scene, who is on the line, and the way back */
    static const struct { int day, client, stage, scene, back_client, back_stage; const char *flags[8]; } CALL[4] = {
        { 8, 2, 7, 20, -2, 1, { "seidrunk1", "sober", "sei5", "good", "sei6", "good" } }, { 9, 5, 1, 46, 0, 0, { 0 } },
        { 12, 2, 10, 31, -2, 1, { "dorodrink7", "woman", "dorodrink9", "pwo" } }, { 18, 2, 6, 34, -2, 1, { 0 } } };
    for (int i = 0; i < 4; i++) {
        static Bar bar; char want[16]; bar_init(&bar, &story, CALL[i].day, 1, 1);
        for (int f = 0; f < 8 && CALL[i].flags[f]; f += 2) ctx_set(&bar.ctx, CALL[i].flags[f], CALL[i].flags[f + 1]);
        bar.client = CALL[i].client; bar.stage = CALL[i].stage; bar_step(&bar);
        if (CALL[i].day != 9) { assert(bar.phase == BAR_BREAK); bar_break_done(&bar); }
        snprintf(want, sizeof want, "script%d", CALL[i].day);
        assert(bar.phase == BAR_SCENE && bar.pointer == CALL[i].scene && !strcmp(bar.script, want) && sunday_is_call(bar.day, bar.client, bar.stage));
        Script sc; int a, e, them = 0, others = 0; snprintf(p, sizeof p, "%s/scripts/eng/%s.txt", data, want); assert(script_load(&sc, p) > 0 && script_segment(&sc, bar.pointer, &a, &e) == 0);
        for (int l = a; l < e; l++) {
            const DLine *x = &sc.lines[l];
            if (x->speaker[0] && strcmp(x->talker, "jill")) { if (!strcmp(x->talker, sunday_caller(CALL[i].day))) them++; else others++; }      /* Gil and Dana put a word in */
            if (x->has_step) bar_note_step(&bar, x->next_step);
            if (x->has_client) bar_note_client(&bar, x->next_client);
        }
        assert(them > 5 && others <= 3);
        bar_scene_done(&bar, 0);
        if (CALL[i].day == 9) assert(bar.phase == BAR_DONE);          /* the last thing of that night */
        else assert(bar.phase == BAR_SCENE && bar.client == CALL[i].back_client && bar.stage == CALL[i].back_stage && !sunday_is_call(bar.day, bar.client, bar.stage));
        script_free(&sc);
    }
    /* without the right drinks, Sei and Dorothy do not call */
    for (int d = 8; d <= 12; d += 4) { static Bar bar; bar_init(&bar, &story, d, 1, 1); bar.client = 2; bar.stage = d == 8 ? 7 : 10; bar_step(&bar); assert(bar.phase == BAR_BREAK); bar_break_done(&bar); assert(bar.phase == BAR_SCENE && bar.client == -2); }
    printf("calls on days 8, 9, 12 and 18: way in, caller and way back OK\n");
    script_free(&sc6); script_free(&sc13); story_free(&story);
    return 0;
}
