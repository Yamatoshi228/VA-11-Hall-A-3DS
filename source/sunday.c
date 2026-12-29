#include "sunday.h"
#include <string.h>

void sunday_start(Sunday *s, int day, int stella_ok) {
    memset(s, 0, sizeof *s);
    s->day = day; s->stella_ok = stella_ok;
    s->cans = 12; s->level = 100;
    s->place = day == 6 ? SUN_CALL : SUN_TABLE;
    s->step = day == 6 ? 2 : 1;                /* day 6, step 1 is the scene in the bar */
}

static SunStep play(int *pointer, int p) { *pointer = p; return SUN_PLAY; }

static SunStep next6(Sunday *s, int *pointer) {
    if (s->step >= 3) s->place = SUN_BALCONY;
    switch (s->step) {
    case 2:  return play(pointer, 2);
    case 3:  return play(pointer, 3);
    case 4:  return play(pointer, s->stella_ok ? 5 : 4);
    case 5:  return play(pointer, 6);
    case 6:  return play(pointer, s->beers >= 2 ? 7 : 8);
    case 7:  return play(pointer, 9);
    case 8:  return play(pointer, s->beers >= 4 ? 10 : 11);
    case 9:  return play(pointer, 12);
    case 10: return play(pointer, s->beers >= 6 ? 13 : 14);
    case 11: return play(pointer, 15);
    case 12: if (s->beers == 12) { s->drunk = 1; return play(pointer, 16); }
             return play(pointer, s->beers > 8 ? 17 : 18);
    default: return SUN_END;
    }
}

static SunStep next13(Sunday *s, int *pointer) {
    if (s->place == SUN_CALL) return s->step == 1 ? play(pointer, 27) : SUN_END;
    for (;;) switch (s->step) {
    case 1: return play(pointer, 1);
    case 2: case 4: case 7: return SUN_PICK;
    case 3: return play(pointer, 7);
    case 5: if (s->pick == PICK_DORO) return play(pointer, s->dog_done ? 11 : 10);
            if (s->pick == PICK_ALMA) return play(pointer, s->dog_done ? 14 : 15);
            if (s->pick == PICK_GIL) return play(pointer, s->dog_done ? 17 : 18);
            s->step = 6; break;
    case 6: return play(pointer, 19);
    case 8: return play(pointer, 25);
    case 9: s->place = SUN_CALL; s->step = 1; return play(pointer, 27);
    default: return SUN_END;
    }
}

SunStep sunday_next(Sunday *s, int *pointer) {
    *pointer = 0;
    return s->day == 6 ? next6(s, pointer) : next13(s, pointer);
}

int sunday_can_pick(const Sunday *s, SunPick who) {
    if (s->day != 13 || s->place != SUN_TABLE || (s->step != 2 && s->step != 4 && s->step != 7)) return 0;
    return who >= PICK_DORO && who <= PICK_DOG && !(who == PICK_DOG && s->dog_done);
}

int sunday_pick(Sunday *s, SunPick who) {
    static const int SCENE[3][5] = { { 3, 5, 2, 6, 4 }, { 9, 13, 8, 16, 12 }, { 21, 23, 20, 24, 22 } };   /* doro, alma, dana, gil, the dog */
    if (!sunday_can_pick(s, who)) return 0;
    s->pick = who;
    if (who == PICK_DOG) s->dog_done = 1;
    return SCENE[s->step == 2 ? 0 : s->step == 4 ? 1 : 2][who - PICK_DORO];
}

void sunday_scene_done(Sunday *s, int has_step, int step) { s->step = has_step ? step : s->step + 1; }

int sunday_is_call(int day, int client, int stage) {
    return stage == 1 && (((day == 8 || day == 12 || day == 18) && client == 3) || (day == 9 && client == 5));
}
const char *sunday_caller(int day) {
    switch (day) {
    case 6: case 9: return "dan";
    case 8:  return "sei";
    case 12: return "doro";
    case 13: return "alma";
    case 18: return "gil";
    default: return NULL;
    }
}
void sunday_start_call(Sunday *s, int day) { memset(s, 0, sizeof *s); s->day = day; s->place = SUN_CALL; s->step = 1; }

int sunday_drink(Sunday *s) {
    if (s->cans == 0 && s->level == 0) return 0;
    s->level -= 20;
    if (s->level >= 0) return 1;
    s->cans--; s->beers++; s->level = 100;
    return 2;
}
