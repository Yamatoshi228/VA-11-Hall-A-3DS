#ifndef TMPD
#define TMPD "/tmp"      /* where the test keeps its scratch files */
#endif
/* Decodes every real file and exercises the playback core. Usage: test_music <data_dir>  (the pack.py output) */
#include "../source/audio_core.h"
#include <assert.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static double rms(const int16_t *p, long n) { double s = 0; for (long i = 0; i < n; i++) s += (double)p[i] * p[i]; return sqrt(s / (n ? n : 1)); }
static int cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static int list_ogg(const char *dir, char ***names) {
    DIR *d = opendir(dir); struct dirent *e; int n = 0, cap = 128;
    *names = malloc(cap * sizeof(char *));
    while (d && (e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (l > 4 && !strcmp(e->d_name + l - 4, ".ogg")) { (*names)[n] = strndup(e->d_name, l - 4); n++; }
    }
    if (d) closedir(d);
    qsort(*names, n, sizeof(char *), cmp);
    return n;
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : "build_data";
    char mdir[256], sdir[256], path[512];
    snprintf(mdir, sizeof mdir, "%s/sdmc/3ds/va11ds/audio", root);
    snprintf(sdir, sizeof sdir, "%s/romfs/sfx", root);
    char **mus, **sfx;
    int nm = list_ogg(mdir, &mus), ns = list_ogg(sdir, &sfx);
    printf("%d music files, %d effect files\n", nm, ns);
    assert(nm >= 70 && ns >= 40);

    /* 1. every file decodes completely, with odd chunk sizes, to exactly its stated length */
    static int16_t buf[8192 * 2];
    double t0 = now(); double secs = 0; long total_frames = 0, off_by = 0; int nodd = 0; srand(3);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < (pass ? ns : nm); i++) {
            snprintf(path, sizeof path, "%s/%s.ogg", pass ? sdir : mdir, (pass ? sfx : mus)[i]);
            Music *m = music_open(path);
            if (!m) { printf("FAIL open %s\n", path); return 1; }
            assert(music_rate(m) == 44100);
            long want = music_total_frames(m), got = 0, n; int loud = 0;
            while ((n = music_read(m, buf, 1 + rand() % 8000)) > 0) { got += n; if (!loud && rms(buf, n * 2) > 50) loud = 1; }
            if (labs(got - want) > 4096) { printf("FAIL %s: decoded %ld of %ld frames\n", path, got, want); music_close(m); return 1; }
            if (got != want) { nodd++; if (labs(got - want) > off_by) off_by = labs(got - want); }   /* a few files differ from their header by a few ms */
            assert(n == 0 && loud);
            assert(music_rewind(m) == 0 && music_read(m, buf, 100) == 100);          /* rewind works after the end */
            total_frames += got; secs += (double)got / 44100;
            music_close(m);
        }
    double dt = now() - t0;
    printf("decoded %.0f s of audio in %.1f s on this PC (%.0fx real time); %d files differ from their header length by at most %ld frames\n", secs, dt, secs / dt, nodd, off_by);
    fflush(stdout);

    /* 2. effects load fully into memory */
    for (int i = 0; i < ns; i++) {
        snprintf(path, sizeof path, "%s/%s.ogg", sdir, sfx[i]);
        Sfx *s = sfx_load(path);
        assert(s && s->frames > 0 && s->rate == 44100);
        sfx_free(s);
    }

    /* 3. playback core: playlist advance, pause, volume, loop, bad files */
    int shortest[3] = {0, 0, 0}; double len[3] = {1e9, 1e9, 1e9};
    for (int i = 0; i < nm; i++) {                      /* the three shortest music tracks keep this test quick */
        snprintf(path, sizeof path, "%s/%s.ogg", mdir, mus[i]);
        Music *m = music_open(path); double l = (double)music_total_frames(m) / 44100; music_close(m);
        for (int k = 0; k < 3; k++) if (l < len[k]) { for (int j = 2; j > k; j--) { len[j] = len[j - 1]; shortest[j] = shortest[j - 1]; } len[k] = l; shortest[k] = i; break; }
    }
    const char *list[3] = { mus[shortest[0]], mus[shortest[1]], mus[shortest[2]] };
    AudioCore c; ac_init(&c, mdir); ac_set_list(&c, list, 3);
    static int16_t out[48000 * 2];

    long need = 0; for (int k = 0; k < 3; k++) need += (long)(len[k] * 44100);
    assert(ac_play_index(&c, 0) == 0 && ac_playing(&c));
    long pulled = 0; unsigned wraps_at = 0;
    while (pulled < need + 44100 * 2) { ac_fill(&c, out, 4096); pulled += 4096; if (c.tracks_started == 4 && !wraps_at) wraps_at = (unsigned)pulled; }
    printf("playlist: %u tracks started after %.0f s of audio (3 shortest tracks, then wrap to the first)\n", c.tracks_started, pulled / 44100.0);
    assert(c.tracks_started == 4 && c.index == 0 && ac_playing(&c));                  /* 0,1,2 then wrapped to 0 */
    assert(wraps_at >= need && wraps_at < need + 4096 * 2);                           /* the switch happens at the real track length */

    ac_play_index(&c, 1);
    for (int i = 0; i < 20; i++) ac_fill(&c, out, 4096);
    double t_before = ac_seconds(&c);
    ac_set_paused(&c, 1); ac_fill(&c, out, 4096);
    for (int i = 0; i < 4096 * 2; i++) assert(out[i] == 0);                          /* paused = silence */
    assert(ac_seconds(&c) == t_before && !ac_playing(&c));
    ac_set_paused(&c, 0); ac_fill(&c, out, 4096); assert(ac_seconds(&c) > t_before);

    ac_play_index(&c, 2); ac_fill(&c, out, 44100); double r_full = rms(out, 44100 * 2);
    ac_play_index(&c, 2); ac_set_volume(&c, 128); ac_fill(&c, out, 44100); double r_half = rms(out, 44100 * 2);
    printf("volume 128/256 -> level ratio %.3f\n", r_half / r_full);
    assert(r_half / r_full > 0.48 && r_half / r_full < 0.52);
    ac_set_volume(&c, 256);

    assert(ac_play_name(&c, list[0], 1) == 0);                                        /* loop: never stops, restarts at the end */
    unsigned started = c.tracks_started;
    for (long f = 0; f < (long)(len[0] * 44100) + 44100 * 3; f += 4096) ac_fill(&c, out, 4096);
    assert(ac_playing(&c) && c.tracks_started == started && ac_seconds(&c) < len[0]);

    assert(ac_play_name(&c, "does_not_exist", 0) == -1);
    ac_stop(&c); ac_fill(&c, out, 4096); assert(out[0] == 0 && !ac_playing(&c));

    /* truncated and garbage files must not crash or hang */
    snprintf(path, sizeof path, "%s/%s.ogg", mdir, list[0]);
    FILE *f = fopen(path, "rb"); fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    char *data = malloc(sz); assert(fread(data, 1, sz, f) == (size_t)sz); fclose(f);
    char tdir[] = TMPD "/va11ds_trunc_XXXXXX"; assert(mkdtemp(tdir));
    snprintf(path, sizeof path, "%s/cut.ogg", tdir); f = fopen(path, "wb"); fwrite(data, 1, sz / 2, f); fclose(f);
    snprintf(path, sizeof path, "%s/garbage.ogg", tdir); f = fopen(path, "wb"); for (int i = 0; i < 5000; i++) fputc(rand(), f); fclose(f);
    snprintf(path, sizeof path, "%s/empty.ogg", tdir); f = fopen(path, "wb"); fclose(f);
    AudioCore b; ac_init(&b, tdir);
    assert(ac_play_name(&b, "garbage", 0) == -1 && ac_play_name(&b, "empty", 0) == -1);
    assert(ac_play_name(&b, "cut", 0) == 0);
    for (long fr = 0; fr < sz * 40 && ac_playing(&b); fr += 4096) ac_fill(&b, out, 4096);
    assert(!ac_playing(&b));                                                           /* the cut file ended, silently */
    ac_fill(&b, out, 4096);
    free(data); ac_close(&b); ac_close(&c);
    for (int i = 0; i < nm; i++) free(mus[i]);
    for (int i = 0; i < ns; i++) free(sfx[i]);
    free(mus); free(sfx);
    printf("audio tests OK\n");
    return 0;
}
