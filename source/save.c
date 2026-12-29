#include "save.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define MAGIC "VA11DS-SAVE"
#define MAX_FILE 16384
#define MAX_LINE 160

static void slot_path(const char *dir, int slot, int tmp, char *out, size_t n) {
    snprintf(out, n, "%s/slot%02d.%s", dir, slot + 1, tmp ? "tmp" : "sav");
}

int save_mkdirs(const char *dir) {
    char buf[256];
    snprintf(buf, sizeof buf, "%s", dir);
    for (char *p = buf + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            if (strchr(buf, '/') && buf[strlen(buf) - 1] != ':') mkdir(buf, 0777);   /* ignore "already exists" and "sdmc:" itself */
            *p = '/';
        }
    }
    if (mkdir(buf, 0777) != 0 && errno != EEXIST) return -1;
    return 0;
}

static int clean_token(const char *s, size_t max, int allow_eq) {
    size_t n = strlen(s);
    if (n == 0 || n >= max) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 32 || c == 127 || c == '|' || (!allow_eq && c == '=')) return 0;
    }
    return 1;
}

int save_write(const char *dir, int slot, const SaveData *d) {
    if (slot < 0 || slot >= SAVE_SLOTS) return -1;
    if (save_mkdirs(dir) != 0) return -1;
    char tmp[300], fin[300];
    slot_path(dir, slot, 1, tmp, sizeof tmp);
    slot_path(dir, slot, 0, fin, sizeof fin);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    fprintf(f, "%s %d\n", MAGIC, SAVE_VERSION);
    fprintf(f, "when=%lld\nday=%d\nclient=%d\nstage=%d\nphase=%d\npointer=%d\ndrunk=%d\ntips=%d\nearned=%d\nfunds=%d\nowned=%u\nbills=%u\nserved=%d\nstage_set=%d\nvolume=%d\n",
            d->when, d->day, d->client, d->stage, d->phase, d->pointer, d->drunk, d->tips, d->earned, d->funds, d->owned, d->bills, d->served, d->stage_set, d->volume);
    if (d->wall || d->table || d->camo) fprintf(f, "wall=%d\ntable=%d\ncamo=%u\n", d->wall, d->table, d->camo);
    fprintf(f, "mistakes=%d\ncareer=%d\nfails=%d\n", d->mistakes, d->career, d->fails);
    if (clean_token(d->script, sizeof d->script, 0)) fprintf(f, "script=%s\n", d->script);
    if (clean_token(d->orders, sizeof d->orders, 0)) fprintf(f, "orders=%s\n", d->orders);
    for (int i = 0; i < d->ctx.n; i++)
        if (clean_token(d->ctx.v[i].key, sizeof d->ctx.v[i].key, 0) && (d->ctx.v[i].val[0] == 0 || clean_token(d->ctx.v[i].val, sizeof d->ctx.v[i].val, 1)))
            fprintf(f, "ctx.%s=%s\n", d->ctx.v[i].key, d->ctx.v[i].val);
    for (int i = 0; i < d->nactors && i < SAVE_MAX_ACTORS; i++)
        if (clean_token(d->actors[i].obj, sizeof d->actors[i].obj, 1))
            fprintf(f, "actor=%s|%d|%s\n", d->actors[i].obj, d->actors[i].x, clean_token(d->actors[i].face, sizeof d->actors[i].face, 1) ? d->actors[i].face : "");
    fprintf(f, "end\n");
    int bad = ferror(f);
    if (fclose(f) != 0) bad = 1;
    if (bad) { remove(tmp); return -1; }
    remove(fin);                                             /* rename() over an existing file is not portable everywhere */
    if (rename(tmp, fin) != 0) { remove(tmp); return -1; }
    return 0;
}

static int in_range(long v, long lo, long hi) { return v >= lo && v <= hi; }

static int parse_int(const char *s, long *out) {
    char *end;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (end == s || *end != 0 || errno) return 0;
    *out = v;
    return 1;
}

int save_read(const char *dir, int slot, SaveData *d) {
    if (slot < 0 || slot >= SAVE_SLOTS) return -1;
    char path[300];
    slot_path(dir, slot, 0, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    static char buf[MAX_FILE + 1];
    size_t n = fread(buf, 1, MAX_FILE + 1, f);
    fclose(f);
    if (n == 0 || n > MAX_FILE) return -1;
    buf[n] = 0;
    memset(d, 0, sizeof *d);
    d->drunk = -1; d->volume = 256;
    int seen_end = 0, seen_day = 0, seen_phase = 0, version = 0;
    char *line = buf;
    for (int ln = 0; line && *line && ln < 200; ln++) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r') line[--len] = 0;
        if (len > MAX_LINE) return -1;
        if (ln == 0) {
            char magic[16]; long v;
            if (sscanf(line, "%15s %ld", magic, &v) != 2 || strcmp(magic, MAGIC)) return -1;
            version = (int)v;
            if (version != SAVE_VERSION) return -1;
        } else if (!strcmp(line, "end")) { seen_end = 1; break; }
        else {
            char *eq = strchr(line, '=');
            if (eq) {
                *eq = 0;
                const char *k = line, *v = eq + 1;
                long x;
                if (!strcmp(k, "when")) { char *e; d->when = strtoll(v, &e, 10); if (*e) return -1; }
                else if (!strcmp(k, "day")) { if (!parse_int(v, &x) || !in_range(x, -4, 19)) return -1; d->day = (int)x; seen_day = 1; }
                else if (!strcmp(k, "client")) { if (!parse_int(v, &x) || !in_range(x, -10, 15)) return -1; d->client = (int)x; }
                else if (!strcmp(k, "stage")) { if (!parse_int(v, &x) || !in_range(x, -3, 31)) return -1; d->stage = (int)x; }
                else if (!strcmp(k, "phase")) { if (!parse_int(v, &x) || !in_range(x, 0, 3)) return -1; d->phase = (int)x; seen_phase = 1; }
                else if (!strcmp(k, "pointer")) { if (!parse_int(v, &x) || !in_range(x, 0, 10000)) return -1; d->pointer = (int)x; }
                else if (!strcmp(k, "drunk")) { if (!parse_int(v, &x) || !in_range(x, -1, 100)) return -1; d->drunk = (int)x; }
                else if (!strcmp(k, "tips")) { if (!parse_int(v, &x) || !in_range(x, -1000000, 100000000)) return -1; d->tips = (int)x; }
                else if (!strcmp(k, "mistakes")) { if (!parse_int(v, &x) || !in_range(x, 0, 100000)) return -1; d->mistakes = (int)x; }
                else if (!strcmp(k, "fails")) { if (!parse_int(v, &x) || !in_range(x, 0, 3)) return -1; d->fails = (int)x; }
                else if (!strcmp(k, "career")) { if (!parse_int(v, &x) || !in_range(x, 0, 100000000)) return -1; d->career = (int)x; }
                else if (!strcmp(k, "earned")) { if (!parse_int(v, &x) || !in_range(x, 0, 100000000)) return -1; d->earned = (int)x; }
                else if (!strcmp(k, "funds")) { if (!parse_int(v, &x) || !in_range(x, 0, 100000000)) return -1; d->funds = (int)x; }
                else if (!strcmp(k, "owned")) { if (!parse_int(v, &x) || !in_range(x, 0, 0x3FFFFFFF)) return -1; d->owned = (unsigned)x; }
                else if (!strcmp(k, "wall")) { if (!parse_int(v, &x) || !in_range(x, 0, 15)) return -1; d->wall = (int)x; }
                else if (!strcmp(k, "table")) { if (!parse_int(v, &x) || !in_range(x, 0, 3)) return -1; d->table = (int)x; }
                else if (!strcmp(k, "camo")) { if (!parse_int(v, &x) || !in_range(x, 0, 0xFFFFF)) return -1; d->camo = (unsigned)x; }
                else if (!strcmp(k, "bills")) { if (!parse_int(v, &x) || !in_range(x, 0, 7)) return -1; d->bills = (unsigned)x; }
                else if (!strcmp(k, "served")) { if (!parse_int(v, &x) || !in_range(x, 0, 100000)) return -1; d->served = (int)x; }
                else if (!strcmp(k, "stage_set")) { if (!parse_int(v, &x) || !in_range(x, 0, 1)) return -1; d->stage_set = (int)x; }
                else if (!strcmp(k, "volume")) { if (!parse_int(v, &x) || !in_range(x, 0, 256)) return -1; d->volume = (int)x; }
                else if (!strcmp(k, "script")) { if (!clean_token(v, sizeof d->script, 0)) return -1; snprintf(d->script, sizeof d->script, "%s", v); }
                else if (!strcmp(k, "orders")) { if (!clean_token(v, sizeof d->orders, 0)) return -1; snprintf(d->orders, sizeof d->orders, "%s", v); }
                else if (!strncmp(k, "ctx.", 4)) {
                    if (d->ctx.n >= CTX_MAX || !clean_token(k + 4, sizeof d->ctx.v[0].key, 0) || (v[0] && !clean_token(v, sizeof d->ctx.v[0].val, 1))) return -1;
                    ctx_set(&d->ctx, k + 4, v);
                } else if (!strcmp(k, "actor")) {
                    if (d->nactors >= SAVE_MAX_ACTORS) return -1;
                    char *p1 = strchr(v, '|'); if (!p1) return -1;
                    char *p2 = strchr(p1 + 1, '|'); if (!p2) return -1;
                    *p1 = 0; *p2 = 0;
                    if (!clean_token(v, sizeof d->actors[0].obj, 1) || !parse_int(p1 + 1, &x) || !in_range(x, -2000, 4000) || strlen(p2 + 1) >= sizeof d->actors[0].face) return -1;
                    SaveActor *a = &d->actors[d->nactors++];
                    snprintf(a->obj, sizeof a->obj, "%s", v); a->x = (int)x; snprintf(a->face, sizeof a->face, "%s", p2 + 1);
                }
                /* unknown keys are ignored, so newer files still load */
            }
        }
        line = nl ? nl + 1 : NULL;
    }
    if (!seen_end || !seen_day || !seen_phase) return -1;          /* truncated or incomplete */
    if (d->phase == BAR_SCENE && (!d->script[0] || d->pointer <= 0)) return -1;
    return 0;
}

void save_info(const char *dir, int slot, SaveInfo *i) {
    static SaveData d;
    memset(i, 0, sizeof *i);
    if (save_read(dir, slot, &d) == 0) { i->valid = 1; i->day = d.day; i->phase = d.phase; i->when = d.when; }
}

int save_delete(const char *dir, int slot) {
    char path[300];
    if (slot < 0 || slot >= SAVE_SLOTS) return -1;
    slot_path(dir, slot, 0, path, sizeof path);
    return remove(path);
}

void save_capture(SaveData *d, const Bar *b, int volume, long long now) {
    memset(d, 0, sizeof *d);
    d->day = b->day; d->client = b->client; d->stage = b->stage; d->phase = (int)b->phase;
    snprintf(d->script, sizeof d->script, "%s", b->script); d->pointer = b->pointer;
    snprintf(d->orders, sizeof d->orders, "%s", b->orders);
    d->drunk = b->drunk; d->tips = b->tips; d->earned = b->earned; d->mistakes = b->mistakes; d->fails = b->fails; d->served = b->served; d->stage_set = b->stage_set;
    d->ctx = b->ctx; d->volume = volume; d->when = now;
}

int save_apply(const SaveData *d, Bar *b, const StoryTable *story) {
    if (!story || d->phase < 0 || d->phase > 3) return -1;
    memset(b, 0, sizeof *b);
    b->story = story;
    b->day = d->day; b->client = d->client; b->stage = d->stage; b->phase = (BarPhase)d->phase;
    snprintf(b->script, sizeof b->script, "%s", d->script); b->pointer = d->pointer;
    snprintf(b->orders, sizeof b->orders, "%s", d->orders);
    b->drunk = d->drunk; b->tips = d->tips; b->earned = d->earned; b->mistakes = d->mistakes; b->fails = d->fails; b->fired = d->fails >= 3; b->served = d->served; b->stage_set = d->stage_set;
    b->ctx = d->ctx;
    return 0;
}

void save_title(const SaveInfo *i, char *out, size_t n) {
    if (!i->valid) { snprintf(out, n, "-- empty --"); return; }
    if (i->day < 0) snprintf(out, n, "Prologue %d", -1 - i->day);
    else if (i->day == 0 && i->phase == BAR_DONE) snprintf(out, n, "NG+");
    else snprintf(out, n, "Day %d- %s", i->day, i->phase == BAR_DONE ? "Break" : "Bar");
}

void save_stamp(long long when, char *out, size_t n) {
    time_t t = (time_t)when;
    struct tm *tm = localtime(&t);
    if (!tm || !strftime(out, n, "%d/%m/%Y %H:%M:%S", tm)) snprintf(out, n, "--");
}
