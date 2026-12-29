/* Data check: every (script, pointer) the story tables refer to must exist as a segment in the real scripts. */
#include "../source/script.h"
#include "../source/story.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "build_data/romfs";
    char path[256];
    StoryTable t;
    snprintf(path, sizeof path, "%s/story.tsv", dir);
    int n = story_load(&t, path);
    assert(n > 1000);
    char loaded[64][24]; Script sc[64]; int nl = 0, checked = 0, bad = 0, d_total = 0, d_mix1 = 0, m_total = 0, m_mix0 = 0;
    for (int i = 0; i < t.n; i++) {
        const StoryRow *r = &t.rows[i];
        if (!r->script[0] || !r->pointer) continue;
        int k;
        for (k = 0; k < nl && strcmp(loaded[k], r->script); k++) {}
        if (k == nl) {
            snprintf(path, sizeof path, "%s/scripts/eng/%s.txt", dir, r->script);
            assert(nl < 64 && script_load(&sc[nl], path) > 0);
            snprintf(loaded[nl++], 24, "%s", r->script);
        }
        int a, b;
        checked++;
        if (script_segment(&sc[k], r->pointer, &a, &b) == 0 && b > a) { int mx = sc[k].lines[b - 1].mix; if (r->kind == 'd') { d_total++; d_mix1 += mx == 1; } else { m_total++; m_mix0 += mx == 0; } }
        if (script_segment(&sc[k], r->pointer, &a, &b) != 0 || b <= a) { if (bad++ < 5) printf("missing: %s pointer %d (day %d)\n", r->script, r->pointer, r->day); }
    }
    /* spot checks against the raw script1.txt layout (E1 at line 1, E2 at line 37, RES on line 41) */
    for (int k = 0; k < nl; k++) if (!strcmp(loaded[k], "script1")) {
        int a, b; assert(script_segment(&sc[k], 1, &a, &b) == 0 && a == 0 && b > a);
        int a2, b2; assert(script_segment(&sc[k], 4, &a2, &b2) == 0);
        int res = 0; for (int i = a2; i < b2; i++) res += sc[k].lines[i].res; assert(res >= 1);
    }
    printf("story rows %d, scene references checked %d, missing %d\n", t.n, checked, bad);
    printf("scenes started by day rows that end with [XS:mix,1]: %d of %d; reaction scenes that end with [XS:mix,0]: %d of %d\n", d_mix1, d_total, m_mix0, m_total);
    for (int k = 0; k < nl; k++) script_free(&sc[k]);
    story_free(&t);
    return bad != 0;
}
