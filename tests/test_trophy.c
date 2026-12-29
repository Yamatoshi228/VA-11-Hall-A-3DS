/* The trophies: earned once, announced in order, kept in a file, the last one after all the others the game asks for. */
#include <stdio.h>
#include <string.h>
#include "../source/trophy.h"
#define CHECK(c) do { n++; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
static int n, bad;
int main(int argc, char **argv) {
    const char *p = argc > 1 ? argv[1] : "trophies.tmp"; char q[300]; snprintf(q, sizeof q, "%s.new", p);
    Trophies t, u; remove(p); remove(q); trophy_load(&t, p); CHECK(trophy_count(&t) == 0 && trophy_next(&t) == -1);
    for (int i = 0; i < TROPHIES; i++) { CHECK(TROPHY[i].id && TROPHY[i].name[0] && TROPHY[i].text[0]); for (int k = 0; k < i; k++) CHECK(strcmp(TROPHY[i].id, TROPHY[k].id) && strcmp(TROPHY[i].name, TROPHY[k].name)); }
    CHECK(!trophy_earn(&t, -1) && !trophy_earn(&t, TROPHIES));
    CHECK(trophy_earn(&t, TR_DORO) && !trophy_earn(&t, TR_DORO) && trophy_earn(&t, TR_SEI));
    CHECK(trophy_next(&t) == TR_DORO && trophy_next(&t) == TR_SEI && trophy_next(&t) == -1);
    CHECK(trophy_save(&t, p) == 0); trophy_load(&u, p); CHECK(!memcmp(t.got, u.got, sizeof t.got) && u.nqueue == 0);
    CHECK(!rename(p, q)); trophy_load(&u, p); CHECK(trophy_count(&u) == 2);
    FILE *f = fopen(p, "w"); fputs("SEI\r\nnonsense\n\nSEI\n", f); fclose(f); trophy_load(&u, p); CHECK(trophy_count(&u) == 1 && u.got[TR_SEI]);
    CHECK(trophy_save(&t, "no/such/folder/x") != 0);
    for (int i = 0; i < TR_LEXI; i++) { CHECK(!t.got[TR_PLATINUM]); trophy_earn(&t, i); }      /* thirty of them bring the last one */
    CHECK(t.got[TR_PLATINUM] && trophy_count(&t) == 31 && t.queue[t.nqueue - 1] == TR_PLATINUM);
    for (int i = TR_LEXI; i < TROPHIES; i++) trophy_earn(&t, i);
    CHECK(trophy_count(&t) == TROPHIES && TROPHIES == 34);
    CHECK(trophy_save(&t, p) == 0); trophy_load(&u, p); CHECK(trophy_count(&u) == TROPHIES); remove(p); remove(q);
    printf("trophies: %d checks, %d failed\n", n, bad);
    return bad != 0;
}
