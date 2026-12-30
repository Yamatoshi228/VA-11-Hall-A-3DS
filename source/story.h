/* Bar story logic extracted from the game's dayNcontrol / mixNcontrol scripts (pure C).
 * Rows come from romfs:/story.tsv (tools/story.py). */
#ifndef VA11_STORY_H
#define VA11_STORY_H

#define CTX_MAX 200          /* the game has about 150 story flags, plus the last drink */
typedef struct { char key[24]; char val[24]; } CtxVar;
typedef struct { CtxVar v[CTX_MAX]; int n; } StoryCtx;   /* named values: bevid_a, drinksize_a, flavor_a, otr_a, flags... */

typedef struct {
    char kind;                 /* 'd' = day script (what scene starts), 'm' = mix script (reaction to a served drink), 'j' = after the jukebox */
    int day, client, stage;
    const char *conds;         /* "var==val,var!=val,..." (AND). Terms starting with '?' cannot be evaluated and are ignored */
    char script[24];           /* dialogue file name without .txt, "" if none */
    int pointer;               /* [E:n] segment to play, 0 if none */
    const char *orders;        /* order hint, e.g. "odstr3" or "odstr3/1,2,3" (see bar_order), or "" */
    int drunk;                 /* drunk level to set, -1 if none */
    const char *sets;          /* "flag=value;flag=value" */
    const char *tips;          /* "a/b/c/d" from mixertips(...), or "" */
} StoryRow;

typedef struct { StoryRow *rows; int n; char *blob; } StoryTable;

void ctx_clear(StoryCtx *c);
void ctx_set(StoryCtx *c, const char *key, const char *val);
void ctx_set_int(StoryCtx *c, const char *key, int val);
const char *ctx_get(const StoryCtx *c, const char *key);

int  story_parse(StoryTable *t, const char *tsv_text);   /* copies the text; returns rows or -1 */
int  story_load(StoryTable *t, const char *path);
void story_free(StoryTable *t);
/* First row for (kind, day, client, stage) whose conditions hold in ctx; NULL if none. */
const StoryRow *story_match(const StoryTable *t, char kind, int day, int client, int stage, const StoryCtx *ctx);

/* Like story_match, but a term that cannot be evaluated offline (instance_exists being true, random choices,
 * "distraction" events ...) makes the row NOT match. Used by the bar driver so scripted
 * interruptions are skipped instead of firing at the wrong time. */
const StoryRow *story_match_strict(const StoryTable *t, char kind, int day, int client, int stage, const StoryCtx *ctx);
/* 1 if any row exists for (kind, day, client, stage), whatever its conditions. */
int story_has(const StoryTable *t, char kind, int day, int client, int stage);

#endif
