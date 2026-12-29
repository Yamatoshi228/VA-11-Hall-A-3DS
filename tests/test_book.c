/* The recipe book: its lists, moving around in it, and which bottles are on the shelf.  With "dump" it prints the tables for tools/bookvm.py. */
#include "../source/book.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int has(const BookBottle *s, int n, BookBottle b) { for (int i = 0; i < n; i++) if (s[i] == b) return 1; return 0; }
int main(int argc, char **argv) {
    int l[BOOK_LIST]; BookBottle sh[3];
    if (argc > 1 && !strcmp(argv[1], "dump")) {
        book_language(argc > 2);
        for (int t = 0; t < 3; t++) for (int g = 0; g < book_groups((BookTab)t); g++) {
            printf("%d\t%s", t, book_group_name((BookTab)t, g));
            for (int i = 0, n = book_list((BookTab)t, g, l); i < n; i++) printf("\t%d=%s", l[i], book_drink_name(l[i]));
            printf("\n"); }
        return 0;
    }
    /* every page can be reached by name and by type exactly once */
    for (int ru = 1; ru >= 0; ru--) for (int t = 0; t < 3; t++) {        /* the Russian lists, then the English ones */
        book_language(ru);
        int seen[BOOK_PAGES + 1] = {0}, all = 0;
        for (int g = 0; g < book_groups((BookTab)t); g++) for (int i = 0, n = book_list((BookTab)t, g, l); i < n; i++) { assert(l[i] >= 1 && l[i] <= BOOK_PAGES && !seen[l[i]]++); all++; }
        assert(all == (t == TAB_FLAVOR && !ru ? 23 : 24));              /* the game's flavors leave out Piano Man */
    }
    for (int g = 0; g < 8; g++) for (int i = 0, n = book_list(TAB_NAME, g, l); i < n; i++) assert(book_drink_name(l[i])[0] == book_group_name(TAB_NAME, g)[0]);
    /* the shelf */
    assert(book_bottles(1, 1, 0, sh) == 1 && sh[0] == BK_FED);
    assert(book_bottles(4, 1, 1, sh) == 2 && has(sh, 2, BK_TEA) && !has(sh, 2, BK_RUM));
    assert(book_bottles(5, 0, 0, sh) == 2 && has(sh, 2, BK_ABS) && !has(sh, 2, BK_RUM));
    assert(book_bottles(5, 1, 1, sh) == 3 && has(sh, 3, BK_RUM) && !has(sh, 3, BK_ABS));
    /* from the welcome page to Bloom Light, on to the next page, and back to the list */
    Book b; book_reset(&b);
    assert(b.view == BOOK_HOME && book_input(&b, BKEY_DOWN, sh, 3) == BOOK_NOTHING);
    assert(book_input(&b, BKEY_NEXT, sh, 3) == BOOK_TAB && b.view == BOOK_INDEX && b.tab == TAB_NAME);
    assert(book_input(&b, BKEY_A, sh, 3) == BOOK_PICK && b.in_drinks);
    for (int i = 0; i < 3; i++) assert(book_input(&b, BKEY_DOWN, sh, 3) == BOOK_PICK);
    assert(book_input(&b, BKEY_A, sh, 3) == BOOK_OPEN && b.view == BOOK_PAGE && !strcmp(book_drink_name(b.page), "Bloom Light"));
    assert(book_input(&b, BKEY_RIGHT, sh, 3) == BOOK_PICK && b.page == 5);
    assert(book_input(&b, BKEY_B, sh, 3) == BOOK_PICK && b.view == BOOK_INDEX && b.in_drinks && b.drink == 3);
    /* pages stop at both ends */
    b.view = BOOK_PAGE; b.page = 1; assert(book_input(&b, BKEY_LEFT, sh, 3) == BOOK_NOTHING && b.page == 1);
    b.page = 24; assert(book_input(&b, BKEY_RIGHT, sh, 3) == BOOK_NOTHING && b.page == 24);
    /* the letters are a 2 x 4 grid; every bottle on the shelf can be reached from every other */
    book_reset(&b); book_input(&b, BKEY_A, sh, 3);
    book_input(&b, BKEY_RIGHT, sh, 3); book_input(&b, BKEY_DOWN, sh, 3); assert(b.group[0] == 3 && !b.in_drinks);
    book_input(&b, BKEY_RIGHT, sh, 3); assert(b.in_drinks);
    for (int day = 1; day < 8; day += 5) for (int m = 0; m < 4; m++) {
        int n = book_bottles(day, m & 1, m >> 1, sh);
        for (int from = 0; from < n; from++) {
            int got = 1 << from;
            for (int round = 0; round < 4; round++) for (int i = 0; i < n; i++) if (got >> i & 1) for (int k = 1; k <= 8; k <<= 1) {
                book_reset(&b); book_input(&b, BKEY_PREV, sh, n); assert(b.tab == TAB_BOTTLES); b.bottle = i; book_input(&b, k, sh, n); got |= 1 << b.bottle; }
            assert(got == (1 << n) - 1);
        }
        assert(book_input(&b, BKEY_A, sh, n) == BOOK_TAKE);
    }
    /* any keys in any order never leave the tables */
    unsigned r = 7; book_reset(&b);
    for (int i = 0; i < 200000; i++) {
        r = r * 1103515245u + 12345u;
        int n = book_bottles((int)(r >> 20) % 20, r >> 9 & 1, r >> 10 & 1, sh);
        book_input(&b, 1 << (r >> 16 & 7), sh, n);
        assert(b.page >= 1 && b.page <= BOOK_PAGES && b.drink >= 0 && b.bottle >= 0 && b.bottle < 3);
        if (b.view == BOOK_INDEX && b.tab != TAB_BOTTLES) assert(b.group[b.tab] < book_groups(b.tab) && b.drink < book_list(b.tab, b.group[b.tab], l));
    }
    printf("recipe book: lists, pages, bottles OK\n");
    return 0;
}
