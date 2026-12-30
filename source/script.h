/* VA-11 Hall-A dialogue script parser (pure C, no 3DS dependencies). */
#ifndef VA11_SCRIPT_H
#define VA11_SCRIPT_H
#include <stddef.h>

#define MAX_SHOW 4
#define NAME_LEN 40

typedef struct {
    char prefix[16];      /* character variable prefix, e.g. "jill" from [XS:jillface,smile] */
    char face[24];        /* face name, e.g. "smile" ("" = default) */
} FaceCmd;

typedef struct {
    char obj[NAME_LEN];   /* e.g. "sprite_gil" */
    int  x;               /* x position in the original 640x360 space */
} ShowCmd;

/* a sound or music change written into a line; it happens when the text has typed itself as far as `at` bytes */
typedef enum { CUE_SHAKE = 1, CUE_CRASH, CUE_BOOM, CUE_BANG, CUE_DOOR, CUE_SOUND, CUE_STOPMUSIC, CUE_SILENCE, CUE_WDIGFH, CUE_ENDSONGS, CUE_CG_OFF,
    CUE_CARD, CUE_GLITCH, CUE_ID, CUE_ID_OFF, CUE_HACK, CUE_TRUTHBOX, CUE_TRUTH, CUE_FRAME,
    CUE_PAUSE, CUE_CHAT, CUE_CHANNEL, CUE_CHANGE, CUE_ANNATV, CUE_FADE, CUE_DAKI, CUE_TIPSY, CUE_GOGO,
    CUE_LEAVE, CUE_ALL_LEAVE, CUE_FACE, CUE_KINDS } CueKind;       /* pictures and effects that go over the scene */
#define MAX_CUES 8
typedef struct { CueKind kind; int at; char name[32]; } Cue;       /* name: what the command says: a sound, whose card, how long a pause, the viewers' mood, a TV channel */

typedef struct {
    char speaker[NAME_LEN];       /* "" when the line has no [C:n]Name:[C:C] header */
    int speaker_col;              /* the n of that header (index into the game's text colors), -1 if none */
    char *text;                   /* UTF-8, '#' line-break markers removed */
    ShowCmd show[MAX_SHOW];       /* characters to show before this line */
    int nshow;
    char hide[MAX_SHOW][16];      /* [XS:<prefix>hide,1] prefixes, e.g. "dan"; written after the words it is a cue instead: a guest says goodbye before leaving */
    int nhide;
    FaceCmd face[MAX_SHOW];       /* [XS:<prefix>face,<name>] */
    int nface;
    char talker[16];              /* prefix of the character whose [XS:<prefix>talk,1] starts this line */
    int pointer;                  /* last [E:n] seen on the raw line, or 0 */
    char order[48];               /* [STELLA:] [DON1:] [ODR1:]...: the order hint changes when this line is reached (as in story.tsv) */
    int hide_all;                 /* [HIDEALL:]: everybody leaves the stage */
    int res;                      /* line carries [RES:] (the drink is handed over) */
    int next_step, next_client;   /* [XS:ph,N] / [XS:client,N]: where the shift goes after this scene */
    int has_step, has_client, juke;   /* [XS:juke,1]: the jukebox opens after this scene */
    char dare[2][40]; int dare3;  /* [XS:dare1,A][XS:dare2,B][XS:dare3,1]: "A picked B, who chose Dare" (0 = Truth) */
    int has_dare;                 /* bits 1, 2, 4: which of the three this line sets */
    int codec_hide;               /* [XS:codechide,1]: the picture shown during a call goes away */
    int gift;                     /* [RUM:]: Jill is given a bottle of rum */
    int dog_off;                  /* [XS:doge,0]: the dog leaves the game */
    Cue cue[MAX_CUES]; int ncue;
    int late;                     /* tags written after the text: 1 SHOW, 2 codechide, 4 dare */
    int mix;                      /* [XS:mix,1] -> 1 (mixing starts after this line), [XS:mix,0] -> 0, otherwise -1 */
} DLine;

typedef struct {
    DLine *lines; int count;
    int *ptr_id, *ptr_line, nptr;     /* [E:n] markers: pointer id -> index of the first text line at/after it */
} Script;

/* Parse one raw line. Returns 1 if it has displayable text. */
int script_parse_line(const char *src, size_t len, DLine *out);
/* Load a whole script file. Tag-only lines (SHOW/hide) carry over to the next text line. */
int script_load(Script *s, const char *path);
void script_free(Script *s);
/* Lines [*start,*end) of the scene for [E:pointer]; 0 on success, -1 if unknown or empty.
 * A marker sits at the END of the previous scene's last line, so a scene is the text lines after
 * the marker's line, up to and including the line that carries the next marker. */
int script_segment(const Script *s, int pointer, int *start, int *end);

#endif
