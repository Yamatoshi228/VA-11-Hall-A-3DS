/* Ogg Vorbis decoding through Tremor (libvorbisidec), shared by the 3DS build and the host tests.
 * Everything in VA-11 Hall-A's soundtrack is stereo, 44.1 kHz. */
#ifndef VA11_MUSIC_H
#define VA11_MUSIC_H
#include <stddef.h>
#include <stdint.h>

typedef struct Music Music;

Music *music_open(const char *path);                 /* NULL if missing / not a stereo-or-mono Vorbis file */
int    music_rate(const Music *m);
long   music_total_frames(const Music *m);           /* length in sample frames */
long   music_read(Music *m, int16_t *out, long frames);   /* interleaved stereo; returns frames, 0 at the end, <0 on error */
int    music_rewind(Music *m);                       /* 0 on success */
void   music_close(Music *m);

/* A fully decoded short sound (stereo PCM16). The allocator can be swapped (the 3DS needs linear memory). */
typedef struct { int16_t *pcm; long frames; int rate; } Sfx;
void  sfx_set_allocator(void *(*alloc)(size_t), void (*release)(void *));
Sfx  *sfx_load(const char *path);                    /* NULL on failure */
void  sfx_free(Sfx *s);

#endif
