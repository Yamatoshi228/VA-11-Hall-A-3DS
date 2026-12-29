#include "shmup.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEG 0.01745329252f
#define GATE_L 544.0f                    /* the strip at the right edge: shots end there, enemies wake up there */
#define GATE_R 576.0f

typedef struct { float l, t, r, b; } Box;
static int sh_meet(Box a, Box b) { return a.l < b.r && a.r > b.l && a.t < b.b && a.b > b.t; }
static Box sh_box(float x, float y, float w, float h) { Box b = { x, y, x + w, y + h }; return b; }
/* An enemy's 32x32 body hangs at its corner and turns with the picture (5 degrees a step); the game takes the upright box around it. */
static Box sh_foe_box(const ShmupFoe *f, int age) {
    float a = -5.0f * (float)(age % 72) * DEG, c = 32 * cosf(a), s = 32 * sinf(a);
    float px[4] = { 0, c, s, c + s }, py[4] = { 0, -s, c, c - s };
    Box b = { f->x, f->y, f->x, f->y };
    for (int i = 1; i < 4; i++) {
        if (f->x + px[i] < b.l) b.l = f->x + px[i];
        if (f->x + px[i] > b.r) b.r = f->x + px[i];
        if (f->y + py[i] < b.t) b.t = f->y + py[i];
        if (f->y + py[i] > b.b) b.b = f->y + py[i];
    }
    return b;
}
static Box sh_girl_box(const Shmup *s) { return sh_box(s->x, s->y, 8, 8); }
/* an enemy's ball is round: 14x13 in the middle of its picture */
static int sh_ball_hits(const ShmupShot *b, Box g) {
    float cx = b->x + 12, cy = b->y + 11.5f, nx = cx < g.l ? g.l : cx > g.r ? g.r : cx, ny = cy < g.t ? g.t : cy > g.b ? g.b : cy;
    float dx = (nx - cx) / 7.0f, dy = (ny - cy) / 6.5f;
    return dx * dx + dy * dy < 1.0f;
}
static int sh_outside(float x, float y, float w, float h) { return x + w < 0 || y + h < 0 || y > 360; }      /* the room is 20000 wide: nothing gets out to the right */

int shmup_load(Shmup *s, const char *path) {
    memset(s, 0, sizeof *s);
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[200];
    while (fgets(line, sizeof line, f)) {
        int a, b, c, n = 0;
        line[strcspn(line, "\r\n")] = 0;
        if (sscanf(line, "foe\t%d\t%d\t%d", &a, &b, &c) == 3) {
            if (s->nlevel < SHMUP_FOES && a >= 0 && a <= 3) { s->level[s->nlevel].kind = a; s->level[s->nlevel].x = (float)b; s->level[s->nlevel++].y = (float)c; }
        } else if (sscanf(line, "word\t%d%n", &a, &n) == 1 && a >= 0 && a < 4 && line[n] == '\t') snprintf(s->word[a], sizeof s->word[a], "%.79s", line + n + 1);
    }
    fclose(f);
    return s->nlevel;
}

static void sh_level_start(Shmup *s) {
    memset(s->foe, 0, sizeof s->foe); memset(s->shot, 0, sizeof s->shot); memset(s->ball, 0, sizeof s->ball); memset(s->fx, 0, sizeof s->fx); memset(&s->boss, 0, sizeof s->boss);
    s->nfoe = 0;
    for (int i = 0; i < s->nlevel; i++) {
        if (s->level[i].kind == 3) { s->boss.x = s->level[i].x; s->boss.y = s->level[i].y; s->boss.vx = -1.5f; s->boss.hp = 400; s->boss.alive = 1; continue; }
        ShmupFoe *f = &s->foe[s->nfoe++];
        f->x = s->level[i].x; f->y = s->level[i].y; f->vx = -1.5f; f->kind = s->level[i].kind; f->hp = 10; f->alive = 1;
    }
    s->x = 160; s->y = 192; s->hp = 3; s->alive = 1;
    s->reload = s->itai = s->dead_t = s->won = s->won_t = s->blastoff = s->text = 0;
}
static void sh_enter(Shmup *s, int state) {
    s->state = state; s->t = 0; s->next = 0; s->curtain = 0;
    if (state == SHMUP_PLAY) { sh_level_start(s); s->curtain = -18; }
}
void shmup_begin(Shmup *s) { s->done = 0; sh_enter(s, SHMUP_TITLE); }
int shmup_music(const Shmup *s) { return s->state == SHMUP_PLAY && s->t >= 60; }
float shmup_dark(const Shmup *s) { float a = s->won && s->won_t > 30 ? (float)((s->won_t - 30) / 10) * 0.1f : 0; return a > 1 ? 1 : a; }

static void sh_fx(Shmup *s, int kind, float x, float y) {
    int k = 0;
    for (int i = 0; i < SHMUP_FX; i++) { if (!s->fx[i].alive) { k = i; break; } if (s->fx[i].age > s->fx[k].age) k = i; }
    ShmupFx e = { x, y, kind, 0, 1 }; s->fx[k] = e;
}
static void sh_ball(Shmup *s, float x, float y, float vy) {                  /* whatever threw it, a ball flies left at 3 */
    for (int i = 0; i < SHMUP_BALLS; i++) if (!s->ball[i].alive) { ShmupShot b = { x, y, -3, vy, 0, 1 }; s->ball[i] = b; return; }
}
static void sh_volley(Shmup *s, const ShmupFoe *f) { sh_ball(s, f->x, f->y, 0); sh_ball(s, f->x, f->y, 2); sh_ball(s, f->x, f->y, -2); }

static void sh_foe_clock(Shmup *s, ShmupFoe *f) {                            /* 1, 2 and 3 seconds after it reached the screen */
    int k = f->clock == 60 ? 0 : f->clock == 120 ? 1 : f->clock == 180 ? 2 : -1;
    if (k < 0) return;
    if (f->kind == 0) { if (k == 2) f->vx = -1.5f; else { f->vy = k ? 1.2f : -1.2f; sh_volley(s, f); } }
    else if (f->kind == 1) { if (k == 2) f->vx = 1.5f; else f->vy = k ? -1.2f : 1.2f; if (k) sh_volley(s, f); }
    else { if (k == 0) { f->vy = -2.2f; f->vx = -3; } else if (k == 1) f->vy = 1.2f; else { f->vx = 2.5f; f->vy = -2.5f; } if (k) sh_volley(s, f); }
}

/* The boss's gun goes up and down on its own and has five programs in a round of 800 steps. */
static void sh_gun(Shmup *s) {
    static const struct { int type, rate, num, from, to; float speed; } P[5] = {
        { 4, 5, 3, 15, 60, 5 }, { 2, 25, 3, 120, 190, 5 }, { 4, 10, 5, 240, 360, 5 }, { 8, 15, 3, 390, 520, 4 }, { 8, 10, 5, 580, 780, 3 } };
    float x = s->boss.x, y = s->boss.gun_y;
    int t = ++s->boss.gun_t;
    if (t >= 800) t = s->boss.gun_t = 0;
    for (int i = 0; i < 5; i++) {
        if (s->boss.wait[i] <= 0 && t >= P[i].from && t <= P[i].to) {
            float v = P[i].speed, step = v / ((float)P[i].num * 1.2f);
            if (P[i].type == 4) for (int k = 0; k < P[i].num; k++) sh_ball(s, x, y, -(v - step * (float)k) * sinf((-180 + 36 * sinf((float)t * 10 * DEG)) * DEG));      /* a waving stream */
            else if (P[i].type == 2) for (int a = 0; a < 3; a++) for (int k = 0; k < P[i].num; k++) sh_ball(s, x, y, -(v - step * (float)k) * sinf((float)(a == 0 ? -180 : a == 1 ? -200 : -160) * DEG));
            else for (int k = 0; k < P[i].num; k++) sh_ball(s, x, y, -v * sinf((-210 + 60.0f / (float)P[i].num * ((float)k + 0.5f)) * DEG));                        /* a fan */
            s->boss.wait[i] = P[i].rate;
        }
        s->boss.wait[i]--;
    }
}

static void sh_hurt(Shmup *s, unsigned *snd) {                               /* the girl was touched: a flash, and one of her two cries */
    *snd |= SHS_HURT; s->hp--;
    sh_fx(s, SHF_HIT, s->x, s->y);
    if (s->hp >= 1) { *snd |= s->itai ? SHS_ITAI1 : SHS_ITAI2; s->itai = !s->itai; }
}

static void sh_girl(Shmup *s, unsigned keys, unsigned *snd) {
    if (!s->won) {
        float v = keys & SHK_SLOW ? 2 : 4;
        if ((keys & SHK_UP) && s->y - v >= 32) s->y -= v;
        if ((keys & SHK_DOWN) && s->y + v <= 320) s->y += v;
        if ((keys & SHK_LEFT) && s->x - v >= 96) s->x -= v;
        if ((keys & SHK_RIGHT) && s->x + v <= 536) s->x += v;
        if (!(keys & SHK_FIRE)) s->reload = 0;
        else if (s->reload > 0) s->reload--;
        else {
            for (int k = -1; k <= 1; k++) for (int i = 0; i < SHMUP_SHOTS; i++) if (!s->shot[i].alive) {
                ShmupShot b = { s->x, s->y, 8 * cosf(10 * DEG * (float)k), 8 * sinf(10 * DEG * (float)k), 0, 1 }; s->shot[i] = b; break; }
            s->reload = 5; *snd |= SHS_SHOT;
        }
        if (s->hp <= 0) { sh_fx(s, SHF_BOOMLEFT, s->x, s->y); *snd |= SHS_BOOM | SHS_DEAD; s->alive = 0; s->dead_t = 0; }
        return;
    }
    if (s->won_t >= 420) {                                                /* she flies off */
        if (!s->blastoff) {
            int busy = 0; for (int i = 0; i < SHMUP_FX; i++) busy |= s->fx[i].alive && s->fx[i].kind != SHF_HIT;
            if (!busy) { sh_fx(s, SHF_BOOMLEFT, s->x - 53, s->y + 16); *snd |= SHS_BOOM; s->blastoff = 1; }
        }
        s->x += 5;
        return;
    }
    if (s->x == 320 && s->y == 180) s->text = 1;
    s->x += s->x > 320 ? -1 : s->x < 320 ? 1 : 0;
    s->y += s->y > 180 ? -1 : s->y < 180 ? 1 : 0;
}

static void sh_play(Shmup *s, unsigned keys, unsigned *snd) {
    /* timers and moves */
    for (int i = 0; i < s->nfoe; i++) {
        ShmupFoe *f = &s->foe[i];
        if (!f->alive) continue;
        if (f->met) { f->clock++; sh_foe_clock(s, f); }
        if (f->hp <= 0) { sh_fx(s, SHF_BOOM, f->x, f->y); *snd |= SHS_BOOM; f->alive = 0; continue; }
        Box b = sh_foe_box(f, s->t);
        if (!f->met && b.l < GATE_R && b.r > GATE_L) f->met = 1;
        f->x += f->vx; f->y += f->vy;
        if (sh_outside(f->x - 16, f->y - 16, 32, 32) || (f->met && f->vx > 0 && f->x > 700)) f->alive = 0;      /* gone, or never to return */
    }
    if (s->boss.alive) {
        if (s->boss.met) {
            s->boss.clock++;
            if (s->boss.clock == 90) s->boss.vx = 0;
            if (s->boss.clock == 130) { s->boss.gun_on = 1; s->boss.gun_y = s->boss.y; }
            if (s->boss.clock >= 90 && s->boss.count < 12) s->boss.count += 0.2f;
        }
        if (s->boss.hp <= 0) { sh_fx(s, SHF_BOOM, s->boss.x, s->boss.y); *snd |= SHS_BOOM; s->boss.alive = 0; s->won = 1; s->won_t = 0; s->done = 1; }
        else {
            if (!s->boss.met && s->boss.x < GATE_R && s->boss.x + 32 > GATE_L) s->boss.met = 1;
            s->boss.x += s->boss.vx;
            if (s->boss.gun_on) {
                if (s->boss.clock == 190) s->boss.gun_v = 1;
                if (s->boss.gun_y >= 320) s->boss.gun_v = -1; else if (s->boss.gun_y <= 0) s->boss.gun_v = 1;
                s->boss.gun_y += (float)s->boss.gun_v;
            }
        }
    }
    if (s->alive) sh_girl(s, keys, snd);
    for (int i = 0; i < SHMUP_SHOTS; i++) if (s->shot[i].alive) {
        ShmupShot *b = &s->shot[i];
        if (++b->age > 50) { b->alive = 0; continue; }
        b->x += b->vx; b->y += b->vy;
    }
    for (int i = 0; i < SHMUP_BALLS; i++) if (s->ball[i].alive) {
        ShmupShot *b = &s->ball[i];
        b->x += b->vx; b->y += b->vy;
        if (sh_outside(b->x, b->y, 25, 22)) b->alive = 0;
    }
    for (int i = 0; i < SHMUP_FX; i++) if (s->fx[i].alive && ++s->fx[i].age >= 20) s->fx[i].alive = 0;

    /* what touches what */
    for (int i = 0; i < s->nfoe; i++) s->foe[i].flash = 0;
    s->boss.flash = 0;
    for (int i = 0; i < SHMUP_SHOTS; i++) if (s->shot[i].alive) {
        Box b = sh_box(s->shot[i].x, s->shot[i].y, 26, 22);
        int hit = 0;
        for (int k = 0; k < s->nfoe && !hit; k++) if (s->foe[k].alive && s->foe[k].x < 620 && sh_meet(b, sh_foe_box(&s->foe[k], s->t))) { s->foe[k].hp--; s->foe[k].flash = 1; hit = 1; }
        if (!hit && s->boss.alive && sh_meet(b, sh_box(s->boss.x, s->boss.y, 32, 32))) { s->boss.hp--; s->boss.flash = 1; hit = 1; }
        if (hit || b.r > GATE_L) s->shot[i].alive = 0;
    }
    if (s->alive) {
        Box g = sh_girl_box(s);
        for (int k = 0; k < s->nfoe; k++) if (s->foe[k].alive && s->foe[k].x < 620 && sh_meet(g, sh_foe_box(&s->foe[k], s->t))) {
            s->foe[k].alive = 0; sh_fx(s, SHF_BOOM, s->foe[k].x, s->foe[k].y); *snd |= SHS_BOOM; sh_hurt(s, snd); }
        if (s->boss.alive && sh_meet(g, sh_box(s->boss.x, s->boss.y, 32, 32))) { s->hp--; sh_fx(s, SHF_BOOM, s->boss.x, s->boss.y); *snd |= SHS_BOOM | SHS_HURT; }
        if (!s->won) for (int i = 0; i < SHMUP_BALLS; i++) if (s->ball[i].alive && sh_ball_hits(&s->ball[i], g)) { s->ball[i].alive = 0; sh_hurt(s, snd); }
    }
    if (s->boss.alive && s->boss.gun_on) sh_gun(s);
}

unsigned shmup_step(Shmup *s, unsigned keys) {
    unsigned snd = 0;
    s->t++;
    if (s->curtain < 0) s->curtain++;
    else if (s->curtain > 0 && ++s->curtain > 18) { sh_enter(s, s->next); return 0; }
    if (s->state == SHMUP_TITLE) {
        if (!s->curtain && (keys & SHK_NO)) s->state = SHMUP_LEAVE;
        else if (!s->curtain && (keys & SHK_YES)) { s->next = SHMUP_PLAY; s->curtain = 1; snd |= SHS_START; }
    } else if (s->state == SHMUP_OVER) {
        if (keys & SHK_NO) s->state = SHMUP_LEAVE;
        else if (keys & SHK_YES) sh_enter(s, SHMUP_PLAY);
    } else if (s->state == SHMUP_PLAY) {
        if (s->won) s->won_t++;
        sh_play(s, keys, &snd);
        if (!s->alive && ++s->dead_t == 60) { s->next = SHMUP_OVER; s->curtain = 1; }
        if (s->won && s->alive && s->won_t >= 600) s->state = SHMUP_LEAVE;
    }
    return snd;
}
