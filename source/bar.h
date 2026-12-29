/* Bar shift driver (pure C): walks the story tables the way the game's dialog_control does.
 * EXPERIMENTAL: lookups are verified against the game's bytecode (tools/storyvm.py), but the
 * order in which the driver calls them is an interpretation. */
#ifndef VA11_BAR_H
#define VA11_BAR_H
#include "story.h"
#include "mixer.h"

typedef enum { BAR_SCENE, BAR_MIX, BAR_DONE, BAR_BREAK } BarPhase;

typedef struct {
    const StoryTable *story;
    StoryCtx ctx;                 /* flags set by story rows + the last served drink */
    int day, client, stage;
    BarPhase phase;
    char script[24]; int pointer; /* scene to play when phase == BAR_SCENE */
    char orders[16];              /* current order-hint key: "odstr3", or "distract5" when Jill's mind is elsewhere */
    int drunk;                    /* karmotrine the current customer has had (the game's drunklevel_a; -1 unknown) */
    int tips;                     /* running total of the 4th mixertips value (the game's `tipping`) */
    int earned;                   /* running total of the prices of drinks served right (the game's barscore) */
    int served;                   /* drinks served this shift */
    int mistakes;                 /* paid orders answered with the wrong drink (the game's mistakecounter) */
    int fails;                    /* wrong paid orders in a row answered with one of the easy drinks (the game's drinkqueue) */
    int fired;                    /* the third one: Dana sends Jill home, and the game is over when that scene ends */
    int unpaid;                   /* the last drink was one the customer did not pay for (mixertips with shouldpay 0) */
    int stage_set;                /* the current row changed cur_stage itself */
    int juke;                     /* the jukebox opens when this scene ends */
    int has_step, step, has_client, next_client;   /* from the script of the scene that is playing */
} Bar;

/* An order hint as story.tsv writes it: "odstr3", or "odstr3/1,2,3": one of these thoughts takes its place while Jill is
 * distracted (the flag "distracted" is 1). */
void bar_order(Bar *b, const char *spec);
void bar_seed(unsigned seed);

void bar_init(Bar *b, const StoryTable *story, int day, int client, int stage);
/* The same, keeping the story flags of the days before (what b->ctx holds, minus the last drink). */
void bar_next_day(Bar *b, const StoryTable *story, int day, int client, int stage);
/* Advance until the next thing the player sees: a scene, a mixing request, or the end of the shift. */
BarPhase bar_step(Bar *b);
/* Call when the current scene has been played to its end. mix_next = the scene's last line carries
 * [XS:mix,1], i.e. the game opens the mixer after it. */
void bar_scene_done(Bar *b, int mix_next);
/* report a [XS:ph,N] / [XS:client,N] found in the scene that is playing; applied by bar_scene_done */
void bar_note_step(Bar *b, int step);
void bar_note_client(Bar *b, int client);
void bar_note_juke(Bar *b);
/* "return to the bar" on the break screen */
void bar_break_done(Bar *b);
/* Call when the player serves a drink (rule may be NULL for a failed drink). */
BarPhase bar_serve(Bar *b, const MixRule *rule, const MixState *mx);
/* How many drinks the current scene wants (the game's slotamount flag): 1 or 2. */
int bar_slots(const Bar *b);
/* Serve one or two drinks. With two, the story is looked up for (slot 1, slot 2) and, if it has no
 * outcome for that, for (slot 2, slot 1): the story must not depend on which slot holds which drink. */
BarPhase bar_serve2(Bar *b, const MixRule *ra, const MixState *ma, const MixRule *rb, const MixState *mb);

#endif
