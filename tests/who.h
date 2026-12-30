/* Who stands in the scene while the lines go by, as main.c does it, to catch someone who talks without being there. */
#ifndef VA11_WHO_H
#define VA11_WHO_H
#include <stdio.h>
#include <string.h>
#include "../source/script.h"

static struct { char obj[NAME_LEN], prefix[16]; } WC[128]; static int NWC;
static int won[16], nwon;                    /* on stage: indexes into WC */
static char wseen[600][96]; static int nwseen, wspoken;
static void who_load(const char *data) {
    char p[400], l[400]; snprintf(p, sizeof p, "%s/index.txt", data);
    FILE *f = fopen(p, "r"); if (!f) return;
    while (fgets(l, sizeof l, f)) if (NWC < 128 && sscanf(l, "chr %39s %15s", WC[NWC].obj, WC[NWC].prefix) == 2) NWC++;
    fclose(f);
}
static void who_hide(const char *pre) {
    for (int i = 0; i < nwon; i++) if (!strncmp(WC[won[i]].prefix, pre, strlen(pre)) || (!strcmp(pre, "sei") && !strcmp(WC[won[i]].prefix, "seimask"))) { won[i] = won[--nwon]; i--; }
}
static void who_note(const char *what, const char *script, int line, const DLine *l) {
    char k[96]; snprintf(k, sizeof k, "%s %.20s line %d: %.20s", what, script, line, l->speaker);
    for (int i = 0; i < nwseen; i++) if (!strcmp(wseen[i], k)) return;
    if (nwseen < 600) snprintf(wseen[nwseen++], 96, "%s", k);
}
/* one line; `line` is only for the report */
static void who_line(const DLine *l, const char *script, int line) {
    if (l->hide_all) nwon = 0;
    for (int i = 0; i < l->nhide; i++) who_hide(l->hide[i]);
    for (int i = 0; i < l->nshow; i++) {
        const char *o = !strcmp(l->show[i].obj, "sprite_brien") ? "sprite_brian" : l->show[i].obj; int c = -1, on = 0;
        for (int k = 0; k < NWC; k++) if (!strcmp(WC[k].obj, o)) c = k;
        if (c < 0) { if (!strncmp(o, "sprite_", 7)) who_note("NO PICTURE", script, line, l); continue; }
        for (int k = 0; k < nwon; k++) on |= won[k] == c;
        if (!on) { if (nwon == 4) who_note("TOO MANY", script, line, l); else won[nwon++] = c; }
    }
    if (l->talker[0] && strcmp(l->talker, "jill")) {
        int on = 0; wspoken++;
        for (int k = 0; k < nwon; k++) on |= !strncmp(WC[won[k]].prefix, l->talker, strlen(l->talker)) || (!strcmp(WC[won[k]].obj, "sprite_doge_a") && !strcmp(l->talker, "rad"));      /* the prologue's dogs */
        if (!on) who_note("NOT THERE", script, line, l);
    }
    for (int i = 0; i < l->ncue; i++) {
        if (l->cue[i].kind == CUE_LEAVE || (l->cue[i].kind == CUE_CARD && strcmp(l->cue[i].name, "anna"))) who_hide(l->cue[i].name);
        if (l->cue[i].kind == CUE_ALL_LEAVE) nwon = 0;
    }
}
#endif
