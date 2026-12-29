/* The TV and the opening.  test_extras            the rules
 *                          test_extras table      "channel day picture" for every channel and day, for tools/tvvm.py */
#include "../source/extras.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    static const char *const N[TV_PICS] = { "tvoff_spr", "burrito_channel_spr", "wk_channel_spr", "dollar_channel_spr", "news_channel_spr", "yiik_channel_spr", "toku_channel_spr",
        "mwj_channel_spr", "hassy_channel_spr", "ramen_channel_spr", "wrestle_channel_spr", "no_signal_spr", "anna_channel" };
    Tv t;
    if (argc > 1 && !strcmp(argv[1], "table")) {
        for (int c = 0; c < 10; c++) for (int d = 0; d < 20; d++) { memset(&t, 0, sizeof t); t.ch = c; t.day = d; printf("%d %d %s\n", c, d, N[tv_pic(&t)]); }
        return 0;
    }
    int visits = 0, seen[10] = { 0 };
    for (unsigned s = 0; s < 40000; s++) {
        int day = (int)(s % 19) + 1;
        tv_start(&t, day, 1, s * 7919u);
        assert(t.ch >= 0 && t.ch < 10 && t.anna_ch >= 0 && t.anna_ch < 12);
        seen[t.ch]++; visits += t.can_anna;
    }
    for (int i = 0; i < 10; i++) assert(seen[i] > 3000 && seen[i] < 5000);
    assert(visits > 1600 && visits < 2700);                      /* about 1 in 19 */
    tv_start(&t, 0, 0, 5); assert(tv_pic(&t) == TV_NOSIGNAL);
    memset(&t, 0, sizeof t); t.day = 14;
    tv_turn(&t, -1); assert(t.ch == 9 && tv_pic(&t) == TV_OFF); tv_turn(&t, 1); assert(t.ch == 0);
    tv_set(&t, 6); tv_turn(&t, 1); assert(t.ch == 6);            /* the story holds it */
    tv_unlock(&t); tv_turn(&t, 1); assert(t.ch == 7);
    tv_anna(&t); assert(tv_pic(&t) == TV_ANNA); tv_turn(&t, 1); assert(t.ch == 7);
    for (int i = 0; i < 200; i++) tv_tick(&t);
    assert(tv_pic(&t) == TV_WRESTLE); tv_turn(&t, 1); assert(t.ch == 8);
    memset(&t, 0, sizeof t); t.day = 3; t.can_anna = 1; t.anna_ch = 2;   /* she waits on the third channel */
    tv_tick(&t); assert(!t.anna_t); tv_turn(&t, 1); tv_turn(&t, 1); tv_tick(&t); assert(tv_pic(&t) == TV_ANNA);
    for (int i = 0; i < 200; i++) tv_tick(&t);
    assert(tv_pic(&t) == TV_NEWS); tv_tick(&t); assert(tv_pic(&t) == TV_NEWS);          /* once */
    memset(&t, 0, sizeof t); t.ch = 1; t.since = 100000; assert(tv_frame(&t, 7) == 6);   /* plays once and stays */
    /* the opening: every page has its words, they never overlap a gap, and it ends */
    int shown[10] = { 0 }, last = -1, p = 0, dark = 0, f = 0, w;
    for (; (w = intro_at(f, &p, &dark)) >= 0; f++) { assert(p >= 0 && p < 10 && dark >= 0 && dark <= 10 && p >= last && p - last <= 1); last = p; if (w) { shown[p]++; if (p < 9) assert(dark == 0); } }
    for (int i = 0; i < 10; i++) assert(shown[i] >= 200);
    assert(shown[1] == 360 && shown[9] == 300);
    printf("the TV's channels and the opening (%d s) OK\n", f / 60);
    return 0;
}
