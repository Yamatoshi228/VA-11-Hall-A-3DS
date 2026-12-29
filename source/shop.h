/* The hub's shop (pure C). Data comes from romfs/shop.tsv, which the converter builds from the game.
 * What is owned is a bit mask over the item list (bit i = item i). */
#ifndef VA11_SHOP_H
#define VA11_SHOP_H

#define SHOP_MAX 30
#define SHOP_LAYERS 24
#define SHOP_SONGS 64

typedef struct { int price; char flag[24], name[90], desc[460]; } ShopItem;
typedef struct {
    ShopItem item[SHOP_MAX]; int nitems;
    struct { char flag[24], sprite[40]; } layer[SHOP_LAYERS]; int nlayers;     /* room decorations, in drawing order */
    struct { char song[40], flag[24]; } song[SHOP_SONGS]; int nsongs;          /* flag "-" = free */
} Shop;

/* Which exchange (1-based) the apartment shows on a day: the game's introbanter_jill script. bills: 1 subscription, 2 electricity,
 * 4 rent paid. 0 = no line. */
int home_line_for_day(int day, int owns_massager, unsigned bills);
/* What Jill needs that day to keep her mind on the orders (the game's distractioncheck script): a shop flag, or porndl /
 * lightdl / housedl for a paid bill. NULL: nothing, she can focus. */
const char *focus_need(int day);

int shop_load(Shop *s, const char *path);                                     /* 0 on success */
int shop_pages(int ngplus);                                                   /* the last page is for New Game Plus */
int shop_owns(const Shop *s, unsigned owned, const char *flag);
int shop_on_sale(const Shop *s, int i, int day);                               /* the discount beer only comes on day 3 */
int shop_can_buy(const Shop *s, unsigned owned, int funds, int i);
int shop_buy(const Shop *s, unsigned *owned, int *funds, int i);              /* 0 bought; -1 owned, unaffordable or no such item */
int shop_song_unlocked(const Shop *s, unsigned owned, const char *song);      /* songs the table does not list count as free */

#endif
