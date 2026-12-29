/* Play every day from the first customer to closing time with the real scripts, serving one fixed drink. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../source/bar.h"
#include "../source/script.h"

static MixRule R[128]; static int NR;

int main(int argc, char **argv) {
    const char *data = argc > 1 ? argv[1] : "build_data/romfs";
    int verbose = argc > 2;
    char p[300]; StoryTable story; snprintf(p, sizeof p, "%s/story.tsv", data); assert(story_load(&story, p) > 1000);
    snprintf(p, sizeof p, "%s/drinks.tsv", data); NR = mix_load_rules(R, 128, p); assert(NR == 59);
    int bad = 0;
    static Bar b;
  for (int run = 0; run < 1 + NR; run++) {          /* run 0: each day by itself; then the whole game in a row, flags kept, starting from each drink */
    int kept = 0;
    static const int DAYS[] = { -2, -3, -4, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 };
    for (int di = 0; di < 22; di++) {
        int day = DAYS[di];
        if (run && day < 1) continue;
        if (!run) bar_init(&b, &story, day, day == 1 ? 0 : 1, 1);
        else { if (day == 1) memset(&b, 0, sizeof b); bar_next_day(&b, &story, day, day == 1 ? 0 : 1, 1); }
        MixState mx; mix_reset(&mx);
        int scenes = 0, drinks = 0, breaks = 0, customers = 1, last = b.client, guard = 0;
        char seen[4000][48]; int nseen = 0, repeats = 0, missing = 0;
        while (b.phase != BAR_DONE && guard++ < 800) {
            if (b.phase == BAR_BREAK) { breaks++; bar_break_done(&b); }
            else if (b.phase == BAR_MIX) { drinks++; b.fails = 0; /* whole days here: nobody is sent home */ bar_serve(&b, &R[(drinks + run) % NR], &mx); }
            else {
                char key[48]; snprintf(key, sizeof key, "%.30s:%d", b.script, b.pointer);
                for (int i = 0; i < nseen; i++) if (!strcmp(seen[i], key)) { repeats++; break; }
                snprintf(seen[nseen++], 48, "%s", key);
                if (verbose) printf("  d%d c%d s%d %s\n", day, b.client, b.stage, key);
                snprintf(p, sizeof p, "%s/scripts/eng/%s.txt", data, b.script);
                Script sc; int a, e, mix = -1;
                if (script_load(&sc, p) > 0 && script_segment(&sc, b.pointer, &a, &e) == 0) {
                    for (int l = a; l < e; l++) {
                        if (sc.lines[l].has_step) bar_note_step(&b, sc.lines[l].next_step);
                        if (sc.lines[l].has_client) bar_note_client(&b, sc.lines[l].next_client);
                        if (sc.lines[l].juke) bar_note_juke(&b);
                    }
                    mix = sc.lines[e - 1].mix; scenes++;
                } else missing++;
                script_free(&sc);
                bar_scene_done(&b, mix == 1);
            }
            if (b.client != last && b.client > 0) { customers++; last = b.client; }
        }
        kept = b.ctx.n;
        if (!run || b.phase != BAR_DONE || missing) printf("day %2d: %3d scenes, %2d drinks, %d customers, %d break, repeated %d, missing %d, ended at client %d stage %d%s\n",
               day, scenes, drinks, customers, breaks, repeats, missing, b.client, b.stage, b.phase == BAR_DONE ? "" : "  <-- DID NOT END");
        if (b.phase != BAR_DONE || missing) bad++;
    }
    if (run) { assert(kept > 40 && kept < CTX_MAX && ctx_get(&b.ctx, "stel1") && ctx_get(&b.ctx, "ing1")); }
  }
    if (!bad) printf("the whole game in a row with choices kept: %d playthroughs OK\n", NR);
    story_free(&story);
    return bad != 0;
}
