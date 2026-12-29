#include "endings.h"
#include <string.h>

static int is(const StoryCtx *c, const char *key, const char *val) {
    const char *v = ctx_get(c, key);
    return v && !strcmp(v, val);
}

void endings_start(Endings *e, const StoryCtx *c, int rent_paid) {
    memset(e, 0, sizeof *e);
    e->step = 1;
    e->bad = !rent_paid;
    int knights = !is(c, "seidrunk1", "drunk") && is(c, "sei5", "good") && is(c, "sei6", "good")
               && is(c, "stel1", "right") && is(c, "stel2", "right") && is(c, "stel4", "right") && is(c, "stel5", "right");
    const char *ad = ctx_get(c, "almadrunk2");
    e->curry = knights && is(c, "truevirgilio2", "right");
    e->concert = knights && is(c, "miki1", "tea") && is(c, "miki5", "tea");
    e->alma = is(c, "alma7", "btini") && (!ad || !strcmp(ad, "0") || !ad[0]);
    e->doro = is(c, "dorodrink1", "pwman") && is(c, "dorodrink7", "woman") && !is(c, "dorodrink9", "other") && !is(c, "dorodrink9", "alcohol")
           && !is(c, "dorodrink9", "right");
}

EndPic endings_next(Endings *e, int *pointer) {
    *pointer = 0;
    for (;;) switch (e->step) {
        case 1: e->step = e->bad ? 2 : 3; break;
        case 2: *pointer = 6; return END_BAD;
        case 3: e->step = e->curry ? 4 : 5; break;
        case 4: *pointer = 1; return END_CURRY;
        case 5: e->step = e->concert ? 6 : 7; break;
        case 6: *pointer = 2; return END_CONCERT;
        case 7: e->step = e->alma ? 8 : 9; break;
        case 8: *pointer = 4; return END_ALMA;
        case 9: e->step = e->doro ? 10 : 11; break;
        case 10: *pointer = 3; return END_DORO;
        case 11: e->step = 12; break;
        case 12: *pointer = 5; return END_GOOD;
        default: return END_NONE;
    }
}

void endings_scene_done(Endings *e, int has_step, int step) { e->step = has_step && step > e->step ? step : e->step + 1; }

int gameover_scene(int day, int client, int stage) {
    switch (day) {
        case 2: return client < 3 ? 5 : 1;
        case 5: return client == 1 || stage == 5 ? 2 : 1;
        case 10: return 3;
        case 3: return client < 3 ? 4 : 1;
        case 14: case 15: return 4;
        case 16: return client < 4 ? 4 : 1;
        default: return 1;
    }
}
