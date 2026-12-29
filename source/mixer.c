#include "mixer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void mix_reset(MixState *s) { memset(s, 0, sizeof *s); }

int mix_add(MixState *s, int ing) {
    if (ing < 0 || ing >= ING_COUNT || s->total >= MIX_CAP) return 0;
    s->amount[ing]++; s->total++;
    return 1;
}

static int var_index(const char *s, size_t n) {
    static const char *names[V_COUNT] = { "mod_aa", "mod_ba", "mod_ca", "mod_da", "mod_ea", "age", "otr", "mixed", "failed" };
    for (int i = 0; i < V_COUNT; i++)
        if (strlen(names[i]) == n && !memcmp(names[i], s, n)) return i;
    return -1;
}

static int parse_cond(const char *p, const char *end, MixCond *c) {
    const char *q = p;
    while (q < end && (*q == '_' || (*q >= 'a' && *q <= 'z'))) q++;
    c->var = var_index(p, (size_t)(q - p));
    if (c->var < 0 || q >= end) return 0;
    if (!strncmp(q, "==", 2)) { c->op = OP_EQ; q += 2; }
    else if (!strncmp(q, "!=", 2)) { c->op = OP_NE; q += 2; }
    else if (!strncmp(q, ">=", 2)) { c->op = OP_GE; q += 2; }
    else if (!strncmp(q, "<=", 2)) { c->op = OP_LE; q += 2; }
    else if (*q == '<') { c->op = OP_LT; q++; }
    else if (*q == '>') { c->op = OP_GT; q++; }
    else return 0;
    c->val = atoi(q);
    return 1;
}

int mix_parse_rules(MixRule *out, int max, const char *text) {
    int n = 0;
    const char *p = strchr(text, '\n');          /* skip header */
    while (p && *++p && n < max) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        char line[512];
        if (len >= sizeof line) len = sizeof line - 1;
        memcpy(line, p, len); line[len] = 0;
        if (len && line[len - 1] == '\r') line[--len] = 0;
        char *f[8]; int nf = 0; char *t = line;
        while (nf < 8) { f[nf++] = t; char *tab = strchr(t, '\t'); if (!tab) break; *tab = 0; t = tab + 1; }
        if (nf == 8 && f[7][0]) {
            MixRule *r = &out[n];
            memset(r, 0, sizeof *r);
            snprintf(r->name, sizeof r->name, "%s", f[0]);
            snprintf(r->id, sizeof r->id, "%s", f[1]);
            snprintf(r->flavor, sizeof r->flavor, "%s", f[2]);
            snprintf(r->kind, sizeof r->kind, "%s", f[3]);
            snprintf(r->size, sizeof r->size, "%s", f[4]);
            snprintf(r->alcohol, sizeof r->alcohol, "%s", f[5]);
            r->score = atoi(f[6]);
            char *c = f[7];
            while (*c && r->ncond < MIX_MAX_COND) {
                char *comma = strchr(c, ',');
                const char *ce = comma ? comma : c + strlen(c);
                if (parse_cond(c, ce, &r->cond[r->ncond])) r->ncond++;
                if (!comma) break;
                c = comma + 1;
            }
            n++;
        }
        p = e;
    }
    return n;
}

int mix_load_rules(MixRule *out, int max, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)sz + 1);
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = 0;
    int n = mix_parse_rules(out, max, buf);
    free(buf);
    return n;
}

static int value_of(const MixState *s, int var) {
    switch (var) {
    case V_AGE: return s->age;
    case V_OTR: return s->otr;
    case V_MIXED: return s->mixed;
    case V_FAILED: return s->failed;
    default: return s->amount[var];
    }
}

const MixRule *mix_match(const MixRule *rules, int n, const MixState *s) {
    for (int i = 0; i < n; i++) {
        const MixRule *r = &rules[i];
        int ok = r->ncond > 0;          /* condition-less rows are fixed "ex" drinks, never mixable */
        for (int k = 0; k < r->ncond && ok; k++) {
            int v = value_of(s, r->cond[k].var), x = r->cond[k].val;
            switch (r->cond[k].op) {
            case OP_EQ: ok = v == x; break;
            case OP_NE: ok = v != x; break;
            case OP_GE: ok = v >= x; break;
            case OP_LE: ok = v <= x; break;
            case OP_LT: ok = v < x; break;
            default:    ok = v > x; break;
            }
        }
        if (ok) return r;
    }
    return NULL;
}
