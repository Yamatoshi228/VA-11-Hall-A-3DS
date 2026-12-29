#include "apps.h"

unsigned apps_open_on(int day) {
    return APP_NEWS | (day >= 2 ? APP_FORUM : 0) | (day >= 3 ? APP_BLOG : 0) | (day >= 5 ? APP_CAMO : 0);
}

/* the game's notification_controllers script */
unsigned apps_news_on(int day) {
    unsigned n = 0;
    if (day >= 1 && day <= 18) n |= APP_NEWS;
    if (day >= 2 && day <= 17 && day != 13) n |= APP_FORUM;
    if (day == 3 || day == 8 || day == 13 || day == 18) n |= APP_BLOG;
    return n;
}

int apps_thread(int day, int row) {
    static const signed char BASE[20] = { 0, 0, 0, 3, 4, 7, 7, 10, 11, 12, 13, 14, 15, 15, 16, 17, 18, 19, 19, 20 };
    return 3 - row + BASE[day < 0 ? 0 : day > 19 ? 19 : day];
}

int apps_blog(int day, int row) { return 3 - row + (day >= 18 ? 3 : day >= 13 ? 2 : day >= 8 ? 1 : 0); }

int camo_item(int page, int row) {
    static const signed char ITEM[CAMO_PAGES][4] = { { 1, 2, 3, 4 }, { 5, 0, 6, 7 }, { 8, 9, 10, 11 }, { 12, 13, 14, 15 }, { 17, 18, 19, 16 } };
    return page < 1 || page > CAMO_PAGES || row < 0 || row > 3 ? -1 : ITEM[page - 1][row];
}

int camo_price(int item) {
    if (item >= CAMO_WALLS) return 300;
    return item == 15 ? 10000 : item >= 13 ? 1500 : item == 12 ? 900 : item >= 10 ? 500 : 200;
}

int camo_has(const Camo *c, int item) { return item == 0 || item == CAMO_WALLS || (c->owned >> item & 1u); }
int camo_is_set(const Camo *c, int item) { return item < CAMO_WALLS ? c->wall == item : c->table == item - CAMO_WALLS; }

int camo_tap(Camo *c, int item, int *funds, int confirmed) {
    int bought = 0;
    if (camo_is_set(c, item)) return -2;
    if (!camo_has(c, item)) {
        if (!confirmed) return 2;
        if (*funds < camo_price(item)) return -1;
        *funds -= camo_price(item); c->owned |= 1u << item; bought = 1;
    }
    if (item < CAMO_WALLS) c->wall = item; else c->table = item - CAMO_WALLS;
    return bought;
}
