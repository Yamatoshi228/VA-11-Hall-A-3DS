/* Nintendo 3DS audio backend: music streams from SD through Tremor on a worker thread into ndsp
 * channel 0; sound effects are decoded once into linear memory and played on channels 1-6.
 * ndsp needs the DSP firmware dumped to sdmc:/3ds/dspfirm.cdc (e.g. with DSP1); without it
 * audio_init() fails and the app simply stays silent. */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"

#define MUSIC_CH 0
#define SFX_FIRST 1
#define SFX_CHANNELS 6
#define BUF_FRAMES 4096            /* ~93 ms per buffer at 44.1 kHz, three buffers in flight */
#define NBUF 3
#define MAX_SFX 64

static AudioCore core;
static LightLock core_lock;
static ndspWaveBuf wbuf[NBUF];
static int16_t *bufs[NBUF];
static Thread thread;
static volatile int quit, ready;
static struct { char name[32]; Sfx *s; } cache[MAX_SFX]; static int ncache;
static ndspWaveBuf sfx_wave[SFX_CHANNELS]; static int sfx_next;
static int sfx_volume = 256;
void audio_sfx_volume(int v) { sfx_volume = v < 0 ? 0 : v > 256 ? 256 : v; }

static void *lin_alloc(size_t n) { return linearAlloc(n); }
static void lin_free(void *p) { linearFree(p); }
static void lk(void *u) { LightLock_Lock((LightLock *)u); }
static void ul(void *u) { LightLock_Unlock((LightLock *)u); }

static void audio_thread(void *arg) {
    (void)arg;
    while (!quit) {
        for (int i = 0; i < NBUF; i++) {
            if (wbuf[i].status == NDSP_WBUF_DONE || wbuf[i].status == NDSP_WBUF_FREE) {
                ac_fill(&core, bufs[i], BUF_FRAMES);                 /* silence when nothing plays, so the stream never starves */
                DSP_FlushDataCache(bufs[i], BUF_FRAMES * 4);
                wbuf[i].data_vaddr = bufs[i];
                wbuf[i].nsamples = BUF_FRAMES;
                wbuf[i].looping = false;
                ndspChnWaveBufAdd(MUSIC_CH, &wbuf[i]);
            }
        }
        svcSleepThread(8 * 1000 * 1000LL);                           /* 8 ms */
    }
}

static void setup_channel(int ch, float rate) {
    float mix[12]; memset(mix, 0, sizeof mix); mix[0] = mix[1] = 1.0f;
    ndspChnReset(ch);
    ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
    ndspChnSetRate(ch, rate);
    ndspChnSetFormat(ch, NDSP_FORMAT_STEREO_PCM16);
    ndspChnSetMix(ch, mix);
}

int audio_init(const char *music_dir) {
    ac_init(&core, music_dir);
    LightLock_Init(&core_lock);
    ac_set_lock(&core, lk, ul, &core_lock);
    Result r = ndspInit();
    if (R_FAILED(r)) {                                        /* emulators emulate the DSP and ignore its program, so none needs to be on the SD card */
        s64 emu = 0;
        if (R_SUCCEEDED(svcGetSystemInfo(&emu, 0x20000, 0)) && emu) {
            static u32 blank[256];
            ndspUseComponent(blank, sizeof blank, 0xff, 0xff);
            r = ndspInit();
        }
    }
    if (R_FAILED(r)) return -1;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    setup_channel(MUSIC_CH, 44100.0f);
    for (int i = 0; i < NBUF; i++) {
        bufs[i] = linearAlloc(BUF_FRAMES * 4);
        if (!bufs[i]) { ndspExit(); return -1; }
        memset(bufs[i], 0, BUF_FRAMES * 4);
    }
    memset(wbuf, 0, sizeof wbuf);
    sfx_set_allocator(lin_alloc, lin_free);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    thread = threadCreate(audio_thread, NULL, 64 * 1024, prio - 1, -1, false);   /* above the main thread, any core */
    if (!thread) { ndspExit(); return -1; }
    ready = 1;
    return 0;
}

void audio_exit(void) {
    if (!ready) return;
    quit = 1;
    threadJoin(thread, U64_MAX);
    threadFree(thread);
    for (int c = 0; c <= SFX_CHANNELS; c++) ndspChnReset(c);
    ac_close(&core);
    for (int i = 0; i < ncache; i++) sfx_free(cache[i].s);
    for (int i = 0; i < NBUF; i++) linearFree(bufs[i]);
    ndspExit();
    ready = 0;
}

AudioCore *audio_core(void) { return &core; }

static Sfx *find_sfx(const char *name) {
    for (int i = 0; i < ncache; i++) if (!strcmp(cache[i].name, name)) return cache[i].s;
    if (ncache == MAX_SFX) return NULL;
    char path[96];
    snprintf(path, sizeof path, "romfs:/sfx/%s.ogg", name);
    Sfx *s = sfx_load(path);
    if (s) DSP_FlushDataCache(s->pcm, (size_t)s->frames * 4);
    snprintf(cache[ncache].name, sizeof cache[0].name, "%s", name);
    cache[ncache++].s = s;                                            /* a failed load is cached as NULL too */
    return s;
}

void audio_forget(const char *name) {
    for (int i = 0; ready && i < ncache; i++) if (!strcmp(cache[i].name, name)) {
        for (int k = 0; k < SFX_CHANNELS; k++)                        /* still to be heard: another time */
            if (cache[i].s && sfx_wave[k].data_vaddr == (void *)cache[i].s->pcm && (sfx_wave[k].status == NDSP_WBUF_QUEUED || sfx_wave[k].status == NDSP_WBUF_PLAYING)) return;
        sfx_free(cache[i].s);
        cache[i] = cache[--ncache];
        return;
    }
}

void audio_preload(const char *name) { if (ready) find_sfx(name); }

void audio_sfx(const char *name) {
    if (!ready) return;
    Sfx *s = find_sfx(name);
    if (!s) return;
    int slot = sfx_next++ % SFX_CHANNELS, ch = SFX_FIRST + slot;
    setup_channel(ch, (float)s->rate);
    { float mix[12]; memset(mix, 0, sizeof mix); mix[0] = mix[1] = sfx_volume / 256.0f; ndspChnSetMix(ch, mix); }
    memset(&sfx_wave[slot], 0, sizeof sfx_wave[slot]);
    sfx_wave[slot].data_vaddr = s->pcm;
    sfx_wave[slot].nsamples = (u32)s->frames;
    ndspChnWaveBufAdd(ch, &sfx_wave[slot]);
}
