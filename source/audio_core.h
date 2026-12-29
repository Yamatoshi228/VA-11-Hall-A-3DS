/* Music playback core (pure C): decodes the current track and hands out PCM on demand.
 * The 3DS backend calls ac_fill() from its audio thread; the host tests call it directly. */
#ifndef VA11_AUDIO_CORE_H
#define VA11_AUDIO_CORE_H
#include <stdint.h>
#include "music.h"

typedef struct {
    char dir[160];
    const char *const *list; int nlist;      /* playlist (names without extension); owned by the caller */
    int index;                               /* current playlist index, -1 if none */
    Music *cur; int paused, loop, autonext;
    int repeat, shuffle; unsigned rnd;       /* for the list: the same song again, or any song next */
    struct { Music *m; int index, loop, autonext, rate; long pos, total; } held;   /* the track that waits for an interruption to end */
    char then[40];                           /* what goes on, over and over, once the opening of a song has been played */
    int volume;                              /* 0..256 */
    long pos_frames, total_frames; int rate;
    unsigned tracks_started;                 /* counts every track that begins (for tests / UI) */
    void (*lock)(void *); void (*unlock)(void *); void *lock_ud;
} AudioCore;

void ac_init(AudioCore *c, const char *music_dir);
void ac_set_lock(AudioCore *c, void (*lock)(void *), void (*unlock)(void *), void *ud);
void ac_set_list(AudioCore *c, const char *const *names, int n);
int  ac_play_index(AudioCore *c, int i);     /* 0 on success; with autonext the list continues after it */
int  ac_play_name(AudioCore *c, const char *name, int loop);   /* one track, outside the list */
int  ac_play_then(AudioCore *c, const char *intro, const char *loop);   /* the opening once, then the rest over and over */
/* Another track, once, over the one that plays; afterwards, or at ac_resume, the first goes on where it was. */
int  ac_interrupt(AudioCore *c, const char *name);
void ac_resume(AudioCore *c);
/* A song to listen to before choosing it, over and over, until ac_preview_end: then what played before goes on. */
int  ac_preview(AudioCore *c, const char *name);
void ac_preview_end(AudioCore *c);
/* The buttons of the players: the next (1) or the previous (-1) song of the list.  Before the first comes the last with `round`, else the first again. */
int  ac_step(AudioCore *c, int dir, int round);
void ac_stop(AudioCore *c);
void ac_set_paused(AudioCore *c, int paused);
void ac_set_volume(AudioCore *c, int volume);
int  ac_playing(AudioCore *c);               /* a track is loaded and not paused */
double ac_seconds(AudioCore *c);
double ac_total_seconds(AudioCore *c);
/* Fills `frames` stereo frames (silence when idle). Never blocks beyond the decoder; safe to call from a thread. */
void ac_fill(AudioCore *c, int16_t *out, long frames);
void ac_close(AudioCore *c);

#endif
