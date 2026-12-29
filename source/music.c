#include "music.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tremor/ivorbisfile.h>

struct Music { OggVorbis_File vf; int channels, rate; long total; };

Music *music_open(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    Music *m = calloc(1, sizeof *m);
    if (!m) { fclose(f); return NULL; }
    if (ov_open(f, &m->vf, NULL, 0) < 0) { fclose(f); free(m); return NULL; }   /* on failure the file is still ours */
    vorbis_info *vi = ov_info(&m->vf, -1);
    if (!vi || vi->channels < 1 || vi->channels > 2) { ov_clear(&m->vf); free(m); return NULL; }
    m->channels = vi->channels; m->rate = (int)vi->rate;
    m->total = (long)ov_pcm_total(&m->vf, -1);
    return m;
}

int music_rate(const Music *m) { return m->rate; }
long music_total_frames(const Music *m) { return m->total; }

long music_read(Music *m, int16_t *out, long frames) {
    long done = 0;
    int holes = 0;
    while (done < frames) {
        int bs;
        int16_t *dst = out + done * 2;
        if (m->channels == 2) {
            long n = ov_read(&m->vf, (char *)dst, (int)((frames - done) * 4), &bs);
            if (n > 0) done += n / 4;
            else if (n == 0) break;
            else if (n == OV_HOLE && ++holes < 64) continue;                 /* damaged page: skip it */
            else return done > 0 ? done : -1;
        } else {                                                              /* mono: read, then widen in place */
            long want = frames - done; if (want > 2048) want = 2048;
            long n = ov_read(&m->vf, (char *)dst, (int)(want * 2), &bs);
            if (n > 0) { long k = n / 2; for (long i = k - 1; i >= 0; i--) { dst[2 * i] = dst[2 * i + 1] = dst[i]; } done += k; }
            else if (n == 0) break;
            else if (n == OV_HOLE && ++holes < 64) continue;
            else return done > 0 ? done : -1;
        }
    }
    return done;
}

int music_rewind(Music *m) { return ov_pcm_seek(&m->vf, 0) == 0 ? 0 : -1; }
void music_close(Music *m) { if (m) { ov_clear(&m->vf); free(m); } }

static void *(*g_alloc)(size_t) = malloc;
static void (*g_release)(void *) = free;
void sfx_set_allocator(void *(*alloc)(size_t), void (*release)(void *)) { g_alloc = alloc; g_release = release; }

Sfx *sfx_load(const char *path) {
    Music *m = music_open(path);
    if (!m) return NULL;
    long total = music_total_frames(m);
    if (total <= 0 || total > 44100L * 30) { music_close(m); return NULL; }   /* effects are short; refuse anything long */
    Sfx *s = calloc(1, sizeof *s);
    s->pcm = g_alloc((size_t)total * 4);
    if (!s->pcm) { free(s); music_close(m); return NULL; }
    long got = 0, n;
    while (got < total && (n = music_read(m, s->pcm + got * 2, total - got)) > 0) got += n;
    s->frames = got; s->rate = music_rate(m);
    music_close(m);
    return s;
}
void sfx_free(Sfx *s) { if (s) { g_release(s->pcm); free(s); } }
