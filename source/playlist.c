#include "playlist.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void pl_init(Playlist *p) { memset(p, 0, sizeof *p); p->sel = -1; }

static int valid_name(const char *s) {
    size_t n = strlen(s);
    if (n == 0 || n >= PL_NAME) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || (c >= 'A' && c <= 'Z') || c == '-')) return 0;
    }
    return 1;
}

int pl_add(Playlist *p, const char *name) {
    if (!valid_name(name)) return -1;
    for (int i = 0; i < PL_SLOTS; i++)
        if (!p->slot[i][0]) { snprintf(p->slot[i], PL_NAME, "%s", name); return i; }
    return -1;
}

int pl_tap(Playlist *p, int slot) {
    if (slot < 0 || slot >= PL_SLOTS) return PL_NOTHING;
    if (p->sel < 0) {
        if (!p->slot[slot][0]) return PL_NOTHING;          /* nothing to pick up */
        p->sel = slot;
        return PL_SELECTED;
    }
    int a = p->sel;
    p->sel = -1;
    if (a == slot) { p->slot[slot][0] = 0; return PL_REMOVED; }
    char tmp[PL_NAME];
    memcpy(tmp, p->slot[a], PL_NAME); memcpy(p->slot[a], p->slot[slot], PL_NAME); memcpy(p->slot[slot], tmp, PL_NAME);
    return PL_SWAPPED;                                     /* swapping with an empty slot moves the song */
}

int pl_count(const Playlist *p) {
    int n = 0;
    for (int i = 0; i < PL_SLOTS; i++) n += p->slot[i][0] != 0;
    return n;
}

int pl_names(const Playlist *p, char out[][PL_NAME], int max) {
    int n = 0;
    for (int i = 0; i < PL_SLOTS && n < max; i++)
        if (p->slot[i][0]) { snprintf(out[n], PL_NAME, "%s", p->slot[i]); n++; }
    return n;
}

int pl_save(const Playlist *p, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "VA11DS-PLAYLIST 1\n");
    for (int i = 0; i < PL_SLOTS; i++) fprintf(f, "%d=%s\n", i, valid_name(p->slot[i]) ? p->slot[i] : "");
    fprintf(f, "end\n");
    int bad = ferror(f);
    if (fclose(f) != 0) bad = 1;
    return bad ? -1 : 0;
}

int pl_load(Playlist *p, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    char buf[2048];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    int too_big = fgetc(f) != EOF;
    fclose(f);
    if (n == 0 || too_big) return -1;
    buf[n] = 0;
    Playlist q; pl_init(&q);
    int first = 1, seen_end = 0;
    for (char *line = buf; line && *line; ) {
        char *nl = strchr(line, '\n'); if (nl) *nl = 0;
        size_t len = strlen(line); if (len && line[len - 1] == '\r') line[--len] = 0;
        if (first) { if (strcmp(line, "VA11DS-PLAYLIST 1")) return -1; first = 0; }
        else if (!strcmp(line, "end")) { seen_end = 1; break; }
        else {
            char *eq = strchr(line, '=');
            if (!eq) return -1;
            *eq = 0;
            char *e; long i = strtol(line, &e, 10);
            if (*e || i < 0 || i >= PL_SLOTS) return -1;
            if (eq[1] && !valid_name(eq + 1)) return -1;
            snprintf(q.slot[i], PL_NAME, "%s", eq + 1);
        }
        line = nl ? nl + 1 : NULL;
    }
    if (!seen_end) return -1;
    *p = q;
    return 0;
}
