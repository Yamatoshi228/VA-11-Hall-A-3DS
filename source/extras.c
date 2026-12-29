#include "extras.h"
#include <string.h>

void tv_start(Tv *t, int day, int stage, unsigned seed) {
    memset(t, 0, sizeof *t);
    unsigned r = seed * 1103515245u + 12345u;
    #define RND(n) (int)((r = r * 1103515245u + 12345u) >> 16) % (n)
    t->day = day; t->label = 40;
    t->ch = RND(10);
    t->can_anna = 1 + RND(19) == day;
    t->anna_ch = RND(12);
    #undef RND
    if (day == 0 && stage < 1) t->ch = 6;                     /* no signal in Jill's dream */
}
static void tuned(Tv *t) { t->since = 0; }
void tv_turn(Tv *t, int step) {
    if (t->locked || t->anna_t) return;
    t->ch = (t->ch + step + 10) % 10; t->label = 40; tuned(t);
}
void tv_set(Tv *t, int ch) { if (ch < 0 || ch > 9) return; t->ch = ch; t->locked = 1; tuned(t); }
void tv_unlock(Tv *t) { t->locked = 0; }
void tv_anna(Tv *t) { if (!t->anna_t) { t->anna_t = 200; tuned(t); } }
void tv_tick(Tv *t) {
    if (t->label > 0) t->label--;
    t->since++;
    if (t->anna_t && --t->anna_t == 0) { t->can_anna = 0; t->locked = 0; tuned(t); }
    else if (!t->anna_t && t->can_anna && t->anna_ch == (t->ch == 9 ? 11 : t->ch)) tv_anna(t);
}
TvPic tv_pic(const Tv *t) {
    static const TvPic P[10] = { TV_BURRITO, TV_WK, TV_NEWS, TV_DOLLAR, TV_RAMEN, TV_YIIK, TV_NOSIGNAL, TV_WRESTLE, TV_HASSY, TV_OFF };
    if (t->anna_t) return TV_ANNA;
    if (t->ch == 1 && t->day >= 7) return t->day < 13 ? TV_TOKU : TV_MWJ;      /* the show on channel 2 changes with the story */
    return P[t->ch];
}
int tv_frame(const Tv *t, int count) {
    int s = t->since / 2, f;
    if (count < 2) return 0;
    switch (tv_pic(t)) {
        case TV_WK: f = s / 2; return f < count ? f : count - 1;                 /* these two play once and stay */
        case TV_MWJ: f = s / 4; return f < count ? f : count - 1;
        case TV_RAMEN: f = s / 4; break;
        case TV_WRESTLE: f = s / 10; break;
        case TV_ANNA: f = s; break;
        default: f = s * 3 / 10; break;
    }
    return f % count;
}

int intro_at(int t, int *page, int *dark) {
    static const int END1[3] = { 200, 270, 270 };             /* steps of 1/30 s: when the first text of a scene goes */
    int s = t / 2;
    for (int k = 0; k < 3; k++) {
        int e1 = END1[k], out = e1 + 400;                      /* two more texts of 180 steps, each after a gap of 20 */
        if (s >= out + 66) { s -= out + 66; continue; }
        *dark = s < 30 ? 10 : s < 90 ? 10 - (s - 30) / 6 : s < out ? 0 : (s - out) / 6 > 10 ? 10 : (s - out) / 6;
        int n = s < e1 ? 0 : s < e1 + 200 ? 1 : 2;
        *page = k * 3 + n;
        if (n == 0) return s >= 96;
        return s >= e1 + 20 + (n - 1) * 200 && s < e1 + n * 200;
    }
    *page = 9; *dark = 10;
    return s < 150 ? 1 : s < 216 ? 0 : -1;
}
