#include "story.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ctx_clear(StoryCtx *c) { c->n = 0; }
void ctx_set(StoryCtx *c, const char *key, const char *val) {
    for (int i = 0; i < c->n; i++)
        if (!strcmp(c->v[i].key, key)) { snprintf(c->v[i].val, sizeof c->v[i].val, "%s", val); return; }
    if (c->n < CTX_MAX) {
        snprintf(c->v[c->n].key, sizeof c->v[0].key, "%s", key);
        snprintf(c->v[c->n].val, sizeof c->v[0].val, "%s", val);
        c->n++;
    }
}
void ctx_set_int(StoryCtx *c, const char *key, int val) { char b[16]; snprintf(b, sizeof b, "%d", val); ctx_set(c, key, b); }
const char *ctx_get(const StoryCtx *c, const char *key) {
    for (int i = 0; i < c->n; i++) if (!strcmp(c->v[i].key, key)) return c->v[i].val;
    return NULL;
}

static int is_num(const char *s) {
    if (*s == '-') s++;
    if (!*s) return 0;
    for (; *s; s++) if (*s < '0' || *s > '9') return 0;
    return 1;
}

/* one term "var<op>value" ; returns 1 if it holds (or cannot be evaluated) */
static int term_ok(const char *t, size_t len, const StoryCtx *ctx) {
    if (len == 0 || t[0] == '?') return 1;
    char buf[96];
    if (len >= sizeof buf) return 1;
    memcpy(buf, t, len); buf[len] = 0;
    char *op = strpbrk(buf, "=!<>");
    if (!op) return 1;
    char *val = op + 1;
    int code;                                     /* 0 == 1 != 2 >= 3 <= 4 < 5 > */
    if (op[0] == '=' && op[1] == '=') { code = 0; val = op + 2; }
    else if (op[0] == '!' && op[1] == '=') { code = 1; val = op + 2; }
    else if (op[0] == '>' && op[1] == '=') { code = 2; val = op + 2; }
    else if (op[0] == '<' && op[1] == '=') { code = 3; val = op + 2; }
    else if (op[0] == '<') code = 4;
    else if (op[0] == '>') code = 5;
    else return 1;
    *op = 0;
    if (val[0] == '@') {                          /* comparison with another variable */
        const char *rhs = ctx_get(ctx, val + 1);
        val = (char *)(rhs ? rhs : "");
    }
    const char *have = ctx_get(ctx, buf);
    if (!have) have = is_num(val) ? "0" : "";
    if (is_num(have) && is_num(val)) {
        int a = atoi(have), b = atoi(val);
        switch (code) { case 0: return a == b; case 1: return a != b; case 2: return a >= b;
                        case 3: return a <= b; case 4: return a < b; default: return a > b; }
    }
    int eq = !strcmp(have, val);
    return code == 0 ? eq : code == 1 ? !eq : 1;
}

static int conds_ok_x(const char *c, const StoryCtx *ctx, int strict) {
    while (*c) {
        const char *e = strchr(c, ',');
        size_t len = e ? (size_t)(e - c) : strlen(c);
        if (strict && c[0] == '?') {              /* "the way out is not there yet": always so when a scene is about to start */
            static const char OPEN[] = "?(instance_exists())=0";
            if (len != sizeof OPEN - 1 || memcmp(c, OPEN, len)) return 0;
        }
        if (!term_ok(c, len, ctx)) return 0;
        if (!e) break;
        c = e + 1;
    }
    return 1;
}

int story_parse(StoryTable *t, const char *text) {
    memset(t, 0, sizeof *t);
    size_t len = strlen(text);
    t->blob = malloc(len + 1);
    if (!t->blob) return -1;
    memcpy(t->blob, text, len + 1);
    int cap = 1024;
    t->rows = malloc((size_t)cap * sizeof(StoryRow));
    char *p = strchr(t->blob, '\n');                 /* skip header */
    while (p && *++p) {
        char *e = strchr(p, '\n');
        if (e) *e = 0;
        size_t ll = strlen(p);
        if (ll && p[ll - 1] == '\r') p[ll - 1] = 0;
        char *f[11]; int nf = 0; char *q = p;
        while (nf < 11) { f[nf++] = q; char *tab = strchr(q, '\t'); if (!tab) break; *tab = 0; q = tab + 1; }
        if (nf == 11) {
            if (t->n == cap) { cap *= 2; t->rows = realloc(t->rows, (size_t)cap * sizeof(StoryRow)); }
            StoryRow *r = &t->rows[t->n++];
            r->kind = f[0][0] == 'd' ? 'd' : f[0][0] == 'j' ? 'j' : 'm';
            r->day = atoi(f[1]); r->client = atoi(f[2]); r->stage = atoi(f[3]);
            r->conds = f[4];
            snprintf(r->script, sizeof r->script, "%s", f[5]);
            r->pointer = atoi(f[6]);
            r->orders = f[7];
            r->drunk = f[8][0] ? atoi(f[8]) : -1;
            r->sets = f[9];
            r->tips = f[10];
        }
        p = e;
    }
    return t->n;
}

int story_load(StoryTable *t, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)sz + 1);
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = 0;
    int n = story_parse(t, buf);
    free(buf);
    return n;
}

void story_free(StoryTable *t) { free(t->rows); free(t->blob); memset(t, 0, sizeof *t); }

static int conds_ok(const char *c, const StoryCtx *ctx) { return conds_ok_x(c, ctx, 0); }

const StoryRow *story_match(const StoryTable *t, char kind, int day, int client, int stage, const StoryCtx *ctx) {
    for (int i = 0; i < t->n; i++) {
        const StoryRow *r = &t->rows[i];
        if (r->kind == kind && r->day == day && r->client == client && r->stage == stage && conds_ok(r->conds, ctx)) return r;
    }
    return NULL;
}

const StoryRow *story_match_strict(const StoryTable *t, char kind, int day, int client, int stage, const StoryCtx *ctx) {
    for (int i = 0; i < t->n; i++) {
        const StoryRow *r = &t->rows[i];
        if (r->kind == kind && r->day == day && r->client == client && r->stage == stage && conds_ok_x(r->conds, ctx, 1)) return r;
    }
    return NULL;
}

int story_has(const StoryTable *t, char kind, int day, int client, int stage) {
    for (int i = 0; i < t->n; i++) {
        const StoryRow *r = &t->rows[i];
        if (r->kind == kind && r->day == day && r->client == client && r->stage == stage) return 1;
    }
    return 0;
}
