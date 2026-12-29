/* The two days that leave the bar (the game's rooms codec_room, sunday1 and sunday2).
 * Day 6: a video call with Dana, then beers on the balcony; what is said depends on how many Jill has had.
 * Day 13: truth or dare, where Jill picks a person three times, then a video call with Alma.
 * Steps are the game's cur_stage; which scene belongs to a step comes from day6control and day13control. */
#ifndef VA11_SUNDAY_H
#define VA11_SUNDAY_H
typedef enum { SUN_PLAY, SUN_PICK, SUN_END } SunStep;
typedef enum { SUN_CALL, SUN_BALCONY, SUN_TABLE } SunPlace;
typedef enum { PICK_NONE, PICK_DORO, PICK_ALMA, PICK_DANA, PICK_GIL, PICK_DOG } SunPick;
typedef struct {
    int day, step;
    SunPlace place;
    int stella_ok;               /* both of Stella's day 3 orders were served right (stel1, stel2) */
    int beers, cans, level;      /* finished cans, cans left, % left in the open one */
    int drunk;                   /* all twelve were drunk by the end (the game's jilldrunk1) */
    SunPick pick;                /* the last person picked */
    int dog_done;                /* the dog can be picked only once */
} Sunday;
void sunday_start(Sunday *s, int day, int stella_ok);
/* what happens now: SUN_PLAY sets *pointer (a scene of the day's script); SUN_PICK waits for sunday_pick */
SunStep sunday_next(Sunday *s, int *pointer);
int sunday_can_pick(const Sunday *s, SunPick who);
int sunday_pick(Sunday *s, SunPick who);      /* the scene to play, or 0 if that person cannot be picked now */
void sunday_scene_done(Sunday *s, int has_step, int step);
/* Days 8, 9, 12 and 18: a call in the middle of the shift, on the same screen; its scene comes from the bar's story table. */
int sunday_is_call(int day, int client, int stage);
const char *sunday_caller(int day);           /* who is on the line, by the name scripts use for whoever talks; NULL = no call that day */
void sunday_start_call(Sunday *s, int day);
/* the DRINK! button: 0 = no beer left, 1 = a sip, 2 = a new can was opened */
int sunday_drink(Sunday *s);
#endif
