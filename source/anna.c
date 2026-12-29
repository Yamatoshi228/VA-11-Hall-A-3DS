#include "anna.h"

static const struct { int pointer; char pick; const char *text; } Q[ANNA_QUESTIONS] = {
    { 2, 'a', "What are you?" },                       { 3, 'b', "How much of your story is true?" },
    { 4, 'a', "Why am I the only one that can see you?" }, { 7, 'b', "Do you have any regrets?" },
    { 10, 'c', "Do you know of anyone else in your state?" }, { 9, 0, "Do you watch me masturbate?" },
    { 5, 0, "Have any hobbies?" },                     { 6, 0, "What do you like?" },
    { 8, 0, "Will you keep fucking with me?" },
};

void anna_start(Anna *a, unsigned asked) { a->step = 1; a->pick = 0; a->asked = asked & 0x1FF; }

const char *anna_question(int question) { return question >= 1 && question <= ANNA_QUESTIONS ? Q[question - 1].text : ""; }

AnnaStep anna_next(Anna *a, int *pointer, int q[3], int *n) {
    *n = 0; *pointer = 0;
    #define ASK2(x, y) do { q[0] = (x); q[1] = (y); *n = 2; return ANNA_ASK; } while (0)
    for (int guard = 0; guard < 4; guard++) {
        switch (a->step) {
        case 1: *pointer = 1; return ANNA_PLAY;
        case 2: ASK2(1, 2);
        case 3: if (a->pick == 'a') ASK2(3, 4); ASK2(4, 5);
        case 4: if (a->pick == 'a') ASK2(6, 7);
                if (a->pick == 'b') { q[0] = 6; q[1] = 7; q[2] = 8; *n = 3; return ANNA_ASK; }
                ASK2(7, 8);
        case 5: a->step = (a->asked & 0xFF) == 0xFF ? 7 : 6; continue;     /* everything asked: one more question opens */
        case 6: case 8: *pointer = 11; return ANNA_PLAY;
        case 7: q[0] = 9; *n = 1; return ANNA_ASK;
        case 9: if (a->asked == 0x1FF) { *pointer = 12; return ANNA_PLAY; } return ANNA_END;
        default: return ANNA_END;
        }
    }
    return ANNA_END;
}

int anna_ask(Anna *a, int question) {
    if (question < 1 || question > ANNA_QUESTIONS) return 0;
    a->asked |= 1u << (question - 1);
    if (Q[question - 1].pick) a->pick = Q[question - 1].pick;
    return Q[question - 1].pointer;
}

void anna_scene_done(Anna *a, int has_step, int step) { a->step = has_step ? step : a->step + 1; }
