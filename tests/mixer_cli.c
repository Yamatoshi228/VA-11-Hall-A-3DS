/* stdin: "aa ba ca da ea age otr mixed failed" per line -> stdout: drink id or "failed" */
#include "../source/mixer.h"
#include <stdio.h>
int main(int argc, char **argv) {
    static MixRule rules[128];
    int n = mix_load_rules(rules, 128, argc > 1 ? argv[1] : "build_data/romfs/drinks.tsv");
    if (n < 0) return 2;
    MixState s; int v[9];
    while (scanf("%d %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8]) == 9) {
        mix_reset(&s);
        for (int i = 0; i < 5; i++) { s.amount[i] = v[i]; s.total += v[i]; }
        s.age = v[5]; s.otr = v[6]; s.mixed = v[7]; s.failed = v[8];
        const MixRule *r = mix_match(rules, n, &s);
        puts(r ? r->id : "failed");
    }
    return 0;
}
