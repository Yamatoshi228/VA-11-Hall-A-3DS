/* The phone's apps besides the news (pure C): the danger/u/ forum, Kira Miki's blog and Nanocamo, the wallpaper shop. */
#ifndef VA11_APPS_H
#define VA11_APPS_H

enum { APP_FORUM = 1, APP_NEWS = 2, APP_BLOG = 4, APP_CAMO = 8 };
unsigned apps_open_on(int day);          /* which of them are on the phone that day; the others still say "add app" */
unsigned apps_news_on(int day);          /* which have something new, marked with a "!" until they are opened */
int apps_thread(int day, int row);       /* number of the thread / blog page in line 0..2 of the list (newest first) */
int apps_blog(int day, int row);

/* Nanocamo: pages 1-4 sell the 16 wallpapers, page 5 the 4 table covers; 4 lines each. */
#define CAMO_WALLS 16
#define CAMO_TABLES 4
#define CAMO_PAGES 5
typedef struct { int wall, table; unsigned owned; } Camo;        /* what the room shows now; owned: bit = wallpaper, bit 16+ = cover */
int camo_item(int page, int row);                                /* 0-15 wallpaper, 16-19 table cover, -1 no such line */
int camo_price(int item);
int camo_has(const Camo *c, int item);                           /* the grey wall and the first cover were always hers */
int camo_is_set(const Camo *c, int item);
int camo_tap(Camo *c, int item, int *funds, int confirmed);      /* 0 put up, 1 bought and put up, 2 asks to confirm first, -1 not enough money, -2 already up */
#endif
