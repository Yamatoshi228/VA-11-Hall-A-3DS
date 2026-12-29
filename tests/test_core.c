/* The playback core without real files: made-up tracks of a known length, whose samples say which track they come from. */
#include "../source/audio_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct Music { int id; long len, pos; };
static int open_now;
Music *music_open(const char *path) {
    const char *n = strrchr(path, '/') + 1;
    if (*n < 'a' || *n > 'd') return NULL;
    Music *m = malloc(sizeof *m); m->id = *n - 'a' + 1; m->len = 1000 * m->id; m->pos = 0; open_now++; return m;
}
long music_read(Music *m, int16_t *out, long frames) {
    long n = m->len - m->pos; if (n > frames) n = frames;
    for (long i = 0; i < n * 2; i++) out[i] = (int16_t)m->id;
    m->pos += n; return n;
}
int music_rewind(Music *m) { m->pos = 0; return 0; }
long music_total_frames(const Music *m) { return m->len; }
int music_rate(const Music *m) { (void)m; return 44100; }
void music_close(Music *m) { free(m); open_now--; }
int main(void) {
    static int16_t out[20000];
    const char *list[2] = { "a", "b" };
    AudioCore c; ac_init(&c, "x"); ac_set_list(&c, list, 2);
    /* a song over the playlist: when it ends the first goes on where it was, in the same buffer, and the list continues after it */
    ac_play_index(&c, 1); ac_fill(&c, out, 300);
    assert(ac_interrupt(&c, "nothing") == -1 && c.index == 1 && c.pos_frames == 300 && ac_playing(&c));
    assert(ac_interrupt(&c, "c") == 0 && c.index == -1 && open_now == 2);
    ac_fill(&c, out, 5000);
    assert(out[2 * 2999] == 3 && out[2 * 3000] == 2 && out[2 * 4699] == 2 && out[2 * 4700] == 1 && open_now == 1 && c.index == 0);
    /* told to go back early */
    ac_play_index(&c, 1); ac_fill(&c, out, 700); ac_interrupt(&c, "d"); ac_fill(&c, out, 10); assert(out[0] == 4);
    ac_resume(&c); assert(c.index == 1 && c.pos_frames == 700); ac_resume(&c); assert(c.pos_frames == 700 && open_now == 1);
    /* over a song that repeats, over silence, and stopped or replaced while one waits */
    ac_play_name(&c, "a", 1); ac_fill(&c, out, 400); ac_interrupt(&c, "b"); ac_fill(&c, out, 5000);
    assert(out[2 * 1999] == 2 && out[2 * 2000] == 1 && out[2 * 4999] == 1 && c.loop);
    ac_stop(&c); assert(open_now == 0); ac_interrupt(&c, "a"); ac_fill(&c, out, 1500); assert(out[2 * 999] == 1 && out[2 * 1000] == 0 && open_now == 0);
    ac_play_name(&c, "a", 1); ac_interrupt(&c, "b"); ac_stop(&c); assert(open_now == 0 && !ac_playing(&c));
    ac_play_name(&c, "a", 1); ac_interrupt(&c, "b"); ac_play_index(&c, 0); assert(open_now == 1); ac_resume(&c); assert(c.index == 0);
    /* an opening that leads into its loop; a missing opening goes straight to the loop; another song forgets the loop */
    ac_play_then(&c, "a", "b"); ac_fill(&c, out, 990); assert(out[0] == 1); ac_fill(&c, out, 30); assert(out[2 * 9] == 1 && out[2 * 10] == 2 && open_now == 1);
    for (int i = 0; i < 9; i++) ac_fill(&c, out, 1000);
    assert(out[0] == 2 && out[2 * 999] == 2 && ac_playing(&c));
    ac_play_then(&c, "nothing", "b"); ac_fill(&c, out, 5000); assert(out[2 * 4999] == 2);
    ac_play_then(&c, "a", "b"); ac_play_name(&c, "a", 0); ac_fill(&c, out, 1500); assert(out[2 * 999] == 1 && out[2 * 1000] == 0);
    ac_close(&c); assert(open_now == 0);
    printf("playback core: a song over the music, and back again OK\n");
    return 0;
}
