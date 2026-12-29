#include "audio_core.h"
#include <stdio.h>
#include <string.h>

#define LOCK(c)   do { if ((c)->lock) (c)->lock((c)->lock_ud); } while (0)
#define UNLOCK(c) do { if ((c)->unlock) (c)->unlock((c)->lock_ud); } while (0)

void ac_init(AudioCore *c, const char *dir) {
    memset(c, 0, sizeof *c);
    snprintf(c->dir, sizeof c->dir, "%s", dir);
    c->index = -1; c->volume = 256; c->rate = 44100; c->rnd = 2463534242u;
}
void ac_set_lock(AudioCore *c, void (*lock)(void *), void (*unlock)(void *), void *ud) { c->lock = lock; c->unlock = unlock; c->lock_ud = ud; }
void ac_set_list(AudioCore *c, const char *const *names, int n) { LOCK(c); c->list = names; c->nlist = n; UNLOCK(c); }

static void drop_held(AudioCore *c) { if (c->held.m) { music_close(c->held.m); c->held.m = NULL; } }          /* callers hold the lock */
static int take_held(AudioCore *c) {
    if (!c->held.m) return 0;
    if (c->cur) music_close(c->cur);
    c->cur = c->held.m; c->held.m = NULL;
    c->index = c->held.index; c->loop = c->held.loop; c->autonext = c->held.autonext; c->rate = c->held.rate; c->pos_frames = c->held.pos; c->total_frames = c->held.total;
    return 1;
}

static int open_track(AudioCore *c, const char *name) {          /* caller holds the lock */
    char path[256];
    snprintf(path, sizeof path, "%s/%s.ogg", c->dir, name);
    Music *m = music_open(path);
    if (!m) return -1;
    if (c->cur) music_close(c->cur);
    c->cur = m; c->pos_frames = 0; c->total_frames = music_total_frames(m); c->rate = music_rate(m);
    c->paused = 0; c->tracks_started++;
    return 0;
}

int ac_play_index(AudioCore *c, int i) {
    int rc = -1;
    LOCK(c);
    if (i >= 0 && i < c->nlist && open_track(c, c->list[i]) == 0) { drop_held(c); c->then[0] = 0; c->index = i; c->loop = 0; c->autonext = 1; rc = 0; }
    UNLOCK(c);
    return rc;
}
int ac_play_name(AudioCore *c, const char *name, int loop) {
    LOCK(c);
    int rc = open_track(c, name);
    if (rc == 0) { drop_held(c); c->then[0] = 0; c->index = -1; c->loop = loop; c->autonext = 0; }
    UNLOCK(c);
    return rc;
}
int ac_play_then(AudioCore *c, const char *intro, const char *loop) {
    if (ac_play_name(c, intro, 0) != 0) return ac_play_name(c, loop, 1);
    LOCK(c); snprintf(c->then, sizeof c->then, "%s", loop); UNLOCK(c);
    return 0;
}
int ac_interrupt(AudioCore *c, const char *name) {
    LOCK(c);
    int rc = -1;
    if (!c->held.m) {
        c->held.m = c->cur; c->held.index = c->index; c->held.loop = c->loop; c->held.autonext = c->autonext;
        c->held.rate = c->rate; c->held.pos = c->pos_frames; c->held.total = c->total_frames;
        c->cur = NULL;
        rc = open_track(c, name);
        if (rc == 0) { c->index = -1; c->loop = 0; c->autonext = 0; } else take_held(c);
    }
    UNLOCK(c);
    return rc;
}
void ac_resume(AudioCore *c) { LOCK(c); take_held(c); UNLOCK(c); }
int ac_preview(AudioCore *c, const char *name) {
    LOCK(c);
    int kept = c->held.m != NULL;
    UNLOCK(c);
    if (kept) ac_resume(c);
    int rc = ac_interrupt(c, name);
    LOCK(c); if (rc == 0) c->loop = 1; UNLOCK(c);
    return rc;
}
void ac_preview_end(AudioCore *c) {
    LOCK(c);
    if (!take_held(c) && c->cur) { music_close(c->cur); c->cur = NULL; c->pos_frames = c->total_frames = 0; c->index = -1; }
    UNLOCK(c);
}
static int any_song(AudioCore *c, int now) {                     /* another one than now, if there is another */
    c->rnd ^= c->rnd << 13; c->rnd ^= c->rnd >> 17; c->rnd ^= c->rnd << 5;
    if (c->nlist < 2) return 0;
    if (now < 0 || now >= c->nlist) return (int)(c->rnd % (unsigned)c->nlist);
    int i = (int)(c->rnd % (unsigned)(c->nlist - 1));
    return i >= now ? i + 1 : i;
}
int ac_step(AudioCore *c, int dir, int round) {
    LOCK(c);
    int now = c->held.m ? c->held.index : c->index, n = c->nlist, to;
    if (dir > 0) to = c->shuffle ? any_song(c, now) : n ? (now + 1) % n : 0;
    else to = now > 0 ? now - 1 : round ? n - 1 : 0;
    UNLOCK(c);
    return n > 0 ? ac_play_index(c, to) : -1;
}
void ac_stop(AudioCore *c) {
    LOCK(c);
    drop_held(c); c->then[0] = 0;
    if (c->cur) { music_close(c->cur); c->cur = NULL; }
    c->pos_frames = c->total_frames = 0; c->index = -1;
    UNLOCK(c);
}
void ac_set_paused(AudioCore *c, int p) { LOCK(c); c->paused = p; UNLOCK(c); }
void ac_set_volume(AudioCore *c, int v) { LOCK(c); c->volume = v < 0 ? 0 : v > 256 ? 256 : v; UNLOCK(c); }
int  ac_playing(AudioCore *c) { LOCK(c); int r = c->cur && !c->paused; UNLOCK(c); return r; }
double ac_seconds(AudioCore *c) { LOCK(c); double r = c->rate ? (double)c->pos_frames / c->rate : 0; UNLOCK(c); return r; }
double ac_total_seconds(AudioCore *c) { LOCK(c); double r = c->rate ? (double)c->total_frames / c->rate : 0; UNLOCK(c); return r; }

void ac_fill(AudioCore *c, int16_t *out, long frames) {
    long done = 0;
    int stalls = 0;
    LOCK(c);
    while (done < frames) {
        if (!c->cur || c->paused) { memset(out + done * 2, 0, (size_t)(frames - done) * 4); done = frames; break; }
        long n = music_read(c->cur, out + done * 2, frames - done);
        if (n > 0) {
            if (c->volume != 256) for (long i = 0; i < n * 2; i++) out[done * 2 + i] = (int16_t)((out[done * 2 + i] * c->volume) >> 8);
            done += n; c->pos_frames += n; stalls = 0;
            continue;
        }
        /* end of the track (or a read error) */
        if (c->held.m && !c->loop) { take_held(c); stalls = 0; continue; }
        if (c->then[0]) { char next[40]; memcpy(next, c->then, sizeof next); c->then[0] = 0; c->loop = 1; if (open_track(c, next) == 0) continue; }
        if (++stalls > 3) { music_close(c->cur); c->cur = NULL; continue; }   /* empty/broken file: give up instead of spinning */
        if (c->loop) { if (music_rewind(c->cur) == 0) { c->pos_frames = 0; continue; } }
        else if (c->autonext && c->nlist > 0) {
            if (c->repeat && music_rewind(c->cur) == 0) { c->pos_frames = 0; continue; }
            int next = c->shuffle ? any_song(c, c->index) : (c->index + 1) % c->nlist;
            if (open_track(c, c->list[next]) == 0) { c->index = next; continue; }
        }
        music_close(c->cur); c->cur = NULL; c->pos_frames = 0; c->index = -1;
    }
    UNLOCK(c);
}

void ac_close(AudioCore *c) { ac_stop(c); }
