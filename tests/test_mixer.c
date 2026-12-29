#include "../source/mixer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static MixRule R[128];
static int NR;
static const char *run(int a, int b, int c, int d, int e, int age, int otr, int blend) {
    MixState s; mix_reset(&s);
    int v[5] = {a, b, c, d, e};
    for (int i = 0; i < 5; i++) for (int k = 0; k < v[i]; k++) assert(mix_add(&s, i));
    s.age = age; s.otr = otr; s.mixed = !blend; s.failed = blend;
    const MixRule *r = mix_match(R, NR, &s);
    return r ? r->name : "failed";
}
int main(int argc, char **argv) {
    int n = NR = mix_load_rules(R, 128, argc > 1 ? argv[1] : "build_data/romfs/drinks.tsv");
    assert(n == 59);
    assert(!strcmp(run(2, 0, 1, 0, 0, 0, 0, 0), "Sugar Rush"));
    assert(!strcmp(run(4, 0, 2, 0, 3, 0, 0, 0), "Sugar Rush"));      /* big, alcoholic variant */
    assert(!strcmp(run(4, 4, 4, 4, 4, 0, 1, 0), "Zen Star"));
    assert(!strcmp(run(5, 5, 2, 3, 3, 1, 0, 0), "P. Woman"));
    assert(!strcmp(run(0, 6, 1, 4, 2, 0, 0, 1), "Marsblast"));        /* blended */
    assert(!strcmp(run(0, 6, 1, 4, 2, 0, 0, 0), "failed"));           /* same ingredients, only mixed */
    assert(!strcmp(run(1, 0, 0, 0, 0, 0, 0, 0), "failed"));
    MixState s; mix_reset(&s);
    for (int i = 0; i < 20; i++) assert(mix_add(&s, i % 5));
    assert(!mix_add(&s, 0) && s.total == 20);                          /* shaker cap */
    puts("mixer tests OK");
    return 0;
}
