#include "bar.h"
#include "endings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void bar_init(Bar *b, const StoryTable *story, int day, int client, int stage) {
    memset(b, 0, sizeof *b);
    b->story = story; b->day = day; b->client = client; b->stage = stage; b->drunk = -1;
    ctx_clear(&b->ctx);
    bar_step(b);
}

void bar_next_day(Bar *b, const StoryTable *story, int day, int client, int stage) {
    static StoryCtx keep;                      /* static: big for the 3DS stack */
    ctx_clear(&keep);
    for (int i = 0; i < b->ctx.n; i++) {
        const char *k = b->ctx.v[i].key; size_t n = strlen(k);
        if (n > 2 && k[n - 2] == '_' && (k[n - 1] == 'a' || k[n - 1] == 'b')) continue;      /* bevid_a, otr_b, ... */
        if (!strcmp(k, "slotamount")) continue;
        ctx_set(&keep, k, b->ctx.v[i].val);
    }
    memset(b, 0, sizeof *b);
    b->story = story; b->day = day; b->client = client; b->stage = stage; b->drunk = -1;
    b->ctx = keep;
    bar_step(b);
}

/* "flag=value;flag=value" : cur_stage / cur_client move the story, anything else becomes a flag */
static void apply_sets(Bar *b, const char *sets) {
    char buf[200];
    snprintf(buf, sizeof buf, "%s", sets);
    for (char *tok = strtok(buf, ";"); tok; tok = strtok(NULL, ";")) {
        char *eq = strchr(tok, '=');
        if (!eq) continue;
        *eq = 0;
        if (!strcmp(tok, "cur_stage")) { b->stage = atoi(eq + 1); b->stage_set = 1; }
        else if (!strcmp(tok, "cur_client")) { b->client = atoi(eq + 1); b->stage_set = 1; }
        else if (eq[1] == '@') { char v[64]; const char *from = ctx_get(&b->ctx, eq + 2); snprintf(v, sizeof v, "%s", from ? from : ""); ctx_set(&b->ctx, tok, v); }
        else ctx_set(&b->ctx, tok, eq + 1);
    }
}

static unsigned rnd_state = 1;
void bar_seed(unsigned seed) { rnd_state = seed; }

void bar_order(Bar *b, const char *spec) {
    if (!spec[0]) return;
    const char *pool = strchr(spec, '/'), *mind = ctx_get(&b->ctx, "distracted");
    if (pool && mind && !strcmp(mind, "1")) {
        int n = 1; for (const char *p = pool; *p; p++) n += *p == ',';
        rnd_state = rnd_state * 1103515245u + 12345u;
        const char *p = pool + 1;
        for (int k = (int)((rnd_state >> 16) % (unsigned)n); k > 0; k--) p = strchr(p, ',') + 1;
        snprintf(b->orders, sizeof b->orders, "distract%d", atoi(p));
        return;
    }
    size_t len = pool ? (size_t)(pool - spec) : strlen(spec);
    snprintf(b->orders, sizeof b->orders, "%.*s", (int)len, spec);
}

static void apply_row(Bar *b, const StoryRow *r) {
    b->stage_set = 0;
    bar_order(b, r->orders);
    if (r->drunk >= 0) { b->drunk = r->drunk; ctx_set_int(&b->ctx, "drunklevel_a", b->drunk); }
    if (r->sets[0]) apply_sets(b, r->sets);
}

BarPhase bar_step(Bar *b) {
    for (int guard = 0; guard < 200; guard++) {
        if (b->day == 0) {                    /* the dream before day 1: Anna (step 0), black (-1), waking up (-2), the end (-3) */
            if (b->stage == -1) b->stage = -2;
            if (b->stage == -3) { b->phase = BAR_DONE; return b->phase; }
        }
        if (b->client == -3 || b->client == -10 || b->stage > 31) { b->phase = BAR_DONE; return b->phase; }
        const StoryRow *r = story_match_strict(b->story, 'd', b->day, b->client, b->stage, &b->ctx);
        if (r) {
            if (!strncmp(r->sets, "brk=1", 5)) { b->phase = BAR_BREAK; return b->phase; }
            apply_row(b, r);
            if (r->script[0] && r->pointer) {
                snprintf(b->script, sizeof b->script, "%s", r->script);
                b->pointer = r->pointer;
                b->phase = BAR_SCENE;
                return b->phase;
            }
            if (!b->stage_set) b->stage++;
            b->stage_set = 0;
            continue;
        }
        if (story_has(b->story, 'm', b->day, b->client, b->stage)) { b->phase = BAR_MIX; return b->phase; }
        b->stage++;
    }
    b->phase = BAR_DONE;
    return b->phase;
}

void bar_note_step(Bar *b, int step) { b->has_step = 1; b->step = step; }
void bar_note_client(Bar *b, int client) { b->has_client = 1; b->next_client = client; }
void bar_note_juke(Bar *b) { b->juke = 1; }

void bar_scene_done(Bar *b, int mix_next) {
    /* the game moves the story from inside the script: [XS:ph,N] is the next step, [XS:client,N] the next customer */
    int moved = b->has_step || b->has_client || b->stage_set;
    if (b->has_client) b->client = b->next_client;
    if (b->has_step) b->stage = b->step;
    b->has_step = b->has_client = 0;
    b->stage_set = 0;
    if (b->juke) {                            /* closing the jukebox says what comes next */
        b->juke = 0;
        const StoryRow *r = story_match_strict(b->story, 'j', b->day, b->client, b->stage, &b->ctx);
        if (r) {
            apply_row(b, r);
            b->stage_set = 0;
            if (r->script[0] && r->pointer) { snprintf(b->script, sizeof b->script, "%s", r->script); b->pointer = r->pointer; b->phase = BAR_SCENE; return; }
            bar_step(b); return;
        }
    }
    if (mix_next && story_has(b->story, 'm', b->day, b->client, b->stage)) { b->phase = BAR_MIX; return; }
    if (!moved) b->stage++;                   /* a scene that names no next step */
    if (mix_next && story_has(b->story, 'm', b->day, b->client, b->stage)) { b->phase = BAR_MIX; return; }
    bar_step(b);
}

/* the game's drinkqueue_add: serving the easy drinks to whoever pays, three times wrong in a row, ends the game */
static int easy_drink(const MixRule *r) {
    static const char *const EASY[] = { "rum", "abs", "tea", "fed", "srush", "sstar", "bfairy", "scloud", "fwater" };
    for (int i = 0; r && i < 9; i++) if (!strcmp(r->id, EASY[i])) return 1;
    return 0;
}

void bar_break_done(Bar *b) {
    const StoryRow *r = story_match_strict(b->story, 'd', b->day, b->client, b->stage, &b->ctx);
    if (b->phase != BAR_BREAK || !r) return;
    apply_sets(b, r->sets + 6);               /* skip "brk=1;" */
    b->stage_set = 0; b->fails = 0;
    bar_step(b);
}

static void set_slot(Bar *b, char which, const MixRule *rule, const MixState *mx) {
    char k[24];
    #define SETV(name, val) do { snprintf(k, sizeof k, name "_%c", which); ctx_set(&b->ctx, k, (val)); } while (0)
    SETV("bevid", rule ? rule->id : (mx ? "failed" : ""));
    int bottle = rule && (!strcmp(rule->id, "tea") || !strcmp(rule->id, "rum") || !strcmp(rule->id, "abs") || !strcmp(rule->id, "fed"));
    SETV("exdrink", bottle ? rule->id : "");
    SETV("flavor", rule ? rule->flavor : "");
    SETV("kind", rule ? rule->kind : "");
    SETV("drinksize", rule ? rule->size : "");
    SETV("alcohol", rule ? rule->alcohol : "");
    snprintf(k, sizeof k, "total_%c", which); ctx_set_int(&b->ctx, k, mx ? mx->total : 0);
    snprintf(k, sizeof k, "otr_%c", which); ctx_set_int(&b->ctx, k, mx ? mx->otr : 0);
    snprintf(k, sizeof k, "age_%c", which); ctx_set_int(&b->ctx, k, mx ? mx->age : 0);
    #undef SETV
}

/* the game's drink_a / drink_b: it remembers who has been served a Flaming Moai */
static void note_moai(Bar *b, char which, const MixRule *rule, int day, int client, int stage) {
    if (!rule || strcmp(rule->id, "fmoai")) return;
    ctx_set_int(&b->ctx, "ft_any", 1);
    if ((day == 3 && client == 1) || (day == 5 && client == 1 && stage >= 20) || (day == 11 && client == 3 && stage <= 7)
        || (day == 16 && client == 2) || (which == 'b' && day == 17 && client == 5)) ctx_set_int(&b->ctx, "ft_alma", 1);
    if ((day == 3 && client == 3) || (day == 7 && client == 2) || (day == 10 && client == 10 && stage == 2)
        || (day == 15 && client == 1 && stage < 8) || (which == 'a' && day == 17 && client == 3)) ctx_set_int(&b->ctx, "ft_stella", 1);
}

int bar_slots(const Bar *b) {
    const char *v = ctx_get(&b->ctx, "slotamount");
    return v && atoi(v) >= 2 ? 2 : 1;
}

BarPhase bar_serve2(Bar *b, const MixRule *ra, const MixState *ma, const MixRule *rb, const MixState *mb) {
    int have_b = rb != NULL || (mb && mb->total > 0);
    const int slots = bar_slots(b), day = b->day, client = b->client, stage = b->stage;
    set_slot(b, 'a', ra, ma);
    if (have_b) set_slot(b, 'b', rb, mb);
    else { ctx_set(&b->ctx, "bevid_b", ""); ctx_set(&b->ctx, "exdrink_b", ""); ctx_set(&b->ctx, "flavor_b", ""); ctx_set(&b->ctx, "kind_b", ""); ctx_set(&b->ctx, "drinksize_b", ""); ctx_set(&b->ctx, "alcohol_b", ""); ctx_set_int(&b->ctx, "otr_b", 0); ctx_set_int(&b->ctx, "age_b", 0); }
    b->served += have_b ? 2 : 1;
    const StoryRow *r = story_match_strict(b->story, 'm', b->day, b->client, b->stage, &b->ctx);
    if (!r && have_b) {                                       /* the customers may have taken the drinks the other way round */
        set_slot(b, 'a', rb, mb); set_slot(b, 'b', ra, ma);
        r = story_match_strict(b->story, 'm', b->day, b->client, b->stage, &b->ctx);
        if (!r) { set_slot(b, 'a', ra, ma); set_slot(b, 'b', rb, mb); }
        else { const MixRule *tr = ra; ra = rb; rb = tr; const MixState *tm = ma; ma = mb; mb = tm; }
    }
    note_moai(b, 'a', ra, day, client, stage);
    if (have_b) note_moai(b, 'b', rb, day, client, stage);
    if (r) {
        apply_row(b, r);
        if (slots == 1 && ma && !(day == -2 && stage != 7 && stage != 12 && stage != 16) && !(day == -3 && stage != 3 && stage != 9 && stage != 15 && stage != 22)) {
            int had = (b->drunk > 0 ? b->drunk : 0) + ma->amount[ING_KARMOTRINE];
            b->drunk = had > 100 ? 100 : had; ctx_set_int(&b->ctx, "drunklevel_a", b->drunk);
        }
        int shouldpay = 0, right = 0, big = 0, tip = 0;                      /* mixertips(shouldpay, rightdrink, big_able, tipping) */
        int right2 = 0, big2 = 0;
        b->unpaid = r->tips[0] == '0' && r->tips[1] == '/';
        if (r->tips[0] && sscanf(r->tips, "%d/%d/%d/%d/%d/%d", &shouldpay, &right, &right2, &big, &big2, &tip) == 6) {   /* mixertips_double: one of each per drink */
            if (shouldpay == 1) {
                static const char *const NOBIG2[] = { "mablast", "zstar", "pman", "pwman" };
                int na = 0, nb = 0;
                for (int i = 0; i < 4; i++) { if (ra && !strcmp(ra->id, NOBIG2[i])) na = 1; if (rb && !strcmp(rb->id, NOBIG2[i])) nb = 1; }
                if (right == 1 && right2 == 1) b->earned += (ra ? ra->score : 0) + (rb ? rb->score : 0) + (big == 1 && big2 == 1 && !na && !nb ? 200 : 0);
                else if (right == 1) { b->earned += (ra ? ra->score : 0) + (big == 1 && !na ? 100 : 0); b->mistakes++; }
                else if (right2 == 1) { b->earned += (rb ? rb->score : 0) + (big2 == 1 && !nb ? 100 : 0); b->mistakes++; }
                else b->mistakes += 2;
                if (right == 1 || right2 == 1) b->tips += tip;
                if (right == 1 || right2 == 1) b->fails = 0;
                else if (easy_drink(rb)) b->fails++;             /* the game looks at the second drink only */
            }
        } else if (r->tips[0] && sscanf(r->tips, "%d/%d/%d/%d", &shouldpay, &right, &big, &tip) == 4 && shouldpay == 1) {
            if (right == 1) {                                  /* the game's scorepop object: price, big bonus, tip */
                static const char *const NOBIG[] = { "mablast", "zstar", "pman", "pwman" };
                int no = 0;
                for (int i = 0; i < 4; i++) if ((ra && !strcmp(ra->id, NOBIG[i])) || (have_b && rb && !strcmp(rb->id, NOBIG[i]))) no = 1;
                b->earned += (ra ? ra->score : 0) + (have_b && rb ? rb->score : 0) + (big == 1 && !no ? (have_b ? 200 : 100) : 0);
                b->tips += tip;
                b->fails = 0;
            } else { b->mistakes++; if (easy_drink(ra)) b->fails++; }
        }
        if (b->fails >= 3) {
            b->fails = 3;
            b->fired = 1; b->stage_set = 0;
            snprintf(b->script, sizeof b->script, "gameover"); b->pointer = gameover_scene(day, client, stage);
            b->phase = BAR_SCENE;
            return b->phase;
        }
        if (r->script[0] && r->pointer) {
            snprintf(b->script, sizeof b->script, "%s", r->script);
            b->pointer = r->pointer;
            b->phase = BAR_SCENE;
            return b->phase;
        }
        if (b->stage_set) { b->stage_set = 0; return bar_step(b); }
    }
    b->stage++;
    return bar_step(b);
}

BarPhase bar_serve(Bar *b, const MixRule *rule, const MixState *mx) { return bar_serve2(b, rule, mx, NULL, NULL); }
