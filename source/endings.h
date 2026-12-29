/* The endings, in the order the game's endings_control shows them, and what decides them (its ending_tester object). */
#ifndef VA11_ENDINGS_H
#define VA11_ENDINGS_H
#include "story.h"
typedef enum { END_NONE, END_BAD, END_CURRY, END_CONCERT, END_ALMA, END_DORO, END_GOOD } EndPic;
typedef struct {
    int step;                                /* the game's cur_stage: odd = the date card comes next, even = the scene */
    int bad, curry, concert, alma, doro;     /* which endings were earned; the last one (END_GOOD) always plays unless bad */
} Endings;
void endings_start(Endings *e, const StoryCtx *flags, int rent_paid);
/* The next ending to show: its picture, and *pointer = its scene in epilogues.txt. END_NONE when all are over. */
EndPic endings_next(Endings *e, int *pointer);
void endings_scene_done(Endings *e, int has_step, int step);
/* The scene of gameover.txt with which Jill is sent home (the game's gameover_mix). */
int gameover_scene(int day, int client, int stage);
#endif
