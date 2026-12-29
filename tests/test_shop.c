#include "../source/shop.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    static Shop s;
    char p[512]; snprintf(p, sizeof p, "%s/shop.tsv", argc > 1 ? argv[1] : "build_data/romfs");
    assert(shop_load(&s, p) == 0);
    assert(s.nitems == 30 && s.nlayers == 16 && s.nsongs == 59);
    for (int i = 0; i < s.nitems; i++) assert(s.item[i].price >= 250 && s.item[i].price <= 2350 && s.item[i].name[0] && s.item[i].desc[0]);
    /* every room layer is something that can actually be bought */
    for (int l = 0; l < s.nlayers; l++) { int found = 0; for (int i = 0; i < s.nitems; i++) found |= !strcmp(s.item[i].flag, s.layer[l].flag); assert(found); }
    /* buying: not without the money, exactly once, money comes off */
    unsigned owned = 0; int funds = s.item[0].price - 1;
    assert(!shop_can_buy(&s, owned, funds, 0) && shop_buy(&s, &owned, &funds, 0) == -1 && owned == 0 && funds == s.item[0].price - 1);
    funds = s.item[0].price + 7;
    assert(shop_buy(&s, &owned, &funds, 0) == 0 && funds == 7 && owned == 1u && shop_owns(&s, owned, s.item[0].flag));
    funds = 100000;
    assert(shop_buy(&s, &owned, &funds, 0) == -1 && funds == 100000);
    assert(shop_buy(&s, &owned, &funds, -1) == -1 && shop_buy(&s, &owned, &funds, 30) == -1);
    /* the third page is only there in New Game Plus, and holds the ten songs */
    assert(shop_pages(0) == 2 && shop_pages(1) == 3 && s.nitems == 30);
    static const char *const P3[10] = { "hopesshop", "eltonsshop", "havenshop", "shootersong", "barshop", "endingshop", "friendlyshop", "gotmeshop", "frontiersong", "ironheartsong" };
    for (int i = 0; i < 10; i++) assert(!strcmp(s.item[20 + i].flag, P3[i]));
    /* the discount beer is not there on the first two days; everything else always is */
    for (int d = 1; d < 5; d++) for (int i = 0; i < s.nitems; i++) assert(shop_on_sale(&s, i, d) == (d > 2 || i != 15));
    assert(!shop_on_sale(&s, 30, 9) && !shop_on_sale(&s, -1, 9));
    /* songs: the free ones, then one more per matching purchase */
    int before = 0, all = 0;
    for (int i = 0; i < s.nsongs; i++) before += shop_song_unlocked(&s, 0, s.song[i].song);
    unsigned everything = (1u << s.nitems) - 1;
    for (int i = 0; i < s.nsongs; i++) all += shop_song_unlocked(&s, everything, s.song[i].song);
    assert(before == 45 && all == 57);                    /* two tracks are only given by story events */
    for (int i = 0; i < s.nitems; i++) {                  /* each song item unlocks exactly one more track */
        int n = 0; for (int k = 0; k < s.nsongs; k++) n += shop_song_unlocked(&s, 1u << i, s.song[k].song);
        assert(n == before || n == before + 1);
    }
    assert(shop_song_unlocked(&s, 0, "welcome_to_valhalla") && !shop_song_unlocked(&s, 0, "hopes_and_dreams") && shop_song_unlocked(&s, 0, "not_a_listed_song"));
    /* the apartment's line for each day, as the game's introbanter_jill picks it with no bills paid */
    static const int want[19] = { 1, 2, 3, 6, 4, 7, 8, 9, 11, 12, 13, 14, 16, 17, 18, 19, 20, 21, 23 };
    for (int d = 1; d <= 19; d++) assert(home_line_for_day(d, 0, 0) == want[d - 1]);
    assert(home_line_for_day(8, 1, 0) == 10 && home_line_for_day(9, 1, 7) == 11 && home_line_for_day(0, 0, 7) == 0 && home_line_for_day(20, 0, 7) == 0);
    assert(home_line_for_day(4, 0, 1) == 5 && home_line_for_day(12, 0, 2) == 15 && home_line_for_day(18, 0, 4) == 22 && home_line_for_day(4, 0, 6) == 6);
    /* what keeps her mind on work is a bill or something the shop sells */
    for (int d = -4; d <= 20; d++) { const char *n = focus_need(d); if (!n) { assert(d < 2 || d == 6 || d == 13 || d > 18); continue; }
        int found = !strcmp(n, "porndl") || !strcmp(n, "lightdl") || !strcmp(n, "housedl"); for (int i = 0; i < s.nitems; i++) found |= !strcmp(s.item[i].flag, n); assert(found); }
    printf("shop tests OK (30 items; %d songs free, %d after buying everything)\n", before, all);
    return 0;
}
