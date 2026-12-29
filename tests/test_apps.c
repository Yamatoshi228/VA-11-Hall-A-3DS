/* The phone's apps: which days they open and what they list, Nanocamo's prices and buying, the texts of each language, and saves. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/apps.h"
#include "../source/save.h"
#define CHECK(c) do { n++; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
static int n, bad;

static void texts(const char *dir, const char *sub) {
    char p[300]; snprintf(p, sizeof p, "%s/%sapps.txt", dir, sub);
    FILE *f = fopen(p, "r"); CHECK(f != NULL); if (!f) return;
    static char line[4096]; int have[2][26] = { { 0 } }, words = 0;
    while (fgets(line, sizeof line, f)) {
        CHECK(strlen(line) < 2047 && !strchr(line, '#'));
        char kind[16]; int i, len = 0;
        if (sscanf(line, "%15s %d%n", kind, &i, &len) < 2 || !len) continue;
        len++;                                                    /* the tab */
        if (i == 25) continue;                                    /* the game leaves its last one empty */
        char *say = strchr(line + len, '\t');
        CHECK(say != NULL && i >= 0 && i < 26); if (!say || i < 0 || i > 25) continue;
        if (!strcmp(kind, "word")) words += say > line + len;
        else have[!strcmp(kind, "blog")][i] = say > line + len && (unsigned char)say[1] > 10;
    }
    fclose(f);
    CHECK(words == 4);
    for (int day = 1; day <= 19; day++) for (int r = 0; r < 3; r++) { CHECK(have[0][apps_thread(day, r)]); CHECK(have[1][apps_blog(day, r)]); }
    CHECK(have[0][24]);
}

int main(int argc, char **argv) {
    CHECK(apps_open_on(1) == APP_NEWS); CHECK(apps_open_on(2) == (APP_NEWS | APP_FORUM));
    CHECK(apps_open_on(4) == (APP_NEWS | APP_FORUM | APP_BLOG)); CHECK(apps_open_on(5) == 15);
    for (int d = 1; d < 20; d++) CHECK(!(apps_news_on(d) & ~apps_open_on(d)));                 /* nothing new in an app that is not there */
    CHECK(apps_thread(2, 0) == 3 && apps_thread(2, 2) == 1 && apps_thread(12, 0) == 18 && apps_thread(19, 0) == 23);
    CHECK(apps_blog(3, 0) == 3 && apps_blog(8, 0) == 4 && apps_blog(17, 2) == 3 && apps_blog(18, 0) == 6);
    unsigned seen = 0; long all = 0;
    for (int p = 1; p <= CAMO_PAGES; p++) for (int r = 0; r < 4; r++) { int i = camo_item(p, r); CHECK(i >= 0 && i < 20 && !(seen >> i & 1)); seen |= 1u << i; }
    CHECK(seen == 0xFFFFF && camo_item(0, 0) == -1 && camo_item(6, 0) == -1 && camo_item(1, 4) == -1);
    Camo c = { 0, 0, 0 }; int money = 100;
    CHECK(camo_has(&c, 0) && camo_has(&c, 16) && !camo_has(&c, 1) && camo_is_set(&c, 0) && camo_is_set(&c, 16));
    CHECK(camo_tap(&c, 0, &money, 0) == -2);
    CHECK(camo_tap(&c, 1, &money, 0) == 2 && camo_tap(&c, 1, &money, 1) == -1 && money == 100 && c.wall == 0 && !c.owned);
    money = 100000;
    for (int i = 0; i < 20; i++) {
        if (camo_has(&c, i)) continue;
        int was = money; all += camo_price(i);
        CHECK(camo_tap(&c, i, &money, 0) == 2 && money == was);
        CHECK(camo_tap(&c, i, &money, 1) == 1 && money == was - camo_price(i) && camo_is_set(&c, i) && camo_has(&c, i));
    }
    CHECK(money == 100000 - all && all == 200 * 8 + 200 + 500 * 2 + 900 + 1500 * 2 + 10000 + 300 * 3 && c.wall == 15 && c.table == 3);
    CHECK(camo_tap(&c, 0, &money, 0) == 0 && c.wall == 0 && camo_tap(&c, 16, &money, 0) == 0 && c.table == 0 && money == 100000 - all);
    if (argc > 1) { texts(argv[1], ""); texts(argv[1], "ru/"); }
    if (argc > 2) {                                               /* saves keep the room; older ones have none of it */
        static SaveData a, b; a.day = 9; a.phase = BAR_DONE; a.funds = 5; a.wall = 13; a.table = 2; a.camo = 0x42000;
        CHECK(save_write(argv[2], 0, &a) == 0 && save_read(argv[2], 0, &b) == 0 && b.wall == 13 && b.table == 2 && b.camo == 0x42000);
        a.wall = a.table = 0; a.camo = 0;
        CHECK(save_write(argv[2], 0, &a) == 0 && save_read(argv[2], 0, &b) == 0 && b.wall == 0 && b.table == 0 && b.camo == 0 && b.funds == 5);
        a.wall = 16; CHECK(save_write(argv[2], 0, &a) == 0 && save_read(argv[2], 0, &b) != 0);
        save_delete(argv[2], 0);
    }
    printf("phone apps: %d checks, %d failed\n", n, bad);
    return bad != 0;
}
