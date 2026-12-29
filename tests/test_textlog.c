/* The log of past lines: order, the limit of thirty, scrolling, going back, letters that are longer than a byte. */
#include <stdio.h>
#include <string.h>
#include "../source/textlog.h"
#define CHECK(c) do { n++; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
static int n, bad;
static TextLog l;
int main(void) {
    textlog_clear(&l);
    CHECK(!textlog_get(&l, 0)); textlog_undo(&l); CHECK(l.n == 0);
    textlog_open(&l); CHECK(!textlog_up(&l) && !textlog_down(&l) && textlog_bar(&l) == 0);
    textlog_add(&l, "Jill", "one"); textlog_add(&l, "", "two"); textlog_add(&l, "Jill", "");
    CHECK(l.n == 2 && !strcmp(textlog_get(&l, 0), "two") && !strcmp(textlog_get(&l, 1), "Jill: one") && !textlog_get(&l, 2));
    textlog_undo(&l); CHECK(l.n == 1 && !strcmp(textlog_get(&l, 0), "Jill: one"));
    textlog_clear(&l);
    for (int i = 0; i < 100; i++) {
        char b[16]; snprintf(b, sizeof b, "%d", i); textlog_add(&l, "", b);
        int have = i + 1 < TEXTLOG_MAX ? i + 1 : TEXTLOG_MAX;
        CHECK(l.n == have && !strcmp(textlog_get(&l, 0), b) && !textlog_get(&l, have));
        snprintf(b, sizeof b, "%d", i + 1 - have); CHECK(!strcmp(textlog_get(&l, have - 1), b));
        textlog_open(&l); int k = 0; while (textlog_up(&l)) k++;
        CHECK(k == (have > 3 ? have - 3 : 0) && textlog_bar(&l) == (have > 3 ? 1.0f : 0.0f));     /* up to the oldest and no further */
        CHECK(have < 3 || textlog_get(&l, l.top + 2) == textlog_get(&l, have - 1));
        while (textlog_down(&l)) k--;
        CHECK(k == 0 && l.top == 0);
    }
    for (int pad = 0; pad < 4; pad++) {                                 /* too long: cut, and never inside a letter */
        static char big[3000]; int o = 0;
        for (int i = 0; i < pad; i++) big[o++] = 'a';
        while (o < 2900) { big[o++] = (char)0xD0; big[o++] = (char)0x96; }
        big[o] = 0; textlog_add(&l, "", big);
        const char *g = textlog_get(&l, 0); size_t z = strlen(g);
        CHECK(z >= TEXTLOG_LEN - 3 && z < TEXTLOG_LEN && (z - (size_t)pad) % 2 == 0 && !strncmp(g, big, z));
    }
    printf("log of past lines: %d checks, %d failed\n", n, bad);
    return bad != 0;
}
