/* Small clocks and tables of the original that need no 3DS code: the TV in the bar and the timing of the opening. */
#ifndef VA11_EXTRAS_H
#define VA11_EXTRAS_H

typedef enum { TV_OFF, TV_BURRITO, TV_WK, TV_DOLLAR, TV_NEWS, TV_YIIK, TV_TOKU, TV_MWJ, TV_HASSY, TV_RAMEN, TV_WRESTLE, TV_NOSIGNAL, TV_ANNA, TV_PICS } TvPic;
typedef struct {
    int ch, day;                  /* 0..9; 9 = off */
    int locked;                   /* the story holds the channel */
    int can_anna, anna_ch;        /* one day in nineteen Anna waits on one of the channels */
    int anna_t;                   /* frames she stays */
    int label;                    /* frames "Ch3" shows */
    int since;                    /* frames since the picture came up */
} Tv;
void tv_start(Tv *t, int day, int stage, unsigned seed);      /* the bar is entered */
void tv_turn(Tv *t, int step);                                /* Jill changes the channel */
void tv_set(Tv *t, int ch);                                   /* [CHANNEL:n] */
void tv_unlock(Tv *t);                                        /* [CHANGE:] */
void tv_anna(Tv *t);                                          /* [ANNA:] */
void tv_tick(Tv *t);
TvPic tv_pic(const Tv *t);
int tv_frame(const Tv *t, int count);

/* The opening, t frames in: which page (0-9) is up, how dark the picture is (0 clear .. 10 black).
 * Returns 1 while the page's text shows, 0 in the gaps, -1 when it is over. */
int intro_at(int t, int *page, int *dark);

#endif
