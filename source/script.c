#include "script.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void add_show(DLine *o, const char *arg, size_t n) {
    /* arg: "185,sprite_gil" */
    char buf[64];
    if (n >= sizeof buf || o->nshow >= MAX_SHOW) return;
    memcpy(buf, arg, n); buf[n] = 0;
    char *comma = strchr(buf, ',');
    if (!comma) return;
    *comma = 0;
    ShowCmd *c = &o->show[o->nshow++];
    c->x = atoi(buf);
    strncpy(c->obj, comma + 1, NAME_LEN - 1);
    c->obj[NAME_LEN - 1] = 0;
}

/* [XS:<prefix>hide,1] / [XS:<prefix>face,<name>] / [XS:<prefix>talk,1] */
static void add_xs(DLine *o, const char *arg, size_t n) {
    const char *comma = memchr(arg, ',', n);
    if (!comma) return;
    size_t kl = (size_t)(comma - arg), vl = n - kl - 1;
    const char *val = comma + 1;
    if (kl == 4 && !memcmp(arg, "juke", 4)) { o->juke = vl >= 1 && val[0] == '1'; return; }
    if ((kl == 2 && !memcmp(arg, "ph", 2)) || (kl == 6 && !memcmp(arg, "client", 6))) {
        char num[8]; size_t m = vl < sizeof num - 1 ? vl : sizeof num - 1;
        memcpy(num, val, m); num[m] = 0;
        char *end; long x = strtol(num, &end, 10);
        if (end == num) return;                       /* one line in the game reads "[XS:ph,1}[E:7]" */
        if (kl == 2) { o->next_step = (int)x; o->has_step = 1; } else { o->next_client = (int)x; o->has_client = 1; }
        return;
    }
    if (kl == 5 && !memcmp(arg, "dare", 4) && arg[4] >= '1' && arg[4] <= '3') {
        int k = arg[4] - '1';
        if (k < 2) { size_t m = vl < sizeof o->dare[0] - 1 ? vl : sizeof o->dare[0] - 1; memcpy(o->dare[k], val, m); o->dare[k][m] = 0; }
        else o->dare3 = vl >= 1 && val[0] == '1';
        o->has_dare |= 1 << k; return;
    }
    if (kl == 9 && !memcmp(arg, "codechide", 9)) { o->codec_hide = vl >= 1 && val[0] == '1'; return; }
    if (kl == 4 && !memcmp(arg, "doge", 4)) { o->dog_off = vl >= 1 && val[0] == '0'; return; }
    if (kl == 3 && !memcmp(arg, "mix", 3)) { if (vl == 1 && (val[0] == '0' || val[0] == '1')) o->mix = val[0] - '0'; return; }
    if (kl < 5) return;
    const char *suffix = arg + kl - 4;
    size_t pl = kl - 4;
    if (pl >= sizeof o->hide[0]) return;
    if (!memcmp(suffix, "hide", 4)) {
        if (vl == 1 && val[0] == '1' && o->nhide < MAX_SHOW) {
            memcpy(o->hide[o->nhide], arg, pl); o->hide[o->nhide][pl] = 0; o->nhide++;
        }
    } else if (!memcmp(suffix, "face", 4)) {
        if (o->nface < MAX_SHOW && vl < sizeof o->face[0].face) {
            FaceCmd *f = &o->face[o->nface++];
            memcpy(f->prefix, arg, pl); f->prefix[pl] = 0;
            memcpy(f->face, val, vl); f->face[vl] = 0;
        }
    } else if (!memcmp(suffix, "talk", 4)) {
        if (vl == 1 && val[0] == '1' && !o->talker[0]) { memcpy(o->talker, arg, pl); o->talker[pl] = 0; }
    }
}

static void add_cue(DLine *o, CueKind kind, size_t at, const char *name, size_t n) {
    if (o->ncue == MAX_CUES) return;
    Cue *c = &o->cue[o->ncue++];
    c->kind = kind; c->at = (int)at;
    if (n >= sizeof c->name) n = sizeof c->name - 1;
    memcpy(c->name, name, n); c->name[n] = 0;
}
/* the sound and music commands of the game's textbox_cmd_execute, and the invisible objects it creates only for their music */
static void find_cue(DLine *o, const char *tag, size_t kn, const char *arg, size_t an, size_t at) {
    static const struct { const char *tag; CueKind kind; } T[] = { { "SHAKE", CUE_SHAKE }, { "CRASH", CUE_CRASH }, { "BOOM", CUE_BOOM }, { "BANG", CUE_BANG }, { "DOOR", CUE_DOOR },
        { "SOUND", CUE_SOUND }, { "STOPMUSIC", CUE_STOPMUSIC }, { "SILENCE", CUE_SILENCE }, { "FRAME", CUE_FRAME },
        { "P", CUE_PAUSE }, { "CHAT", CUE_CHAT }, { "CHANNEL", CUE_CHANNEL }, { "CHANGE", CUE_CHANGE }, { "ANNA", CUE_ANNATV }, { "CREDITSFADE", CUE_FADE } };
    static const struct { const char *tag, *arg; CueKind kind; const char *name; } A[] = { { "SHOW", "0,wdigfh_play", CUE_WDIGFH, "" }, { "SHOW", "0,ending_playlist", CUE_ENDSONGS, "" }, { "XS", "minicg,1", CUE_CG_OFF, "" },
        { "SHOW", "0,minicg_alma", CUE_CARD, "alma" }, { "SHOW", "0,minicg_anna", CUE_CARD, "anna" }, { "SHOW", "0,minicg_doro", CUE_CARD, "doro" }, { "SHOW", "185,glitch_control", CUE_GLITCH, "" },
        { "SHOW", "185,anna_id", CUE_ID, "" }, { "XS", "anidhide,1", CUE_ID_OFF, "" }, { "SHOW", "185,hack_obj", CUE_HACK, "" }, { "SHOW", "0,acframe", CUE_TRUTHBOX, "" }, { "SHOW", "0,annacrutch_cg_obj", CUE_TRUTH, "" },
        { "XS", "daki,1", CUE_DAKI, "" }, { "XS", "tipsy,1", CUE_TIPSY, "" }, { "XS", "gogo,1", CUE_GOGO, "" } };
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (strlen(T[i].tag) == kn && !memcmp(tag, T[i].tag, kn)) add_cue(o, T[i].kind, at, arg, an);
    for (size_t i = 0; i < sizeof A / sizeof *A; i++) if (strlen(A[i].tag) == kn && !memcmp(tag, A[i].tag, kn) && strlen(A[i].arg) == an && !memcmp(arg, A[i].arg, an)) add_cue(o, A[i].kind, at, A[i].name, strlen(A[i].name));
}

static int said(const char *text, size_t n) { while (n) if (text[--n] != ' ') return 1; return 0; }      /* has the line any words yet? */
int script_parse_line(const char *src, size_t len, DLine *o) {
    memset(o, 0, sizeof *o);
    o->mix = -1; o->speaker_col = -1;
    char *text = malloc(len + 1);
    size_t tl = 0;
    int in_name = 0, brk = 0;
    char name[NAME_LEN];
    size_t nl = 0;
    for (size_t i = 0; i < len; ) {
        unsigned char c = (unsigned char)src[i];
        if (c == '[') {
            /* the end of a tag is the next ']' unless another '[' comes first (the game's scripts contain
             * typos such as "[XS:ph,1}[E:7]"): then the malformed fragment is dropped and parsing resumes at the '[' */
            const char *close = NULL;
            int resync = 0;
            for (size_t j = i + 1; j < len; j++) {
                if (src[j] == ']') { close = src + j; break; }
                if (src[j] == '[') {                       /* it still says where the shift goes: the game reads the number and ignores the rest */
                    if (j - i > 4 && !memcmp(src + i, "[XS:", 4)) {
                        size_t q = i + 4; while (q < j && src[q] != '}') q++;
                        if (q < j) add_xs(o, src + i + 4, q - i - 4);
                    }
                    i = j; resync = 1; break; }
            }
            if (resync) continue;
            if (close) {
                const char *tag = src + i + 1;
                size_t tn = (size_t)(close - tag);
                const char *colon = memchr(tag, ':', tn);
                size_t kn = colon ? (size_t)(colon - tag) : tn;
                const char *arg = colon ? colon + 1 : tag + tn;
                size_t an = colon ? tn - kn - 1 : 0;
                find_cue(o, tag, kn, arg, an, tl);
                if (kn == 1 && tag[0] == 'C') {
                    if (an == 1 && arg[0] == 'C') {
                        if (in_name) { /* end of speaker header */
                            while (nl && (name[nl - 1] == ':' || name[nl - 1] == ' ')) nl--;
                            name[nl] = 0;
                            strncpy(o->speaker, name, NAME_LEN - 1);
                            in_name = 0;
                        }
                    } else if (an > 0 && tl == 0 && !o->speaker[0]) {
                        in_name = 1; nl = 0;
                        { int v = 0, okd = 1; for (size_t q = 0; q < an; q++) { if (arg[q] < '0' || arg[q] > '9') okd = 0; else v = v * 10 + (arg[q] - '0'); } if (okd && an < 4) o->speaker_col = v; }
                    }
                } else if ((kn == 4 && !memcmp(tag, "SHOW", 4)) || (kn == 5 && !memcmp(tag, "SHOWF", 5))) {
                    add_show(o, arg, an);
                    if (tl) o->late |= 1;
                } else if (kn == 2 && !memcmp(tag, "XS", 2)) {
                    { int d0 = o->has_dare, h0 = o->codec_hide, n0 = o->nhide, f0 = o->nface; add_xs(o, arg, an);
                      if (said(text, tl)) {               /* it happens when the words have been typed this far, not when the line starts */
                          if (o->nhide > n0) { o->nhide = n0; add_cue(o, CUE_LEAVE, tl, o->hide[n0], strlen(o->hide[n0])); }
                          if (o->nface > f0) { char pf[48]; o->nface = f0; snprintf(pf, sizeof pf, "%s,%s", o->face[f0].prefix, o->face[f0].face); add_cue(o, CUE_FACE, tl, pf, strlen(pf)); }
                      }
                      if (tl) { if (o->has_dare != d0) o->late |= 4; if (o->codec_hide != h0) o->late |= 2; } }
                } else if (kn == 1 && tag[0] == 'E') {
                    o->pointer = atoi(arg);
                } else if (kn == 7 && !memcmp(tag, "HIDEALL", 7)) {
                    if (said(text, tl)) add_cue(o, CUE_ALL_LEAVE, tl, "", 0); else o->hide_all = 1;
                } else if (kn >= 4 && kn <= 6 && !o->order[0]) {
                    /* the game's textbox_cmd_execute; only Stella's can be replaced by one of Jill's stray thoughts */
                    static const struct { const char *tag, *order; } OD[] = { { "STELLA", "odstr177/1,2,3,4,5,6,13,18,28,29,30" }, { "DON1", "odstr174" }, { "DON2", "odstr4" },
                        { "ODR1", "odstr182" }, { "ODR2", "odstr185" }, { "ODR3", "odstr186" }, { "ODR4", "odstr204" }, { "ODR5", "odstr206" } };
                    for (int q = 0; q < 8; q++) if (strlen(OD[q].tag) == kn && !memcmp(tag, OD[q].tag, kn)) snprintf(o->order, sizeof o->order, "%s", OD[q].order);
                } else if (kn == 3 && !memcmp(tag, "RUM", 3)) {
                    o->gift = 1;
                } else if (kn == 3 && !memcmp(tag, "RES", 3)) {
                    o->res = 1;
                }
                i = (size_t)(close - src) + 1;
                continue;
            }
        }
        if (in_name) { if (nl < NAME_LEN - 1) name[nl++] = (char)c; }
        else if (c == '#') brk = 1;            /* original line break marker; wrapping is done by the renderer */
        else if (c == '\r') { }
        else {                                 /* the break keeps two words apart (it left room for one more letter), except in a word split with a hyphen */
            if (brk && tl && c != ' ' && c != '.' && text[tl - 1] != ' ' && (text[tl - 1] != '-' || (tl > 1 && text[tl - 2] == ' '))) text[tl++] = ' ';
            brk = 0; text[tl++] = (char)c;
        }
        i++;
    }
    /* trim */
    while (tl && (text[tl - 1] == ' ' || text[tl - 1] == '\n')) tl--;
    size_t lead = 0;
    while (lead < tl && text[lead] == ' ') lead++;
    memmove(text, text + lead, tl - lead);
    tl -= lead;
    text[tl] = 0;
    for (int i = 0; i < o->ncue; i++) { int a = o->cue[i].at - (int)lead; o->cue[i].at = a < 0 ? 0 : a > (int)tl ? (int)tl : a; }
    o->text = text;
    return tl > 0;
}

int script_load(Script *s, const char *path) {
    s->lines = NULL; s->count = 0; s->ptr_id = s->ptr_line = NULL; s->nptr = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)sz + 1);
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(buf); return -1; }
    fclose(f);
    buf[sz] = 0;
    char *p = buf;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;

    int cap = 256;
    s->lines = malloc((size_t)cap * sizeof(DLine));
    int pcap = 128;
    s->ptr_id = malloc((size_t)pcap * sizeof(int)); s->ptr_line = malloc((size_t)pcap * sizeof(int));
    DLine pending; memset(&pending, 0, sizeof pending);
    while (*p) {
        char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        DLine l;
        int has = script_parse_line(p, len, &l);
        int marker = l.pointer;
        /* merge pending tag-only commands into this line */
        for (int i = 0; i < pending.nshow && l.nshow < MAX_SHOW; i++) {
            memmove(&l.show[1], &l.show[0], sizeof(ShowCmd) * (size_t)l.nshow);
            l.show[0] = pending.show[i]; l.nshow++;
        }
        for (int i = 0; i < pending.nhide && l.nhide < MAX_SHOW; i++)
            strcpy(l.hide[l.nhide++], pending.hide[i]);
        for (int i = 0; i < pending.nface && l.nface < MAX_SHOW; i++) {
            memmove(&l.face[1], &l.face[0], sizeof(FaceCmd) * (size_t)l.nface);
            l.face[0] = pending.face[i]; l.nface++;
        }
        if (!l.talker[0]) strcpy(l.talker, pending.talker);
        if (!l.order[0]) strcpy(l.order, pending.order);
        for (int k = 0; k < 2; k++) if ((pending.has_dare >> k & 1) && !(l.has_dare >> k & 1)) { strcpy(l.dare[k], pending.dare[k]); l.has_dare |= 1 << k; }
        if ((pending.has_dare & 4) && !(l.has_dare & 4)) { l.dare3 = pending.dare3; l.has_dare |= 4; }
        l.codec_hide |= pending.codec_hide; l.dog_off |= pending.dog_off;
        if (pending.ncue) {                    /* these come first */
            Cue own[MAX_CUES]; int n = l.ncue; memcpy(own, l.cue, sizeof own);
            memcpy(l.cue, pending.cue, sizeof l.cue); l.ncue = pending.ncue;
            for (int i = 0; i < n && l.ncue < MAX_CUES; i++) l.cue[l.ncue++] = own[i];
        }
        if (has) {
            if (s->count == cap) { cap *= 2; s->lines = realloc(s->lines, (size_t)cap * sizeof(DLine)); }
            s->lines[s->count++] = l;
            memset(&pending, 0, sizeof pending);
        } else {
            pending.nshow = l.nshow; memcpy(pending.show, l.show, sizeof l.show);
            pending.nhide = l.nhide; memcpy(pending.hide, l.hide, sizeof l.hide);
            pending.nface = l.nface; memcpy(pending.face, l.face, sizeof l.face);
            strcpy(pending.talker, l.talker); strcpy(pending.order, l.order);
            memcpy(pending.dare, l.dare, sizeof l.dare); pending.dare3 = l.dare3; pending.has_dare = l.has_dare;
            pending.codec_hide = l.codec_hide; pending.dog_off = l.dog_off;
            memcpy(pending.cue, l.cue, sizeof l.cue); pending.ncue = l.ncue;
            if (s->count) {               /* a line with only commands: they belong to the scene just read */
                DLine *last = &s->lines[s->count - 1];
                if (l.has_step) { last->next_step = l.next_step; last->has_step = 1; }
                if (l.has_client) { last->next_client = l.next_client; last->has_client = 1; }
                if (l.juke) last->juke = 1;
            }
            free(l.text);
        }
        if (marker) {                          /* the scene for this pointer starts after this line */
            if (s->nptr == pcap) { pcap *= 2; s->ptr_id = realloc(s->ptr_id, (size_t)pcap * sizeof(int)); s->ptr_line = realloc(s->ptr_line, (size_t)pcap * sizeof(int)); }
            s->ptr_id[s->nptr] = marker; s->ptr_line[s->nptr] = s->count; s->nptr++;
        }
        if (!e) break;
        p = e + 1;
    }
    free(buf);
    return s->count;
}

void script_free(Script *s) {
    for (int i = 0; i < s->count; i++) free(s->lines[i].text);
    free(s->lines); free(s->ptr_id); free(s->ptr_line);
    s->lines = NULL; s->count = 0; s->ptr_id = s->ptr_line = NULL; s->nptr = 0;
}

int script_segment(const Script *s, int pointer, int *start, int *end) {
    for (int i = 0; i < s->nptr; i++) {
        if (s->ptr_id[i] != pointer) continue;
        int a = s->ptr_line[i], b = s->count;
        for (int k = 0; k < s->nptr; k++)
            if (s->ptr_line[k] > a && s->ptr_line[k] < b) b = s->ptr_line[k];
        *start = a; *end = b;
        return a < b ? 0 : -1;
    }
    return -1;
}
