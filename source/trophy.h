/* The game's achievements (pure C). They belong to the player, not to a save: one small file keeps the ones that were earned. */
#ifndef VA11_TROPHY_H
#define VA11_TROPHY_H
enum { TR_GAME_START, TR_CHAPTER_1, TR_CHAPTER_2, TR_CHAPTER_3, TR_END_GAME, TR_NGPLUS, TR_RUM_GET, TR_SEI, TR_DORO, TR_DEADLINE, TR_DISTRACTION,
    TR_BAD_END, TR_DOROTHY_ENDING, TR_CURRY_ENDING, TR_CONCERT_ENDING, TR_ALMA_ENDING, TR_GOOD_END, TR_CYBERFUNK, TR_CREVICE, TR_RIGHT_WRONG,
    TR_FLAWLESS_DAY, TR_FLAWLESS_GAME, TR_ANNA, TR_DENKO, TR_PLAYLIST, TR_ROOM_BUY, TR_NANOCAMO, TR_JUKEBOX, TR_SHOOTER_FIND, TR_SHOOTER_WIN,
    TR_LEXI, TR_JESS, TR_TOMCAT, TR_PLATINUM, TROPHIES };
typedef struct { const char *id, *name, *text; } Trophy;
extern const Trophy TROPHY[TROPHIES];
typedef struct { unsigned char got[TROPHIES]; int queue[TROPHIES], nqueue; } Trophies;      /* queue: earned just now, still to be announced */
int trophy_earn(Trophies *t, int id);                 /* 1 = it is new; the last one follows by itself */
int trophy_count(const Trophies *t);
int trophy_next(Trophies *t);                         /* takes the next one out of the queue; -1 = none */
int trophy_save(const Trophies *t, const char *path); /* 0 on success */
void trophy_load(Trophies *t, const char *path);      /* unknown lines are skipped; no file = none earned */
#endif
