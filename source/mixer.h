/* VA-11 Hall-A mixer logic (pure C, no 3DS dependencies).
 * Rules come from romfs:/drinks.tsv, extracted from the game's drink_a script. */
#ifndef VA11_MIXER_H
#define VA11_MIXER_H

#define MIX_MAX_COND 10
#define MIX_CAP 20            /* shaker holds 20 units (global.mod_slot_a != 20 in the game) */
enum { ING_ADELHYDE, ING_BRONSON, ING_DELTA, ING_FLANERGIDE, ING_KARMOTRINE, ING_COUNT };
enum { V_AGE = ING_COUNT, V_OTR, V_MIXED, V_FAILED, V_COUNT };
enum { OP_EQ, OP_NE, OP_GE, OP_LE, OP_LT, OP_GT };

typedef struct { int var, op, val; } MixCond;
typedef struct {
    char name[24], id[12], flavor[12], kind[12], size[8], alcohol[4];
    int score, ncond;
    MixCond cond[MIX_MAX_COND];
} MixRule;

typedef struct {
    int amount[ING_COUNT];
    int total;
    int age, otr, mixed, failed;     /* aged, on the rocks; shake result: Mix = mixed 1/failed 0, Blend = mixed 0/failed 1 */
} MixState;

void mix_reset(MixState *s);
int  mix_add(MixState *s, int ingredient);          /* 1 if added, 0 if the shaker is full */
/* Parse drinks.tsv text. Returns number of rules (rules with no conditions, i.e. fixed
 * "ex" drinks, are skipped). */
int  mix_parse_rules(MixRule *out, int max, const char *tsv_text);
int  mix_load_rules(MixRule *out, int max, const char *path);
/* First matching rule, like the game's if-chain; NULL means the drink fails. */
const MixRule *mix_match(const MixRule *rules, int n, const MixState *s);

#endif
