/* Every route through Anna's questions ends, every scene exists, and repeat visits can open all of them. */
#include <assert.h>
#include <stdio.h>
#include "../source/anna.h"
#include "../source/script.h"

static Script sc;
static unsigned seen_ptr; static int routes;

static void walk(Anna a, int depth) {
    assert(depth < 20);
    int ptr, q[3], n;
    AnnaStep k = anna_next(&a, &ptr, q, &n);
    if (k == ANNA_END) { routes++; return; }
    if (k == ANNA_ASK) {
        for (int i = 0; i < n; i++) {
            Anna b = a; int p = anna_ask(&b, q[i]), s, e;
            assert(script_segment(&sc, p, &s, &e) == 0); seen_ptr |= 1u << p;
            int has = 0, step = 0;
            for (int l = s; l < e; l++) if (sc.lines[l].has_step) { has = 1; step = sc.lines[l].next_step; }
            anna_scene_done(&b, has, step);
            walk(b, depth + 1);
        }
        return;
    }
    int s, e, has = 0, step = 0;
    assert(script_segment(&sc, ptr, &s, &e) == 0); seen_ptr |= 1u << ptr;
    for (int l = s; l < e; l++) if (sc.lines[l].has_step) { has = 1; step = sc.lines[l].next_step; }
    anna_scene_done(&a, has, step);
    walk(a, depth + 1);
}

int main(int argc, char **argv) {
    char p[300]; snprintf(p, sizeof p, "%s/scripts/eng/1.2/anna.txt", argc > 1 ? argv[1] : "build_data/romfs");
    assert(script_load(&sc, p) > 100);
    unsigned asked = 0;
    for (int visit = 0; visit < 20 && !(seen_ptr >> 12 & 1); visit++) {
        for (unsigned m = 0; m < 256 && visit; m += 85) { Anna a; anna_start(&a, asked | m); walk(a, 0); }
        Anna a; anna_start(&a, asked); walk(a, 0);
        asked |= 0xFF;
    }
    assert((seen_ptr & 0x1FFEu) == 0x1FFEu);
    printf("Anna's chapter: %d routes walked, all 12 scenes reachable OK\n", routes);
    script_free(&sc);
    return 0;
}
