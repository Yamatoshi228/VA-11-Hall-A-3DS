/* The game on the CRT console: the level of each language, moving and shooting, lives, the boss's gun, winning and losing.
 * Two whole games are played: one by a girl who never moves, one by a small robot that dodges. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../source/shmup.h"
#define CHECK(c) do { n++; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
static int n, bad;
static Shmup s, look;

static int alive(void) { int k = 0; for (int i = 0; i < s.nfoe; i++) k += s.foe[i].alive; return k; }
static int balls(void) { int k = 0; for (int i = 0; i < SHMUP_BALLS; i++) k += s.ball[i].alive; return k; }
static int shots(void) { int k = 0; for (int i = 0; i < SHMUP_SHOTS; i++) k += s.shot[i].alive; return k; }
static void play_now(void) { shmup_begin(&s); shmup_step(&s, SHK_YES); for (int i = 0; i < 40 && s.state != SHMUP_PLAY; i++) shmup_step(&s, 0); CHECK(s.state == SHMUP_PLAY); }
/* the robot: tries each direction a little ahead in a copy of the game and takes the one that hurts least */
static unsigned robot(void) {
    static const unsigned D[9] = { 0, SHK_UP, SHK_DOWN, SHK_LEFT, SHK_RIGHT, SHK_UP | SHK_LEFT, SHK_UP | SHK_RIGHT, SHK_DOWN | SHK_LEFT, SHK_DOWN | SHK_RIGHT };
    float best = 1e9f; unsigned take = 0;
    float ty = 180, tx = 1e9f;
    for (int i = 0; i < s.nfoe; i++) if (s.foe[i].alive && s.foe[i].x < tx && s.foe[i].x > s.x) { tx = s.foe[i].x; ty = s.foe[i].y; }
    if (s.boss.alive && s.boss.x < 600) ty = s.boss.y + 4;
    for (int d = 0; d < 9; d++) {
        look = s;
        for (int k = 0; k < 24; k++) shmup_step(&look, (k < 9 ? D[d] : 0) | SHK_FIRE);
        float cost = (float)(s.hp - look.hp) * 1000 + fabsf(look.y - ty) + fabsf(look.x - 170) * 0.3f;
        if (cost < best) { best = cost; take = D[d]; }
    }
    return take | SHK_FIRE;
}

int main(int argc, char **argv) {
    char p[300]; if (argc < 2) return 2;
    snprintf(p, sizeof p, "%s/ru/shmup.txt", argv[1]);
    FILE *f = fopen(p, "r");
    if (f) { fclose(f); CHECK(shmup_load(&s, p) == 290); for (int i = 0; i < 4; i++) CHECK(s.word[i][0]); CHECK((unsigned char)s.word[1][0] >= 0xD0); }
    snprintf(p, sizeof p, "%s/shmup.txt", argv[1]);
    CHECK(shmup_load(&s, p) == 290); for (int i = 0; i < 4; i++) CHECK(s.word[i][0]);
    int kinds[4] = { 0 }; for (int i = 0; i < s.nlevel; i++) kinds[s.level[i].kind]++;
    CHECK(kinds[0] == 145 && kinds[1] == 107 && kinds[2] == 37 && kinds[3] == 1);

    /* the title: B leaves, A starts behind the curtain */
    shmup_begin(&s); CHECK(s.state == SHMUP_TITLE && !shmup_music(&s)); shmup_step(&s, SHK_NO); CHECK(s.state == SHMUP_LEAVE);
    shmup_begin(&s); CHECK(shmup_step(&s, SHK_YES) == SHS_START && s.curtain == 1);
    play_now(); CHECK(s.hp == 3 && s.x == 160 && s.y == 192 && alive() == 289);

    /* the walls, the two speeds, three shots every sixth step, which end at the right edge */
    for (int i = 0; i < 200; i++) shmup_step(&s, SHK_UP | SHK_LEFT);
    CHECK(s.x == 96 && s.y == 32); CHECK(shmup_music(&s));
    for (int i = 0; i < 200; i++) shmup_step(&s, SHK_DOWN | SHK_RIGHT);
    CHECK(s.x == 536 && s.y == 320);
    shmup_step(&s, SHK_LEFT | SHK_SLOW); CHECK(s.x == 534);
    play_now(); { int k = 0; for (int i = 0; i < 60; i++) k += (shmup_step(&s, SHK_FIRE) & SHS_SHOT) != 0; CHECK(k == 10); CHECK(shots() > 12 && shots() <= 30); }
    for (int i = 0; i < 60; i++) shmup_step(&s, 0);
    CHECK(shots() == 0);

    /* she stands still: three hits, game over, and the question */
    play_now(); { int hurt = 0, i = 0; for (; i < 20000 && s.state == SHMUP_PLAY; i++) hurt += (shmup_step(&s, 0) & SHS_HURT) != 0;
        CHECK(s.state == SHMUP_OVER && hurt >= 1 && i > 600); printf("standing still: over after %d s\n", i / 60); }
    CHECK(!shmup_music(&s)); shmup_step(&s, SHK_YES); CHECK(s.state == SHMUP_PLAY && s.hp == 3 && alive() == 289);

    /* the boss's gun: one round of 800 steps, counted against the numbers in the game's boss_pattern object */
    play_now(); s.nfoe = 0; s.boss.x = 570; s.y = 32; s.x = 96;
    { int thrown = 0, was = 0; float top = 0, low = 0;
      for (int i = 0; i < 140 || s.boss.gun_t; i++) { s.hp = 3; shmup_step(&s, 0); if (s.boss.gun_t == 0 && i > 200) break;
        if (s.boss.gun_t) { int now = 0; for (int k = 0; k < SHMUP_BALLS; k++) if (s.ball[k].alive && s.ball[k].age == 0) { s.ball[k].age = 1; now++; if (s.ball[k].vy > low) low = s.ball[k].vy; if (s.ball[k].vy < top) top = s.ball[k].vy; } thrown += now; was = now > was ? now : was; }
        CHECK(s.boss.gun_y >= 0 && s.boss.gun_y <= 320); }
      /* 10 x 3, 3 x 9, 13 x 5, 9 x 3 and 21 x 5 balls */
      CHECK(thrown == 10 * 3 + 3 * 9 + 13 * 5 + 9 * 3 + 21 * 5); CHECK(was == 9);
      CHECK(fabsf(top + low) < 0.4f && low > 2.8f && low < 3.0f); CHECK(s.boss.x > 430 && s.boss.x < 445); }

    /* the victory: black behind her, the words, and home */
    s.boss.hp = 1; s.y = 180; s.hp = 3; { int i = 0, said = 0; for (; i < 3000 && s.state == SHMUP_PLAY; i++) { shmup_step(&s, SHK_FIRE); if (!s.won) { s.hp = 3; } said |= s.text; }
        CHECK(s.state == SHMUP_LEAVE && s.done && said && s.won_t == 600 && shmup_dark(&s) == 1.0f && s.x > 640); }

    /* a whole game by the robot, with fresh hearts when they run out: every enemy comes, nothing gets stuck, the lists are long enough */
    play_now(); { int i = 0, most = 0, lost = 0; unsigned k = 0;
        for (; i < 40000 && s.state == SHMUP_PLAY; i++) {
            int busy = 0; for (int j = 0; j < s.nfoe; j++) busy |= s.foe[j].alive && s.foe[j].x < 640;
            if (i % 6 == 0) k = busy || (s.boss.alive && s.boss.x < 600) ? robot() : SHK_FIRE;
            int hp = s.hp; shmup_step(&s, k); if (s.hp < hp) lost += hp - s.hp; if (s.hp < 2 && !s.won) s.hp = 3;
            int b = balls(); if (b > most) most = b; if (balls() + shots() < 0) return 1; }
        printf("robot: boss beaten after %d s, %d hits taken, at most %d balls in the air\n", i / 60 - 10, lost, most);
        CHECK(s.state == SHMUP_LEAVE && s.done && most < SHMUP_BALLS - 20 && i / 60 > 180); }
    printf("game on the console: %d checks, %d failed\n", n, bad);
    return bad != 0;
}
