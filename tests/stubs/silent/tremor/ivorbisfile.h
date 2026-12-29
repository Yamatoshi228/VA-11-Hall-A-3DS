/* Stand-in for Tremor on a PC without it: reads rate, channels and length from the Ogg file, "decodes" a quiet tone.
 * Lets the headless app runs work; it does NOT test real decoding (tests/test_music.c needs the real library). */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define OV_HOLE (-3)
typedef struct { int version, channels; long rate; } vorbis_info;
typedef struct { FILE *f; vorbis_info vi; int64_t total, pos; } OggVorbis_File;
static inline int ov_open(FILE *f, OggVorbis_File *v, const char *i, long n) {
    (void)i; (void)n;
    unsigned char b[65536 * 2]; size_t k = fread(b, 1, 4096, f), h = 0; unsigned char ser[4];
    if (k < 58 || memcmp(b, "OggS", 4)) return -1;
    for (size_t j = 0; j + 60 <= k && !h; j++)                /* some songs carry a cover picture stream first */
        if (!memcmp(b + j, "OggS", 4) && !memcmp(b + j + 27 + b[j + 26], "\1vorbis", 7)) { h = j + 27 + b[j + 26]; memcpy(ser, b + j + 14, 4); }
    if (!h) return -1;
    v->vi.channels = b[h + 11]; v->vi.rate = b[h + 12] | b[h + 13] << 8 | b[h + 14] << 16;
    fseek(f, 0, SEEK_END); long len = ftell(f), from = len > (long)sizeof b ? len - (long)sizeof b : 0;
    fseek(f, from, SEEK_SET); k = fread(b, 1, sizeof b, f);
    v->total = 0; v->pos = 0; v->f = f;
    for (size_t j = 0; j + 18 <= k; j++) if (!memcmp(b + j, "OggS", 4) && !memcmp(b + j + 14, ser, 4)) { int64_t g = 0; for (int q = 7; q >= 0; q--) g = g << 8 | b[j + 6 + q]; if (g > 0) v->total = g; }
    return 0;
}
static inline vorbis_info *ov_info(OggVorbis_File *v, int l) { (void)l; return &v->vi; }
static inline int64_t ov_pcm_total(OggVorbis_File *v, int l) { (void)l; return v->total; }
static inline long ov_read(OggVorbis_File *v, char *out, int bytes, int *bs) {
    long fr = bytes / (2 * v->vi.channels); int16_t *p = (int16_t *)out; *bs = 0;
    if (fr > v->total - v->pos) fr = (long)(v->total - v->pos);
    if (fr > 4096) fr = 4096;
    for (long i = 0; i < fr; i++) for (int c = 0; c < v->vi.channels; c++) p[i * v->vi.channels + c] = ((v->pos + i) / 50 % 2) ? 300 : -300;
    v->pos += fr; return fr * 2 * v->vi.channels;
}
static inline int ov_pcm_seek(OggVorbis_File *v, int64_t p) { v->pos = p; return 0; }
static inline int ov_clear(OggVorbis_File *v) { fclose(v->f); return 0; }
