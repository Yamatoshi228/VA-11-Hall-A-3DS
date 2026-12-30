/* Plays the day-1 tutorial through the bar driver with real data: serve the drinks the tutorial asks for. */
#include "../source/bar.h"
#include "../source/script.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static MixRule R[128]; static int NR;
static const char *DIR;
/* does the scene's last line open the mixer ([XS:mix,1])? */
static int ends_with_mix(const Bar *b) {
    char p[256]; Script sc; int a, e, r = 0;
    snprintf(p, sizeof p, "%s/scripts/eng/%s.txt", DIR, b->script);
    if (script_load(&sc, p) > 0 && script_segment(&sc, b->pointer, &a, &e) == 0) r = sc.lines[e - 1].mix == 1;
    script_free(&sc);
    return r;
}
/* where the scene itself sends the shift: [XS:ph,N], [XS:client,N] */
static void follow(Bar *b) {
    char p[256]; Script sc; int a, e; snprintf(p, sizeof p, "%s/scripts/eng/%s.txt", DIR, b->script);
    if (script_load(&sc, p) > 0 && script_segment(&sc, b->pointer, &a, &e) == 0) for (; a < e; a++) {
        if (sc.lines[a].has_step) bar_note_step(b, sc.lines[a].next_step);
        if (sc.lines[a].has_client) bar_note_client(b, sc.lines[a].next_client);
        if (sc.lines[a].juke) bar_note_juke(b);
    }
    script_free(&sc);
}
#define DONE(b) bar_scene_done(&(b), ends_with_mix(&(b)))
static const MixRule *drink(const char *id) { for (int i = 0; i < NR; i++) if (!strcmp(R[i].id, id)) return &R[i]; return NULL; }
int main(int argc, char **argv) {
    const char *dir = DIR = argc > 1 ? argv[1] : "build_data/romfs";
    char p[256];
    StoryTable t; snprintf(p, sizeof p, "%s/story.tsv", dir); assert(story_load(&t, p) > 1000);
    snprintf(p, sizeof p, "%s/drinks.tsv", dir); NR = mix_load_rules(R, 128, p); assert(NR == 59);
    Bar b; MixState mx; mix_reset(&mx);
    bar_init(&b, &t, 1, 0, 1);
    printf("start : %-8s tuto/%d orders=%s\n", b.phase == BAR_SCENE ? "scene" : "?", b.pointer, b.orders);
    {   /* order hints when Jill cannot focus: every hint the game guards becomes one of that day's thoughts, all of them turn up, and the others stay */
        static Bar m; int guarded = 0; unsigned seen = 0; memset(&m, 0, sizeof m);
        for (int i = 0; i < t.n; i++) {
            const char *o = t.rows[i].orders, *pool = strchr(o, '/'); if (!o[0]) continue;
            char plain[16]; snprintf(plain, sizeof plain, "%.*s", (int)strcspn(o, "/"), o);
            ctx_set(&m.ctx, "distracted", "0"); bar_order(&m, o); assert(!strcmp(m.orders, plain));
            ctx_set(&m.ctx, "distracted", "1");
            if (!pool) { bar_order(&m, o); assert(!strcmp(m.orders, plain)); assert(t.rows[i].day <= 19); continue; }
            guarded++; assert(t.rows[i].day > 1 && t.rows[i].day != 6 && t.rows[i].day != 13);
            for (int k = 0; k < 40; k++) { bar_order(&m, o); assert(!strncmp(m.orders, "distract", 8)); int n = atoi(m.orders + 8); assert(n > 0 && n <= 30); seen |= 1u << n;
                char a[64], w[8]; snprintf(a, sizeof a, ",%s,", pool + 1); snprintf(w, sizeof w, ",%d,", n); assert(strstr(a, w)); }
        }
        strcpy(m.orders, "odstr9"); bar_order(&m, ""); assert(!strcmp(m.orders, "odstr9"));
        assert(guarded > 150 && seen == 0x7FFFFFFEu);
        printf("distracted Jill: %d order hints can give way to her thoughts, all 30 thoughts turn up OK\n", guarded);
    }
    assert(b.phase == BAR_SCENE && !strcmp(b.script, "tutorial") && b.pointer == 1 && !strcmp(b.orders, "odstr1"));
    DONE(b);                                     /* Gil orders -> Jill must mix */
    assert(b.phase == BAR_MIX && b.stage == 2);
    assert(bar_serve(&b, drink("srush"), &mx) == BAR_SCENE);  /* the tutorial's first order: a Sugar Rush */
    printf("served: Sugar Rush -> %s %d (right drink)\n", b.script, b.pointer);
    assert(!strcmp(b.script, "tutorial") && b.pointer == 2);
    DONE(b);
    assert(b.phase == BAR_SCENE && b.pointer == 6 && !strcmp(b.orders, "odstr2"));   /* next order hint */
    DONE(b);
    assert(b.phase == BAR_MIX);
    assert(bar_serve(&b, drink("pman"), &mx) == BAR_SCENE);   /* wrong drink for the second order */
    printf("served: Piano Man   -> %s %d (wrong drink)\n", b.script, b.pointer);
    assert(b.pointer == 8);
    /* a failed drink must also be handled */
    Bar c; bar_init(&c, &t, 1, 0, 1); DONE(c);
    assert(bar_serve(&c, NULL, &mx) == BAR_SCENE && c.pointer == 5);
    /* walk a whole shift, serving a Beer every time: must terminate and play many scenes */
    Bar d; bar_init(&d, &t, 1, 0, 1); int scenes = 0;
    for (int guard = 0; guard < 500 && d.phase != BAR_DONE && d.phase != BAR_BREAK; guard++) {
        if (d.phase == BAR_SCENE) { scenes++; follow(&d); DONE(d); } else if (d.phase == BAR_MIX) bar_serve(&d, drink("beer") ? drink("beer") : NULL, &mx);
    }
    printf("full run: %d scenes, %d drinks, tips %d, earned %d, ended=%s\n", scenes, d.served, d.tips, d.earned, d.phase == BAR_DONE ? "yes" : "NO");
    {   /* a right drink pays its price: real paying rows (mixertips 1/1/...) that ask for one drink */
        int checked = 0;
        for (int i = 0; i < t.n && checked < 5; i++) {
            const StoryRow *r = &t.rows[i];
            int sp = 0, rd = 0, bg = 0, tp = 0;
            if (r->kind != 'm' || !r->tips[0] || sscanf(r->tips, "%d/%d/%d/%d", &sp, &rd, &bg, &tp) != 4 || sp != 1 || rd != 1) continue;
            if (strstr(r->conds, "bevid_b") || strchr(r->conds, '?') || strchr(r->conds, '@') || !strstr(r->conds, "bevid_a==")) continue;
            char buf[300]; snprintf(buf, sizeof buf, "%s", r->conds);
            const MixRule *want = NULL; int simple = 1; Bar e; memset(&e, 0, sizeof e);
            e.story = &t; e.day = r->day; e.client = r->client; e.stage = r->stage; e.phase = BAR_MIX;
            for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
                if (strstr(tok, "!=")) continue;
                char *eq = strstr(tok, "=="); if (!eq) { simple = 0; break; }
                *eq = 0;
                if (!strcmp(tok, "bevid_a")) want = drink(eq + 2);
                else if (strcmp(tok, "drinksize_a") && strcmp(tok, "alcohol_a") && strcmp(tok, "flavor_a") && strcmp(tok, "kind_a")) ctx_set(&e.ctx, tok, eq + 2);
            }
            if (!simple || !want) continue;
            MixState m3; mix_reset(&m3);
            bar_serve(&e, want, &m3);
            if (e.earned == 0) continue;
            assert(e.earned == want->score);
            checked++;
        }
        printf("earnings: %d paying story rows checked, a right drink earns exactly its price\n", checked);
        assert(checked > 0);
    }
    assert((d.phase == BAR_DONE || d.phase == BAR_BREAK) && scenes > 5);    /* full days with real scripts: test_days.c */
    /* two-slot scenes: for every story row that asks for two specific drinks, serving them in either slot order
     * must lead to the same scene (the story must not depend on which slot holds which drink) */
    int tested = 0, swapped_needed = 0, reached = 0;
    for (int i = 0; i < t.n; i++) {
        const StoryRow *r = &t.rows[i];
        if (r->kind != 'm' || !strstr(r->conds, "bevid_b==") || !strstr(r->conds, "bevid_a==")) continue;
        MixRule A, B; memset(&A, 0, sizeof A); memset(&B, 0, sizeof B);
        Bar base; memset(&base, 0, sizeof base);
        base.story = &t; base.day = r->day; base.client = r->client; base.stage = r->stage; base.phase = BAR_MIX; base.drunk = -1;
        int simple = 1;
        char buf[400]; snprintf(buf, sizeof buf, "%s", r->conds);
        for (char *tok = strtok(buf, ","); tok && simple; tok = strtok(NULL, ",")) {
            if (tok[0] == '?' || strchr(tok, '@')) { simple = 0; break; }
            if (strstr(tok, "!=")) continue;                          /* "not that value": the empty defaults satisfy it */
            char *eq = strstr(tok, "==");
            if (!eq) { simple = 0; break; }
            *eq = 0; const char *k = tok, *v = eq + 2;
            if (!strcmp(k, "bevid_a")) snprintf(A.id, sizeof A.id, "%s", v);
            else if (!strcmp(k, "bevid_b")) snprintf(B.id, sizeof B.id, "%s", v);
            else if (!strcmp(k, "drinksize_a")) snprintf(A.size, sizeof A.size, "%s", v);
            else if (!strcmp(k, "drinksize_b")) snprintf(B.size, sizeof B.size, "%s", v);
            else if (!strcmp(k, "flavor_a")) snprintf(A.flavor, sizeof A.flavor, "%s", v);
            else if (!strcmp(k, "flavor_b")) snprintf(B.flavor, sizeof B.flavor, "%s", v);
            else if (!strcmp(k, "kind_a")) snprintf(A.kind, sizeof A.kind, "%s", v);
            else if (!strcmp(k, "kind_b")) snprintf(B.kind, sizeof B.kind, "%s", v);
            else if (!strcmp(k, "alcohol_a")) snprintf(A.alcohol, sizeof A.alcohol, "%s", v);
            else if (!strcmp(k, "alcohol_b")) snprintf(B.alcohol, sizeof B.alcohol, "%s", v);
            else if (!strcmp(k, "otr_a") || !strcmp(k, "otr_b") || !strcmp(k, "age_a") || !strcmp(k, "age_b")) simple = 0;   /* tied to the shaker state, not the recipe */
            else ctx_set(&base.ctx, k, v);                           /* story flags */
        }
        if (!simple || !A.id[0] || !B.id[0]) continue;
        Bar x = base, y = base;
        bar_serve2(&x, &A, NULL, &B, NULL);                           /* as the story lists them */
        bar_serve2(&y, &B, NULL, &A, NULL);                           /* slots swapped */
        if (strcmp(x.script, y.script) || x.pointer != y.pointer || x.stage != y.stage || x.phase != y.phase) {
            printf("slot order changed the outcome: day %d client %d stage %d  %s+%s -> %s/%d vs %s/%d\n", r->day, r->client, r->stage, A.id, B.id, x.script, x.pointer, y.script, y.pointer);
            return 1;
        }
        tested++;
        if (x.script[0]) reached++;
        Bar z = base; bar_serve2(&z, &B, NULL, &A, NULL); (void)z;
        /* count rows that only match thanks to the swap fallback */
        Bar w = base; ctx_set(&w.ctx, "bevid_a", B.id); ctx_set(&w.ctx, "bevid_b", A.id);
        if (!story_match_strict(&t, 'm', r->day, r->client, r->stage, &w.ctx)) swapped_needed++;
    }
    printf("two-slot scenes: %d story rows tested (%d reach a scene), serving in the other slot order gives the same result each time; %d of them only match thanks to the swap\n", tested, reached, swapped_needed);
    assert(reached > 20);
    story_free(&t);
    puts("bar tests OK");
    return 0;
}
