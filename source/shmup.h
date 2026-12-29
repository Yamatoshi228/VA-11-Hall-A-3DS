/* Model Warrior Julianne, the game on the CRT console of Jill's room (pure C).  Everything is counted in the game's own units:
 * a 640x360 screen of which the part from (80,20) to (560,340) is seen, 60 steps a second. */
#ifndef VA11_SHMUP_H
#define VA11_SHMUP_H

#define SHMUP_FOES 320
#define SHMUP_SHOTS 64
#define SHMUP_BALLS 320
#define SHMUP_FX 48
enum { SHMUP_TITLE, SHMUP_PLAY, SHMUP_OVER, SHMUP_LEAVE };                                   /* where the player is */
enum { SHK_UP = 1, SHK_DOWN = 2, SHK_LEFT = 4, SHK_RIGHT = 8, SHK_FIRE = 16, SHK_SLOW = 32,       /* held */
       SHK_YES = 64, SHK_NO = 128 };                                                          /* pressed now */
enum { SHS_SHOT = 1, SHS_BOOM = 2, SHS_HURT = 4, SHS_ITAI1 = 8, SHS_ITAI2 = 16, SHS_DEAD = 32, SHS_START = 64 };   /* sounds of this step */
enum { SHF_BOOM, SHF_BOOMLEFT, SHF_HIT };

typedef struct { float x, y, vx, vy; int kind, hp, met, clock, flash, alive; } ShmupFoe;      /* kind 0-2; clock: steps since it reached the screen */
typedef struct { float x, y, vx, vy; int age, alive; } ShmupShot;
typedef struct { float x, y; int kind, age, alive; } ShmupFx;
typedef struct {
    int state, t;                        /* t: steps in this state */
    int curtain;                         /* half steps of the pink curtain: 0 = none, > 0 closing (1-18), < 0 opening (-18 to -1) */
    int next;                            /* the state behind the closing curtain */
    /* the level as it is written down */
    int nlevel; struct { int kind; float x, y; } level[SHMUP_FOES];
    char word[4][80];                    /* the question at the console, yes, no, and what is said after the victory */
    /* the level as it is played */
    ShmupFoe foe[SHMUP_FOES]; int nfoe;
    ShmupShot shot[SHMUP_SHOTS], ball[SHMUP_BALLS];
    ShmupFx fx[SHMUP_FX];
    float x, y; int hp, alive, reload, itai, dead_t;
    struct { float x, y, vx; int hp, met, clock, flash, alive; float count; float gun_y; int gun_v, gun_on, gun_t, wait[5]; } boss;
    int won, won_t, blastoff, text;      /* won_t: steps since the boss fell; text: the victory words are up */
    int done;                            /* the boss was beaten since this was loaded */
} Shmup;

int  shmup_load(Shmup *s, const char *path);          /* the level and the words; number of enemies, or -1 */
void shmup_begin(Shmup *s);                           /* the title */
unsigned shmup_step(Shmup *s, unsigned keys);         /* 1/60 s; returns the sounds */
int  shmup_music(const Shmup *s);                     /* the level's music plays */
float shmup_dark(const Shmup *s);                     /* how far the picture has gone black behind the winner, 0..1 */
#endif
