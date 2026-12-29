/* New Game Plus: Anna's opening, what is kept, and its save. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../source/bar.h"
#include "../source/script.h"
#include "../source/save.h"
#ifndef TMPD
#define TMPD "/tmp"
#endif
static const char *data; static StoryTable story; static Bar b;

/* plays day 0 from its first step with the real scripts and lists the scenes */
static int opening(int *seen, int max) {
    int n = 0;
    while (b.phase != BAR_DONE) {
        assert(b.phase == BAR_SCENE && !strcmp(b.script, "anna_script") && n < max);
        seen[n++] = b.pointer;
        char p[300]; snprintf(p, sizeof p, "%s/scripts/eng/%s.txt", data, b.script);
        Script sc; int a, e; assert(script_load(&sc, p) > 0 && script_segment(&sc, b.pointer, &a, &e) == 0 && e > a);
        for (int l = a; l < e; l++) if (sc.lines[l].has_step) bar_note_step(&b, sc.lines[l].next_step);
        script_free(&sc); bar_scene_done(&b, 0);
    }
    return n;
}

int main(int argc, char **argv) {
    data = argc > 1 ? argv[1] : "build_data/romfs";
    char p[300]; snprintf(p, sizeof p, "%s/story.tsv", data); assert(story_load(&story, p) > 1000);
    int seen[8];
    for (int ng = 0; ng < 2; ng++) {
        memset(&b, 0, sizeof b); if (ng) ctx_set(&b.ctx, "ngplus_flag", "1");
        bar_next_day(&b, &story, 0, 1, 0);
        assert(opening(seen, 8) == 2 && seen[0] == (ng ? 51 : 49) && seen[1] == (ng ? 52 : 50));
        /* the flag goes on into the days that follow */
        bar_next_day(&b, &story, 1, 0, 1); bar_next_day(&b, &story, 2, 1, 1);
        assert((ctx_get(&b.ctx, "ngplus_flag") != NULL) == ng);
    }
    /* the save made on the screen after the endings */
    static SaveData d, r; static Bar c; SaveInfo inf; char t[40];
    memset(&b, 0, sizeof b); ctx_set(&b.ctx, "ngplus_flag", "1"); bar_next_day(&b, &story, 0, 1, 0); b.phase = BAR_DONE;
    save_capture(&d, &b, 256, 1700000000LL); d.funds = 4321; d.owned = 0x2A5A5A5u; d.career = 9876; d.bills = 0;
    const char *dir = TMPD "/ngplus_save";
    assert(save_write(dir, 3, &d) == 0 && save_read(dir, 3, &r) == 0 && save_apply(&r, &c, &story) == 0);
    assert(c.day == 0 && c.phase == BAR_DONE && r.funds == 4321 && r.owned == 0x2A5A5A5u && r.career == 9876 && !strcmp(ctx_get(&c.ctx, "ngplus_flag"), "1"));
    save_info(dir, 3, &inf); save_title(&inf, t, sizeof t); assert(!strcmp(t, "NG+"));
    save_delete(dir, 3); remove(dir);
    printf("New Game Plus tests OK (Anna's two openings, the flag, the NG+ save)\n");
    return 0;
}
