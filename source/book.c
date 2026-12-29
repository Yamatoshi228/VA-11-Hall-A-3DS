#include "book.h"
#include <string.h>

static const char *const NAME[BOOK_PAGES] = {
    "Bad Touch", "Beer", "Bleeding Jane", "Bloom Light", "Blue Fairy", "Brandtini", "Cobalt Velvet", "Crevice Spike", "Fluffy Dream",
    "Fringe Weaver", "Frothy Water", "Grizzly Temple", "Gut Punch", "Marsblast", "Mercuryblast", "Moonblast", "Piano Man", "Piano Woman",
    "Piledriver", "Sparkle Star", "Sugar Rush", "Sunshine Cloud", "Suplex", "Zen Star" };
/* The game leaves Piano Man out of the flavors, so it is not here either. */
static const struct { const char *name; int page[BOOK_LIST]; } LIST[3][8] = {
    { {"B", {1, 2, 3, 4, 5, 6}}, {"C", {7, 8}}, {"F", {9, 10, 11}}, {"G", {12, 13}},
      {"M", {14, 15, 16}}, {"P", {17, 18, 19}}, {"S", {20, 21, 22, 23}}, {"Z", {24}} },
    { {"Sweet Drinks", {21, 20, 5, 16, 6, 18}}, {"Bitter Drinks", {22, 13, 19, 23, 12}}, {"Sour Drinks", {9, 8, 1, 15, 24}},
      {"Spicy Drinks", {14, 3, 4}}, {"Bubbly Drinks", {2, 11, 7, 10}} },
    { {"Girly Drinks", {21, 20, 5, 9, 22, 16}}, {"Manly Drinks", {13, 19, 23, 14, 8}}, {"Classic Drinks", {2, 3, 11}},
      {"Classy Drinks", {1, 6, 7, 10, 15}}, {"Promo Drinks", {12, 4, 24, 17, 18}} } };

/* The Russian game orders its pages by the Russian names; the names here stay English, for the app to look up. */
static const unsigned char RU_PAGE[BOOK_PAGES] = { 20, 10, 6, 16, 14, 15, 5, 12, 22, 9, 3, 19, 11, 17, 18, 2, 1, 21, 4, 7, 8, 24, 23, 13 };      /* the English page of the same drink */
static const unsigned char RU_LIST[3][8][BOOK_LIST] = {
    { {1, 2, 3}, {4, 5, 6}, {7, 8}, {9}, {10, 11}, {12, 13, 14, 15, 16, 17}, {18, 19, 20, 21, 22, 23}, {24} },
    { {1, 3, 4, 7, 15, 18}, {8, 9, 12, 23, 24}, {6, 10, 14, 17, 22, 21}, {5, 11, 19}, {2, 13, 16, 20} },
    { {1, 4, 7, 9, 10, 18}, {5, 12, 21, 23, 24}, {11, 13, 16}, {2, 3, 6, 17, 20}, {8, 14, 15, 19, 22} } };
static int russian;
void book_language(int ru) { russian = ru; }

void book_reset(Book *b) { memset(b, 0, sizeof *b); b->page = 1; }
int book_groups(BookTab tab) { return tab == TAB_NAME ? 8 : tab == TAB_BOTTLES ? 0 : 5; }
const char *book_group_name(BookTab tab, int g) { return g >= 0 && g < book_groups(tab) ? LIST[tab][g].name : ""; }
const char *book_drink_name(int page) { return page >= 1 && page <= BOOK_PAGES ? NAME[(russian ? RU_PAGE[page - 1] : page) - 1] : ""; }

int book_list(BookTab tab, int g, int out[BOOK_LIST]) {
    int n = 0;
    if (g < 0 || g >= book_groups(tab)) return 0;
    if (russian) { while (n < BOOK_LIST && RU_LIST[tab][g][n]) { out[n] = RU_LIST[tab][g][n]; n++; } return n; }
    while (n < BOOK_LIST && LIST[tab][g].page[n]) { out[n] = LIST[tab][g].page[n]; n++; }
    return n;
}

int book_bottles(int day, int stella_ok, int have_tea, BookBottle out[3]) {
    int n = 0;
    if (day >= 5) out[n++] = stella_ok ? BK_RUM : BK_ABS;
    out[n++] = BK_FED;
    if (have_tea) out[n++] = BK_TEA;
    return n;
}
const char *book_bottle_id(BookBottle b) { static const char *const ID[4] = { "abs", "rum", "fed", "tea" }; return ID[b]; }

static BookEvent pick_group(Book *b, int g) {
    if (g < 0 || g >= book_groups(b->tab) || g == b->group[b->tab]) return BOOK_NOTHING;
    b->group[b->tab] = g; b->drink = 0;
    return BOOK_PICK;
}

BookEvent book_input(Book *b, int k, const BookBottle *shelf, int nshelf) {
    if (k & (BKEY_PREV | BKEY_NEXT)) {
        int step = k & BKEY_NEXT ? 1 : 3;
        b->tab = b->view == BOOK_HOME ? (k & BKEY_NEXT ? TAB_NAME : TAB_BOTTLES) : (BookTab)((b->tab + step) % 4);
        b->view = BOOK_INDEX; b->in_drinks = b->drink = b->bottle = 0;
        return BOOK_TAB;
    }
    if (b->view == BOOK_HOME) {
        if (!(k & BKEY_A)) return BOOK_NOTHING;
        b->view = BOOK_INDEX; b->tab = TAB_NAME; b->in_drinks = b->drink = 0;
        return BOOK_TAB;
    }
    if (b->view == BOOK_PAGE) {
        if (k & BKEY_B) { b->view = BOOK_INDEX; return BOOK_PICK; }                     /* back to the list it was opened from */
        if ((k & BKEY_LEFT) && b->page > 1) { b->page--; return BOOK_PICK; }
        if ((k & BKEY_RIGHT) && b->page < BOOK_PAGES) { b->page++; return BOOK_PICK; }
        return BOOK_NOTHING;
    }
    if (b->tab == TAB_BOTTLES) {
        int old = b->bottle;
        if (nshelf <= 0) return BOOK_NOTHING;
        if (b->bottle >= nshelf) b->bottle = old = 0;
        if (k & BKEY_A) return BOOK_TAKE;
        if (k & (BKEY_LEFT | BKEY_RIGHT | BKEY_UP | BKEY_DOWN)) {                       /* to the nearest bottle on that side */
            int at = (int)shelf[b->bottle], side = (k & (BKEY_LEFT | BKEY_RIGHT)) != 0, best = -1;
            int want = k & (BKEY_RIGHT | BKEY_DOWN) ? 1 : 0, now = side ? at & 1 : at >> 1;
            for (int i = 0; i < nshelf && now != want; i++) {
                int to = (int)shelf[i];
                if ((side ? to & 1 : to >> 1) != want) continue;
                if (best < 0 || (side ? (to >> 1) == (at >> 1) : (to & 1) == (at & 1))) best = i;
            }
            if (best >= 0) b->bottle = best;
        }
        return b->bottle != old ? BOOK_PICK : BOOK_NOTHING;
    }
    int list[BOOK_LIST], n = book_list(b->tab, b->group[b->tab], list), g = b->group[b->tab], letters = b->tab == TAB_NAME;
    if (b->in_drinks) {
        if (k & BKEY_A) { b->page = list[b->drink]; b->view = BOOK_PAGE; return BOOK_OPEN; }
        if (k & (BKEY_LEFT | BKEY_B)) { b->in_drinks = 0; return BOOK_PICK; }
        if ((k & BKEY_UP) && b->drink > 0) { b->drink--; return BOOK_PICK; }
        if ((k & BKEY_DOWN) && b->drink + 1 < n) { b->drink++; return BOOK_PICK; }
        return BOOK_NOTHING;
    }
    if (k & BKEY_UP) return pick_group(b, g - (letters ? 2 : 1));                       /* the letters stand in two columns */
    if (k & BKEY_DOWN) return pick_group(b, g + (letters ? 2 : 1));
    if ((k & BKEY_LEFT) && letters && (g & 1)) return pick_group(b, g - 1);
    if ((k & BKEY_RIGHT) && letters && !(g & 1)) return pick_group(b, g + 1);
    if (k & (BKEY_RIGHT | BKEY_A)) { b->in_drinks = 1; b->drink = 0; return BOOK_PICK; }
    return BOOK_NOTHING;
}
