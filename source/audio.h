/* Audio facade used by main.c. The 3DS implementation is audio_ndsp.c; tests provide their own. */
#ifndef VA11_AUDIO_H
#define VA11_AUDIO_H
#include "audio_core.h"

int  audio_init(const char *music_dir);       /* 0 = sound is running, -1 = unavailable (the app stays silent) */
void audio_exit(void);
AudioCore *audio_core(void);
void audio_sfx(const char *name);             /* plays romfs:/sfx/<name>.ogg (loaded on first use) */
void audio_preload(const char *name);
void audio_forget(const char *name);          /* gives a loaded effect's memory back */
void audio_sfx_volume(int v);               /* 0..256, for the effects started from now on */

#endif
