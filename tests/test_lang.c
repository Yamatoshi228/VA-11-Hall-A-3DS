/* A second language must play exactly like the first: the same scenes, and in each the same portraits, sounds and story steps.
 *   test_lang <scripts/eng> <scripts/rus> <name>... */
#include "../source/script.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned mix(unsigned h, const char *s) { while (*s) h = (h ^ (unsigned char)*s++) * 16777619u; return h; }
static unsigned mixn(unsigned h, int v) { char b[16]; snprintf(b, sizeof b, "|%d", v); return mix(h, b); }
/* everything a scene does, apart from its words and how they are cut into lines ([RES:] may stand on a line of its own or before the words; the app does not use it) */
static unsigned doings(const Script *s, int a, int e) {
    unsigned h = 2166136261u;
    for (int i = a; i < e; i++) {
        const DLine *l = &s->lines[i];
        for (int k = 0; k < l->nshow; k++) h = mixn(mix(h, l->show[k].obj), l->show[k].x);
        for (int k = 0; k < l->nhide; k++) h = mix(h, l->hide[k]);
        for (int k = 0; k < l->nface; k++) h = mix(mix(h, l->face[k].prefix), l->face[k].face);
        for (int k = 0; k < l->ncue; k++) h = mixn(mix(h, l->cue[k].name), l->cue[k].kind);
        h = mix(h, l->order);
        if (l->hide_all) h = mix(h, "hideall");
        if (l->has_step) h = mixn(h, l->next_step);
        if (l->has_client) h = mixn(h, 100 + l->next_client);
        if (l->juke) h = mix(h, "juke");
        if (l->mix >= 0) h = mixn(h, 200 + l->mix);
        if (l->has_dare & 4) h = mixn(h, 300 + l->dare3);
    }
    return h;
}
int main(int argc, char **argv) {
    int scenes = 0, lines = 0, bad = 0;
    for (int i = 3; i < argc; i++) {
        Script s[2] = {{0}, {0}};
        for (int k = 0; k < 2; k++) {
            char p[400]; snprintf(p, sizeof p, "%s/%s.txt", argv[1 + k], argv[i]);
            if (script_load(&s[k], p) <= 0) { printf("cannot read %s\n", p); return 1; }
        }
        for (int q = 0; q < s[0].nptr; q++) {
            int a[2] = {0}, e[2] = {0}, r[2];
            for (int k = 0; k < 2; k++) r[k] = script_segment(&s[k], s[0].ptr_id[q], &a[k], &e[k]);
            if (r[0] != r[1] || (!r[0] && doings(&s[0], a[0], e[0]) != doings(&s[1], a[1], e[1]))) { bad++; printf("%s: scene %d differs\n", argv[i], s[0].ptr_id[q]); }
            scenes++; lines += e[1] - a[1];
        }
        script_free(&s[0]); script_free(&s[1]);
    }
    printf("second language: %d scenes, %d lines, %d differ\n", scenes, lines, bad);
    return bad != 0;
}
