/* Headless host simulator: runs the REAL source/main.c against stub citro2d/libctru and logs
 * every draw call so tools/render_log.py can reproduce what the 3DS would draw.
 *   host_sim <data_dir> <log> <frames> [A@12 ...]   keys: A B L R SELECT START UP DOWN LEFT RIGHT, touch: T@frame:x,y  D@frame:x,y,x2,y2 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static const char *DATA_DIR; static FILE *LOG;
#include <sys/stat.h>
static void map_path(const char *p, char *out, size_t n) {
    if (!strncmp(p, "romfs:/", 7)) snprintf(out, n, "%s/romfs/%s", DATA_DIR, p + 7);
    else if (!strncmp(p, "sdmc:/", 6)) snprintf(out, n, "%s/sdmc/%s", DATA_DIR, p + 6);      /* the SD card lives in <data>/sdmc */
    else snprintf(out, n, "%s", p);
}
static FILE *host_fopen(const char *p, const char *m) { char b[512]; map_path(p, b, sizeof b); return fopen(b, m); }
#ifdef _WIN32
#include <direct.h>
static int host_mkdir(const char *p, int m) { char b[512]; (void)m; map_path(p, b, sizeof b); return _mkdir(b); }
#else
static int host_mkdir(const char *p, mode_t m) { char b[512]; map_path(p, b, sizeof b); return mkdir(b, m); }
#endif
static int host_rename(const char *a, const char *c) { char b1[512], b2[512]; map_path(a, b1, sizeof b1); map_path(c, b2, sizeof b2); return rename(b1, b2); }
static int host_remove(const char *p) { char b[512]; map_path(p, b, sizeof b); return remove(b); }
#define fopen host_fopen
#undef mkdir
#define mkdir host_mkdir
#define rename host_rename
#define remove host_remove
#define main app_main
#include "../source/script.c"
#include "../source/mixer.c"
#include "../source/music.c"
#include "../source/audio_core.c"
#include "../source/save.c"
#include "../source/playlist.c"
#include "../source/shop.c"
#include "../source/apps.c"
#include "../source/shmup.c"
#include "../source/textlog.c"
#include "../source/trophy.c"
#include "../source/book.c"
#include "../source/story.c"
#include "../source/bar.c"
#include "../source/endings.c"
#include "../source/anna.c"
#include "../source/sunday.c"
#include "../source/extras.c"
#define VA11_MISSING_TRACE(sheet) fprintf(LOG, "MISSING %s\n", sheet)
#define VA11_TROPHY_SHOW (getenv("VA11_TROPHIES") != NULL)
#define VA11_WIPES (getenv("VA11_WIPES") != NULL)
#define VA11_TROPHY_TRACE(id) fprintf(LOG, "P %s\n", id)
#define VA11_SHAKE_TRACE() fprintf(LOG, "A shake\n")
#define VA11_BGM_TRACE(name) fprintf(LOG, "A bgm %s\n", (name) ? (name) : "-")
#include "../source/main.c"
#undef main
#undef fopen

static int g_frame, g_max, g_target;
static struct { int frame; u32 key; int tx, ty, hold; } EV[4096]; static int nev;
static int dummy_sheets[200]; static char sheet_names[200][24]; static int nsheet_names;
static int tgt_ids[2];

void gfxInitDefault(void) {} void gfxExit(void) {}
/* --- audio facade: the REAL playback core, pulled once per frame like the 3DS audio thread would */
static AudioCore g_core; static int g_audio_ok; static unsigned g_last_started;
int audio_init(const char *dir) { (void)dir; char p[512]; snprintf(p, sizeof p, "%s/sdmc/3ds/va11ds/audio", DATA_DIR); ac_init(&g_core, p); g_audio_ok = 1; return 0; }
void audio_exit(void) { ac_close(&g_core); }
AudioCore *audio_core(void) { return &g_core; }
void audio_preload(const char *name) { (void)name; }
void audio_forget(const char *name) { (void)name; }
void audio_sfx_volume(int v) { fprintf(LOG, "A sfxvol %d\n", v); }
void audio_sfx(const char *name) {
    char p[512]; snprintf(p, sizeof p, "%s/romfs/sfx/%s.ogg", DATA_DIR, name);
    Sfx *s = sfx_load(p);                                         /* really decode it, as the device would */
    fprintf(LOG, "A sfx %s %ld\n", name, s ? s->frames : -1L);
    sfx_free(s);
}
static void audio_pump(void) {
    static int16_t tmp[735 * 2];
    if (!g_audio_ok) return;
    ac_fill(&g_core, tmp, 735);                                   /* 1/60 s of 44.1 kHz */
    if (g_core.tracks_started != g_last_started) { g_last_started = g_core.tracks_started; fprintf(LOG, "A track %d %s\n", g_core.index, g_core.index >= 0 ? g_core.list[g_core.index] : "-"); }
}
static int hold_a[64], hold_b[64], nhold, boss_at; static u32 hold_k[64];                   /* A@10-90: held from frame 10 to 90;  BOSS@n: the console's game jumps to its boss */
static u32 held(void) { u32 k = 0; for (int i = 0; i < nhold; i++) if (g_frame >= hold_a[i] && g_frame <= hold_b[i]) k |= hold_k[i]; return k; }
int aptMainLoop(void) { audio_pump(); g_frame++; if (boss_at && g_frame == boss_at) { sm.nfoe = 0; sm.boss.x = 580; sm.boss.hp = 30; } fprintf(LOG, "F %d\n", g_frame); return g_frame <= g_max; }
void hidScanInput(void) {}
u32 hidKeysHeld(void) { u32 k = held(); for (int i = 0; i < nev; i++) if (EV[i].frame == g_frame) k |= EV[i].key; return k; }
u32 hidKeysDown(void) { u32 k = 0; for (int i = 0; i < nev; i++) if (EV[i].frame == g_frame && !EV[i].hold) k |= EV[i].key; if (k) fprintf(LOG, "K %u\n", k); return k; }
void hidTouchRead(touchPosition *tp) { tp->px = tp->py = 0; for (int i = 0; i < nev; i++) if (EV[i].frame == g_frame && (EV[i].key & KEY_TOUCH)) { tp->px = (unsigned short)EV[i].tx; tp->py = (unsigned short)EV[i].ty; } }
Result romfsInit(void) { return 0; } Result romfsExit(void) { return 0; }
void C3D_Init(size_t n) { (void)n; } void C3D_Fini(void) {} int C2D_Init(size_t n) { (void)n; return 1; } void C2D_Fini(void) {} void C2D_Prepare(void) {}
C3D_RenderTarget *C2D_CreateScreenTarget(int screen, int side) { (void)side; tgt_ids[screen] = screen; return (C3D_RenderTarget *)&tgt_ids[screen]; }
/* The 3DS keeps a depth for every pixel a picture touches, see-through ones too: whatever is drawn later with a lower z
 * inside that area does not show.  Pictures that vanish completely are logged as HIDDEN. */
static struct { float x, y, w, h, z; } cover[600]; static int ncover;
static void cover_add(float x, float y, float w, float h, float z) { if (ncover < 600) { cover[ncover].x = x; cover[ncover].y = y; cover[ncover].w = w; cover[ncover].h = h; cover[ncover++].z = z; } }
static void cover_check(C2D_Image im, float x, float y, float z, float sx, float sy) {
    static short at[64][4096];                                   /* which entry of sprs[] a picture is, + 1 */
    int sh = (int)((int *)im.tex - dummy_sheets), idx = (int)(uintptr_t)im.subtex;
    if (sh < 0 || sh >= 64 || idx < 0 || idx >= 4096) return;
    int k = at[sh][idx] - 1;
    if (k < 0 || sheets[sprs[k].slot].h != (C2D_SpriteSheet)im.tex || sprs[k].idx != idx) {
        for (k = 0; k < nspr; k++) if (sprs[k].slot >= 0 && sprs[k].slot < nsheets && sprs[k].idx == idx && sheets[sprs[k].slot].h == (C2D_SpriteSheet)im.tex) break;
        if (k == nspr) return;                                  /* the font, news pages */
        at[sh][idx] = (short)(k + 1);
    }
    float w = sprs[k].w * sx, h = sprs[k].h * sy;
    for (int i = 0; i < ncover; i++) if (cover[i].z > z + 0.0001f && x >= cover[i].x && y >= cover[i].y && x + w <= cover[i].x + cover[i].w && y + h <= cover[i].y + cover[i].h) {
        fprintf(LOG, "HIDDEN %s\n", sprs[k].name); break; }
    cover_add(x, y, w, h, z);
}
void C3D_FrameBegin(int f) { (void)f; } void C3D_FrameEnd(int f) { (void)f; }
void C2D_TargetClear(C3D_RenderTarget *t, u32 c) { fprintf(LOG, "C %d %08x\n", *(int *)t, c); }
void C2D_SceneBegin(C3D_RenderTarget *t) { g_target = *(int *)t; fprintf(LOG, "S %d\n", g_target); ncover = 0; }
u32 C2D_Color32(int r, int g, int b, int a) { return (u32)r | (u32)g << 8 | (u32)b << 16 | (u32)a << 24; }
/* How much picture memory a sheet takes on the console: its pictures' area, rounded up to the next size a texture can have.
 * The log gets "M <KB in use now> <sheet>" whenever that changes. */
static int sheet_kb[200], sheet_on[200], pic_kb;
static int sheet_size(const char *path) {
    FILE *f = fopen(path, "r"); char l[256], q[600]; double area = 0; int bits = 32;
    if (!f) return 0;
    if (fgets(l, sizeof l, f)) bits = strstr(l, "rgba5551") || strstr(l, "rgba4") || strstr(l, "rgb565") ? 16 : strstr(l, "la4") || strstr(l, "etc1a4") ? 8 : strstr(l, "etc1") ? 4 : 32;
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0; if (!l[0]) continue;
        snprintf(q, sizeof q, "%s/gfx/%s", DATA_DIR, l);
        FILE *g = fopen(q, "rb"); unsigned char h[24]; if (!g) continue;
        if (fread(h, 1, 24, g) == 24) area += (double)(h[18] << 8 | h[19]) * (h[22] << 8 | h[23]);
        fclose(g);
    }
    fclose(f);
    double k = 4096; while (k < area * 1.08) k *= 2;
    return (int)(k * bits / 8192);
}
static C2D_SpriteSheet sheet_in(int i) {
    if (!sheet_on[i]) pic_kb += sheet_kb[i];
    sheet_on[i]++; fprintf(LOG, "M %d %s\n", pic_kb, sheet_names[i]);
    return (C2D_SpriteSheet)&dummy_sheets[i];
}
C2D_SpriteSheet C2D_SpriteSheetLoad(const char *p) {
    char name[24], path[512];
    if (sscanf(p, "romfs:/gfx/%23[^.].t3x", name) != 1) return NULL;
    snprintf(path, sizeof path, "%s/gfx/%s.t3s", DATA_DIR, name);
    FILE *f = fopen(path, "r"); if (!f) return NULL; fclose(f);
    for (int i = 0; i < nsheet_names; i++) if (!strcmp(sheet_names[i], name)) return sheet_in(i);
    if (nsheet_names >= 199) return NULL;
    snprintf(sheet_names[nsheet_names], 24, "%s", name);
    sheet_kb[nsheet_names] = sheet_size(path);
    return sheet_in(nsheet_names++);
}
void C2D_SpriteSheetFree(C2D_SpriteSheet s) {
    int i = (int)((__typeof__(&dummy_sheets[0]))s - dummy_sheets);
    if (sheet_on[i] && !--sheet_on[i]) pic_kb -= sheet_kb[i];
    fprintf(LOG, "M %d -%s\n", pic_kb, sheet_names[i]);
}
C2D_Image C2D_SpriteSheetGetImage(C2D_SpriteSheet s, size_t i) { C2D_Image im = { s, (void *)(uintptr_t)i }; return im; }
void C2D_AlphaImageTint(C2D_ImageTint *t, float a) { t->a = a; }
void C2D_PlainImageTint(C2D_ImageTint *t, u32 c, float blend) { (void)blend; t->a = (float)(c >> 24) / 255.0f; }
void host_text_trace(const char *s, float x, float y, float sz, u32 color, float wrap) {
    fprintf(LOG, "T %.0f %.0f %.2f %08x %.0f ", x, y, sz, color, wrap);
    for (const char *p = s; *p; p++) { if (*p == '\n') fputs("\\n", LOG); else fputc(*p, LOG); }
    fputc('\n', LOG);
}
int C2D_DrawImageAt(C2D_Image im, float x, float y, float z, const C2D_ImageTint *t, float sx, float sy) {
    cover_check(im, x, y, z, sx, sy);
    fprintf(LOG, "I %s %d %.1f %.1f %.2f %.2f", sheet_names[(int *)im.tex - dummy_sheets], (int)(uintptr_t)im.subtex, x, y, z, t ? t->a : 1.0f);
    if (sx != 1.0f || sy != 1.0f) fprintf(LOG, " scale %.2f %.2f", sx, sy);
    fputc('\n', LOG); return 1;
}
int C2D_DrawImageAtRotated(C2D_Image im, float x, float y, float z, float angle, const C2D_ImageTint *t, float sx, float sy) {
    (void)t; (void)sx; (void)sy;
    fprintf(LOG, "I %s %d %.1f %.1f %.2f 1.00 rot %.3f\n", sheet_names[(int *)im.tex - dummy_sheets], (int)(uintptr_t)im.subtex, x, y, z, angle); return 1;
}
int C2D_DrawRectSolid(float x, float y, float z, float w, float h, u32 c) { cover_add(x, y, w, h, z); fprintf(LOG, "R %.1f %.1f %.1f %.1f %08x %.2f\n", x, y, w, h, c, z); return 1; }
C2D_TextBuf C2D_TextBufNew(size_t n) { (void)n; return (C2D_TextBuf)&dummy_sheets[199]; }
void C2D_TextBufDelete(C2D_TextBuf b) { (void)b; } void C2D_TextBufClear(C2D_TextBuf b) { (void)b; }
const char *C2D_TextParse(C2D_Text *t, C2D_TextBuf b, const char *s) { (void)b; t->s = s; return s; }
void C2D_TextOptimize(const C2D_Text *t) { (void)t; }
void C2D_DrawText(const C2D_Text *t, u32 flags, float x, float y, float z, float sx, float sy, ...) {
    va_list ap; va_start(ap, sy);
    u32 color = va_arg(ap, u32); double wrap = (flags & C2D_WordWrap) ? va_arg(ap, double) : 0; va_end(ap);
    (void)z; fprintf(LOG, "T %.0f %.0f %.2f %08x %.0f ", x, y, sx, color, wrap);
    for (const char *p = t->s; *p; p++) { if (*p == '\n') fputs("\\n", LOG); else fputc(*p, LOG); }
    fputc('\n', LOG);
}

int main(int argc, char **argv) {
    if (argc < 4) return 2;
    DATA_DIR = argv[1]; LOG = fopen(argv[2], "w"); g_max = atoi(argv[3]);
    if (!getenv("VA11_KEEP_SAVES")) { char cmd[600]; snprintf(cmd, sizeof cmd, "rm -rf %s/sdmc/3ds/va11ds/save %s/sdmc/3ds/va11ds/playlist.txt", DATA_DIR, DATA_DIR); if (system(cmd)) {} }   /* every run starts without saves (tests can keep them) */
    static const struct { const char *n; u32 k; } K[] = { {"A", KEY_A}, {"B", KEY_B}, {"L", KEY_L}, {"R", KEY_R}, {"SELECT", KEY_SELECT},
        {"START", KEY_START}, {"X", KEY_X}, {"Y", KEY_Y}, {"UP", KEY_DUP}, {"DOWN", KEY_DDOWN}, {"LEFT", KEY_DLEFT}, {"RIGHT", KEY_DRIGHT} };
    for (int i = 4; i < argc && nev < 4096; i++) {
        char name[16]; int fr, x, y;
        int x2, y2;
        if (sscanf(argv[i], "BOSS@%d", &fr) == 1) { boss_at = fr; continue; }
        if (sscanf(argv[i], "%15[A-Z]@%d-%d", name, &x, &y) == 3 && nhold < 64) {
            for (unsigned k = 0; k < sizeof K / sizeof *K; k++) if (!strcmp(K[k].n, name)) { hold_a[nhold] = x; hold_b[nhold] = y; hold_k[nhold++] = K[k].k; }
            continue; }
        if (sscanf(argv[i], "D@%d:%d,%d,%d,%d", &fr, &x, &y, &x2, &y2) == 5) {   /* a stylus drag over two frames */
            EV[nev].frame = fr; EV[nev].key = KEY_TOUCH; EV[nev].tx = x; EV[nev].ty = y; nev++;
            EV[nev].frame = fr + 1; EV[nev].key = KEY_TOUCH; EV[nev].tx = x2; EV[nev].ty = y2; EV[nev].hold = 1; nev++; }
        else if (sscanf(argv[i], "T@%d:%d,%d", &fr, &x, &y) == 3) { EV[nev].frame = fr; EV[nev].key = KEY_TOUCH; EV[nev].tx = x; EV[nev].ty = y; nev++; }
        else if (sscanf(argv[i], "%15[A-Z]@%d", name, &fr) == 2)
            for (unsigned k = 0; k < sizeof K / sizeof *K; k++) if (!strcmp(K[k].n, name)) { EV[nev].frame = fr; EV[nev].key = K[k].k; nev++; }
    }
    int r = app_main();
    fclose(LOG);
    return r;
}
