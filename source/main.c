/* va11ds - VA-11 Hall-A for Nintendo 3DS (vertical slice): dialogue, recipe book, mixer and an
 * experimental bar shift, laid out like the PC game. Needs data produced by tools/pack.py from YOUR
 * copy of the game.
 *
 * Layout: top screen = scene window + dialogue box; bottom screen = the control panel (cans, shaker,
 * slot / reset / go buttons, ice + aging) at 1:1 pixels, or the recipe-book pages. */
#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "script.h"
#include "mixer.h"
#include "story.h"
#include "bar.h"
#include "anna.h"
#include "sunday.h"
#include "endings.h"
#include <sys/stat.h>
#include "audio.h"
#include "save.h"
#include "playlist.h"
#include "shop.h"
#include "apps.h"
#include "shmup.h"
#include "textlog.h"
#include "trophy.h"
#include "book.h"
#include "extras.h"
#include <time.h>

#define SCALE 1.0f                  /* scene art scale: must match tools/pack.py --scale */
#define WIN_X 18                    /* scene window in the game's 640x360 space */
#define WIN_Y 27
#define WIN_W 330
#define WIN_H 241
#define CHAR_BASE_Y 268             /* portraits stand on the bottom edge of the window */
#define TOP_Y 2                     /* where the window sits on the 400x240 top screen */
#define DLG_Y 172                   /* dialogue box (400 wide) */
#define PX(x) ((float)((x) - 330))  /* game panel coordinates -> bottom screen (panel origin 353,90 -> 23,58, header above) */
#define PY(y) ((float)((y) - 32))
#define SHAKE_BLEND_FRAMES 300      /* the game arms alarm[1] = 150 steps (30 fps) = 5 s; blending needs the shaker to outlast it */

#define MAX_SPR 1800
#define MAX_SHEETS 48
#define MAX_CHR 64
#define MAX_FACE 160
#define MAX_STAGE 4

typedef struct { char name[NAME_LEN]; int frame, slot, idx, ox, oy, w, h; } Spr;
typedef struct { int first, count; } SprRef;                    /* first = -1: nothing to draw */
typedef struct { char name[16]; C2D_SpriteSheet h; } Sheet;
typedef struct { char obj[NAME_LEN], prefix[16], body[NAME_LEN], lips[NAME_LEN], eyes[NAME_LEN]; int lx, ly, ex, ey; } Chr;
typedef struct { char obj[NAME_LEN], name[24], body[NAME_LEN], overlay[NAME_LEN], lips[NAME_LEN], eyes[NAME_LEN]; } Face;
typedef struct { int chr, x; char face[24]; SprRef body, overlay, lips, eyes, ears; int shake, leave, extra, fade, gone; float px; unsigned since; } StageChar;      /* trembles; frames since the helmet started to open; when the face changed */
typedef struct { char name[24]; int x, y; } UiPos;
typedef struct { char var[16]; int x, y, dx, dy, cols; } UiGrid;

static Spr sprs[MAX_SPR]; static int nspr;
static Sheet sheets[MAX_SHEETS]; static int nsheets;
static Chr chrs[MAX_CHR]; static int nchr;
static Face faces[MAX_FACE]; static int nfaces;
static StageChar stage[MAX_STAGE]; static int nstage;
static UiPos uipos[32]; static int nuipos;
static UiGrid uigrid[8]; static int nugrid;
static MixRule rules[96]; static int nrules;
/* two shaker slots; `mx`, `mx_result` and `mx_done` always mean the active slot, so the rest of the code is slot-agnostic */
static MixState mxs[2]; static int mx_slot;
static const MixRule *mx_res[2]; static int mx_fin[2];
#define mx (mxs[mx_slot])
#define mx_result (mx_res[mx_slot])
#define mx_done (mx_fin[mx_slot])
static int slots_avail = 1;                         /* how many slots the current screen lets you use (2 in two-order scenes) */
static int shaking; static unsigned shake_t;
static StoryTable story;
static char *order_txt[512];
static char talker[16];

/* jukebox: every music track of the game, from romfs:/audio.tsv */
typedef struct { char name[40]; char title[48]; int secs; int listed; } Track;   /* listed = the game's jukebox shows it */
static Track tracks[96]; static int ntracks;
static const char *track_names[96];
static int audio_on;

/* title screen + intro (art is drawn at 0.625 so that 640x360 fills the 400x240 top screen) */
#define TSCALE 0.625f
#define TY 7                                   /* (240 - 225) / 2 */
#define MODE_TITLE 5
#define MODE_INTRO 6
#define MODE_SAVE 7
#define MODE_HUB 8
#define MODE_SHOP 9
#define MODE_RESULTS 10
#define MODE_NEWS 11
#define MODE_BREAK 12
#define MODE_ANNA 13
#define MODE_BOOT 14                    /* the two logos at launch */
#define MODE_SETTINGS 15
#define SET_Y(i) (34 + (i) * 52)                                /* the rows of the settings screen */
#define MODE_SUNDAY 16                  /* days 6 and 13 outside the bar */
#define MODE_CHAPTER 17                 /* the cards of chapters 2 and 3 */
#define MODE_CREDITS 18                 /* after day 19 */
#define MODE_ENDING 19                  /* the endings that were earned, one after the other */
#define MODE_GAMEOVER 20
#define MODE_MUSIC 25                   /* the phone: the music player */
#define MODE_FEED 21                    /* the phone: danger/u/ or Kira Miki's blog */
#define MODE_CAMO 22                    /* the phone: Nanocamo, wallpapers and table covers */
#define MODE_TROPHIES 24                /* the list of trophies, from the title */
#define MODE_SHMUP 23                   /* Model Warrior Julianne on the CRT console */
static Bar bar;                 /* the shift; its story flags also pick the news articles */
#define SAVE_DIR "sdmc:/3ds/va11ds/save"
static SprRef r_introcity, r_city, r_jill, r_jillng, r_logo, r_konbini, r_tv, r_barintro;
static SprRef r_sintro, r_spage, r_lpage, r_shover, r_lhover, r_sslot, r_ret, r_homebtn;   /* Life Backup phone (0.8 scale) */
static char str_clicktostart[80] = "Click to start";
static char str_titlenew[80] = "New Game", str_titleload[80] = "Load", str_titlesettings[80] = "Settings", str_titleexit[80] = "Quit";
static char str_copyright[120] = "";
static char str_savedone[160] = "Your game is saved.";
static char str_ngsave[160] = "Here you can now save HEART data!", str_nginfo[400] = "Start over from day one while keeping your items and money.", str_ngthanks[100] = "Thank you for playing!";
static SaveInfo sv_info[SAVE_SLOTS];
static void shmup_refs(void);
static int hub_day = 1, phone_state;                 /* the apartment hub: Jill's wallet, the day, lock (0) / home (1) screen */
static char dates[24][32]; static char str_welcome[80] = "Welcome, Jill!", str_funds[48] = "Funds: $", hub_msg[192];
static char home_txt[25][500];                 /* the apartment's Jill / Fore exchanges */
static SprRef r_layer[SHOP_LAYERS], r_shopbg, r_shoparrow;
static SprRef r_hroom, r_hdlg, r_wallp, r_lock, r_clock, r_addbig, r_addsm, r_aeicon, r_aealert, r_musicic, r_saveic;
static SprRef r_duicon, r_dualert, r_mkicon, r_mkalert, r_ncicon, r_hoodie, r_blink, r_cat, r_clothes, r_cover, r_shadows, r_dark, r_shopsign;
static u32 name_cols[64]; static unsigned char name_col_ok[64];     /* the game's text colors by id (speaker names) */
static char *intro_txt[16];                    /* preintro1..10 */
typedef struct { int art, text; } IntroPage;   /* art: 0 the city, 1 konbini, 2 bar, 3 none */
static const IntroPage intro_pages[] = { {0, 1}, {0, 2}, {0, 3}, {1, 4}, {1, 5}, {1, 6}, {2, 7}, {2, 8}, {2, 9}, {3, 10} };   /* 0 = the city */
static void music_refs(void);
static unsigned tick;

/* sprite refs resolved once */
static SprRef r_boot[2];
/* the recipe book */
#define BK_TEXT_DY 1
static SprRef r_bkwin, r_bkhome, r_bkalma, r_bkarrow;
static char str_bksearch[3][80] = { "Search by: Name", "Search by: Flavor", "Search by: Type" }, str_bknote[240] = "";
static char str_bkbottle[4][2][90];         /* per bottle: its name, and what is written under it */
static SprRef r_mixhead, r_mixlogo, r_marco;
static SprRef r_bg, r_dlg, r_panel, r_book, r_shaker, r_cellN, r_cellB, r_age, r_ice, r_addendum;
static SprRef r_slot, r_slotout, r_slotdone, r_reset, r_mixno, r_mixyes;
static SprRef r_can[5], r_canoff[5], r_on[5], r_big[5];

static void mix_reset_all(void);
static const char *CAN[5] = { "adelhyde", "bronson", "delta", "flanergide", "karmotrine" };
static const char *ON[5] = { "a_on", "b_on", "c_on", "d_on", "e_on" };
static const char *BIG[5] = { "abig_on", "bbig_on", "cbig_on", "dbig_on", "ebig_on" };
static const char *GRID[5] = { "mod_aa", "mod_ba", "mod_ca", "mod_da", "mod_ea" };
static const char *CANPOS[5] = { "adl", "bex", "dlt", "fln", "krm" };
static const char *BTNPOS[5] = { "a_button", "b_button", "c_button", "d_button", "e_button" };

static const char *SCRIPTS[] = {
    "script1", "script2", "script3", "script4", "script5", "script6", "script7", "script8", "script9", "script10",
    "script11", "script12", "script13", "script14", "script15", "script16", "script17", "script18", "script19",
    "anna_script", "epilogues", "gameover", "tutorial" };
#define NSCRIPTS ((int)(sizeof SCRIPTS / sizeof *SCRIPTS))

/* ------------------------------------------------------------------ languages */
/* 0 is English; 1 is the translation kept in romfs:/ru, if the converter was given one. */
static int lang, have_ru;
static const char *lfile(const char *name) {                   /* a text file in the language that is on */
    static char p[64]; snprintf(p, sizeof p, "romfs:/%s%s", lang ? "ru/" : "", name); return p;
}
#define SCR_DIR (lang ? "rus" : "eng")
static void unescape(char *t) {
    char *o = t;
    for (; *t; t++) { if (t[0] == '\\' && t[1] == 'n') { *o++ = '\n'; t++; } else *o++ = *t; }
    *o = 0;
}
static struct { char *en, *to; } words[400]; static int nwords;
static void load_words(void) {
    for (int i = 0; i < nwords; i++) free(words[i].en);       /* both halves are one piece of memory */
    nwords = 0;
    FILE *f = lang ? fopen(lfile("words.txt"), "r") : NULL;
    if (!f) return;
    char line[800];
    while (nwords < 400 && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *d = strdup(line), *tab = d ? strchr(d, '\t') : NULL;
        if (!tab) { free(d); continue; }
        *tab = 0; unescape(d); unescape(tab + 1);
        words[nwords].en = d; words[nwords++].to = tab + 1;
    }
    fclose(f);
}
/* the app's own words, looked up by their English form; English itself comes back unchanged */
static const char *T(const char *en) __attribute__((format_arg(1)));
static const char *T(const char *en) {
    for (int i = 0; i < nwords; i++) if (!strcmp(words[i].en, en)) return words[i].to;
#ifdef VA11_WORD_MISSING
    if (lang && en[0]) VA11_WORD_MISSING(en);
#endif
    return en;
}

/* ------------------------------------------------------------------ data loading */
static int sheet_slot(const char *name) {
    for (int i = 0; i < nsheets; i++) if (!strcmp(sheets[i].name, name)) return i;
    if (nsheets == MAX_SHEETS) return MAX_SHEETS - 1;
    snprintf(sheets[nsheets].name, sizeof sheets[0].name, "%s", name);
    sheets[nsheets].h = NULL;
    return nsheets++;
}
#ifdef __3DS__
#include <malloc.h>
/* Ordinary memory: libctru would take 24 MB, the game uses a few. All the rest is for pictures and sounds, which need it. */
u32 __ctru_heap_size = 12 * 1024 * 1024;
#endif
/* what was loaded and how much picture memory is left, for an emulator's log */
static void sheet_note(const char *name, int ok) {
#ifdef __3DS__
    char t[128]; struct mallinfo mi = mallinfo(); snprintf(t, sizeof t, "va11ds: sheet %s %s, %lu KB left, ordinary memory %lu KB", name, ok ? "loaded" : "NOT LOADED", (unsigned long)(linearSpaceFree() / 1024), (unsigned long)mi.arena / 1024);
    svcOutputDebugString(t, (s32)strlen(t));
#else
    (void)name; (void)ok;
#endif
}
static void sheets_load(const char *prefix) {
    for (int i = 0; i < nsheets; i++)
        if (!sheets[i].h && !strncmp(sheets[i].name, prefix, strlen(prefix))) {
            char p[64]; snprintf(p, sizeof p, "romfs:/gfx/%s.t3x", sheets[i].name);
            sheets[i].h = C2D_SpriteSheetLoad(p);
            sheet_note(sheets[i].name, sheets[i].h != NULL);
        }
}
static void sheets_free(const char *prefix);
/* The bar's art and the title's do not fit in the 3DS's picture memory together: the title drops it, BAR_ENTER brings it back. */
#define TITLE_ART() do { sheets_free("scene"); sheets_load("title"); } while (0)
static void sheets_free(const char *prefix) {
    for (int i = 0; i < nsheets; i++)
        if (sheets[i].h && !strncmp(sheets[i].name, prefix, strlen(prefix))) { C2D_SpriteSheetFree(sheets[i].h); sheets[i].h = NULL; }
    if (!strcmp(prefix, "scene")) { sheets_free("pic"); sheets_free("hack"); sheets_free("chat"); }      /* the pictures over a scene go with it */
}

static SprRef spr_ref(const char *name) {
    SprRef r = { -1, 0 };
    if (!strcmp(name, "-") || !strcmp(name, "none")) return r;
    for (int i = 0; i < nspr; i++)
        if (!strcmp(sprs[i].name, name)) {
            r.first = i;
            while (i + r.count < nspr && !strcmp(sprs[i + r.count].name, name)) r.count++;
            break;
        }
    return r;
}
static int find_chr_obj(const char *obj) {
    for (int i = 0; i < nchr; i++) if (!strcmp(chrs[i].obj, obj)) return i;
    return -1;
}
static const UiPos *upos(const char *name) {
    static const UiPos zero = { "", 0, 0 };
    for (int i = 0; i < nuipos; i++) if (!strcmp(uipos[i].name, name)) return &uipos[i];
    return &zero;
}
static const UiGrid *ugrid(const char *var) {
    static const UiGrid zero = { "", 0, 0, 1, 1, 5 };
    for (int i = 0; i < nugrid; i++) if (!strcmp(uigrid[i].var, var)) return &uigrid[i];
    return &zero;
}

static int load_index(void) {
    FILE *f = fopen(lfile("index.txt"), "r");
    if (!f) return -1;
    char line[320];
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "spr ", 4) && nspr < MAX_SPR) {
            Spr *s = &sprs[nspr]; char sheet[16];
            if (sscanf(line + 4, "%39s %d %15s %d %d %d %d %d", s->name, &s->frame, sheet, &s->idx, &s->ox, &s->oy, &s->w, &s->h) == 8) {
                s->slot = sheet_slot(sheet); nspr++;
            }
        } else if (!strncmp(line, "chr ", 4) && nchr < MAX_CHR) {
            Chr *c = &chrs[nchr];
            if (sscanf(line + 4, "%39s %15s %39s %39s %d %d %39s %d %d", c->obj, c->prefix, c->body, c->lips, &c->lx, &c->ly, c->eyes, &c->ex, &c->ey) == 9) nchr++;
        } else if (!strncmp(line, "face ", 5) && nfaces < MAX_FACE) {
            Face *fc = &faces[nfaces];
            if (sscanf(line + 5, "%39s %23s %39s %39s %39s %39s", fc->obj, fc->name, fc->body, fc->overlay, fc->lips, fc->eyes) == 6) nfaces++;
        }
    }
    fclose(f);
    return 0;
}

static void load_ui(void) {
    FILE *f = fopen("romfs:/ui.txt", "r");
    if (!f) return;
    char line[160];
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "pos ", 4) && nuipos < 32) {
            UiPos *p = &uipos[nuipos];
            if (sscanf(line + 4, "%23s %d %d", p->name, &p->x, &p->y) == 3) nuipos++;
        } else if (!strncmp(line, "grid ", 5) && nugrid < 8) {
            UiGrid *g = &uigrid[nugrid];
            if (sscanf(line + 5, "%15s %d %d %d %d %d", g->var, &g->x, &g->y, &g->dx, &g->dy, &g->cols) == 6) nugrid++;
        }
    }
    fclose(f);
}

static Shop shop; static int shop_ok, shop_page, shop_sel; static unsigned owned; static char shop_msg[300];
static int career;                                        /* lifetime earnings: "Total earnings" on the results screen */
static int funds;
static Camo camo;                                         /* the wallpaper and the table cover of the room */
static unsigned app_news;                                 /* phone apps with a "!" on them */
static unsigned bills;                                        /* 1 subscription, 2 electricity, 4 rent: paid */

/* what Jill reads when she gets home (romfs/popups.txt, from the game's room_popup_msg) */
static int popup_open;
static char popup_bill[600], popup_mind[600];
static SprRef r_fan, r_proeye, r_pulsec[6], r_word[2], r_shmix, r_shover_in, r_canhov[5], r_mixnoh, r_mixyesh, r_sloth, r_slotdoneh, r_slotoff, r_slotoffh, r_reseth, r_bump[2];
static SprRef r_panelalt, r_headalt, r_minicg[3], r_annaid, r_hacktop, r_hackbot, r_crutch, r_pulse, r_aglitch, r_asmall;
static SprRef r_break, r_annaroom, r_tvch[TV_PICS], r_egg, r_more, r_chat[7], r_scam, r_daki, r_tipsy;
static const char *const MOOD[7] = { "yeah", "pachi", "w", "no", "boo", "aw", "aaa" };
static Tv tv;
static char str_ngpop[4][300];                                 /* the word of welcome before a new game */

/* porndl / lightdl / housedl: the bill was paid; anything else: bought in the shop */
/* New Game Plus is on: a story flag, as in the game, so saves carry it and a new game clears it */
static int ng_plus(void) { const char *v = ctx_get(&bar.ctx, "ngplus_flag"); return v && !strcmp(v, "1"); }
static int truth_known;                  /* Anna's chapter was finished once: her song can be played */
static int game_done;                    /* the credits were reached once: kept with the settings, changes the title picture */
static int have_flag(const char *f) { return !strcmp(f, "porndl") ? !!(bills & 1) : !strcmp(f, "lightdl") ? !!(bills & 2) : !strcmp(f, "housedl") ? !!(bills & 4) : shop_owns(&shop, owned, f); }
static int ctx_on(const char *k) { const char *v = ctx_get(&bar.ctx, k); return v && !strcmp(v, "1"); }
static int dev_tools;                       /* the tool screens opened with SELECT on the title */

static void popup_load(int day) {
    popup_open = 0; popup_bill[0] = popup_mind[0] = 0;
    FILE *f = fopen(lfile("popups.txt"), "r");
    if (!f) return;
    char line[1500];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *p = line, *col[4] = { "", "", "", "" };
        for (int i = 0; i < 4 && p; i++) { col[i] = p; p = strchr(p, '\t'); if (p) *p++ = 0; }
        if (atoi(col[0]) != day) continue;
        int ok = 1;
        char conds[160]; snprintf(conds, sizeof conds, "%s", col[1]);
        for (char *t = strtok(conds, ","); t; t = strtok(NULL, ",")) {
            char *op = strstr(t, "=="), *ne = strstr(t, "!=");
            char *cut = op ? op : ne;
            if (!cut) continue;
            *cut = 0;
            int have = have_flag(t);
            if ((have == atoi(cut + 2)) != (op != NULL)) { ok = 0; break; }
        }
        if (!ok) continue;
        snprintf(popup_bill, sizeof popup_bill, "%s", col[2]); snprintf(popup_mind, sizeof popup_mind, "%s", col[3]);
        for (char *h = popup_mind; *h; h++) if (*h == '#') *h = '\n';               /* the game's line break */
        popup_open = popup_bill[0] || popup_mind[0];
        break;
    }
    fclose(f);
}

/* coming home: the day's bill is taken if there is enough money, then the reminders are shown */
static void come_home(int day) {
    static const struct { int day, price; unsigned bit; } BILL[3] = { { 4, 800, 1 }, { 12, 8000, 2 }, { 18, 10000, 4 } };
    for (int i = 0; i < 3; i++)
        if (day == BILL[i].day && !(bills & BILL[i].bit) && funds >= BILL[i].price) { funds -= BILL[i].price; bills |= BILL[i].bit; }
    popup_load(day);
}
/* ---- jukebox playlist editor */
#define PL_FILE "sdmc:/3ds/va11ds/playlist.txt"
static Playlist plist; static int jb_n, jb_idx[96], jb_page, jb_sel;
static char play_names[PL_SLOTS][PL_NAME]; static const char *play_ptrs[PL_SLOTS];

static int track_index(const char *name) { for (int i = 0; i < ntracks; i++) if (!strcmp(tracks[i].name, name)) return i; return -1; }
static const char *track_title(const char *name) { int i = track_index(name); return i >= 0 ? tracks[i].title : name; }
/* bought, or given: Streaming-chan puts hers in the player herself */
static int song_ok(const char *name) {
    if (!shop_ok || shop_song_unlocked(&shop, owned, name)) return 1;
    if (!strcmp(name, "go_go_streaming_chan")) { const char *v = ctx_get(&bar.ctx, "streamingsong"); return v && !strcmp(v, "1"); }
    return !strcmp(name, "truth") && truth_known;
}
static void jb_build(void) {
    jb_n = 0;
    for (int i = 0; i < ntracks; i++) if (tracks[i].listed) jb_idx[jb_n++] = i;
    if (jb_n == 0) for (int i = 0; i < ntracks; i++) jb_idx[jb_n++] = i;                   /* data without game titles: list everything */
}
static void jb_load(void) {
    jb_build();
    if (pl_load(&plist, PL_FILE) != 0) {
        pl_init(&plist);
        pl_add(&plist, track_index("welcome_to_valhalla") >= 0 ? "welcome_to_valhalla" : (jb_n ? tracks[jb_idx[0]].name : "x"));
    }
    for (int i = 0; i < PL_SLOTS; i++) if (plist.slot[i][0] && track_index(plist.slot[i]) < 0) plist.slot[i][0] = 0;   /* songs this install does not have */
    plist.sel = -1;
}
static void jb_play(void) {                                      /* "Ready!": play the slots in order, then again */
    if (!audio_on) return;
    AudioCore *ac = audio_core();
    ac_stop(ac);                                                  /* idle before the list changes under the audio thread */
    int n = pl_names(&plist, play_names, PL_SLOTS), m = 0;
    for (int i = 0; i < n; i++) if (song_ok(play_names[i])) play_ptrs[m++] = play_names[i];   /* skip songs not bought */
    n = m;
    ac_set_list(ac, play_ptrs, n);
    if (n > 0) ac_play_index(ac, 0);
}
/* background music for the screens outside the bar, as named in the game's code */
#ifndef VA11_BGM_TRACE
#define VA11_BGM_TRACE(name) ((void)0)
#endif
static const char *bgm_now;
static void bgm_play(const char *name, int loop) {
    if (!audio_on || bgm_now == name || (bgm_now && name && !strcmp(bgm_now, name))) return;
    AudioCore *ac = audio_core();
    ac_stop(ac);
    bgm_now = name;
    VA11_BGM_TRACE(name);
    if (name) ac_play_name(ac, name, loop);
}
static void bgm(const char *name) { bgm_play(name, 1); }
static void bgm_home(void) {                                       /* the song at home has an opening that is played once */
    if (!audio_on || (bgm_now && !strcmp(bgm_now, "safe_haven_loop"))) return;
    bgm_now = "safe_haven_loop";
    VA11_BGM_TRACE(bgm_now);
    ac_play_then(audio_core(), "safe_haven_intro", bgm_now);
}
/* the bar before the jukebox was set for this half of the shift has its own song (the game's mixershow object) */
static int juke_on;
static void bar_music(int day) {
    if (!juke_on) bgm(day == 1 ? "every_day_is_night" : "last_call");
    else if (bgm_now) { bgm(NULL); jb_play(); }
}
/* for a loaded shift: a scene up to the first one that opens the jukebox, or one that opens it, comes before the music was picked */
static int juke_was_set(const Script *s, int a, int e) {
    for (int i = a; i < e && i < s->count; i++) if (s->lines[i].juke) return 0;
    for (int i = 0; i < s->count; i++) if (s->lines[i].juke) return i < a;
    return 1;
}
/* the last day never opens the jukebox: what plays depends on how far the script is (objects wdigfh_play, ending_playlist and credits_playlist) */
static void last_day_music(const Script *s, int li) {
    static const char *const SONGS[3] = { "reminescence", "the_answer_lies_within", "will_you_remember_me" };
    enum { D_BAR, D_SILENCE, D_GABY, D_GABY_END, D_SONGS, D_CREDITS };
    static int was, t, song;
    int now = D_BAR;
    for (int k = 0; k <= li && k < s->count; k++) {
        const DLine *l = &s->lines[k];
        for (int c = 0; c < l->ncue; c++) now = l->cue[c].kind == CUE_SILENCE ? D_SILENCE : l->cue[c].kind == CUE_WDIGFH ? D_GABY : l->cue[c].kind == CUE_ENDSONGS ? D_SONGS : now;
        if (now == D_GABY && l->has_step && l->next_step == 2) now = D_GABY_END;
        if (now == D_SONGS && l->has_step && l->next_step == 9) now = D_CREDITS;
    }
    if (now != was) { was = now; t = 0; song = 0; } else t++;
    if ((now == D_GABY_END || now == D_CREDITS) && t < 160 && bgm_now) return;       /* the old song ends 80 of the game's steps later */
    if (now == D_BAR) bgm("last_call");
    else if (now == D_SILENCE || now == D_GABY_END) bgm(NULL);
    else if (now == D_GABY) bgm("where_do_i_go_from_here");
    else if (now == D_CREDITS) bgm("believe_in_me_who_believes_in_you");
    else {                                                                          /* three songs in a row, the last one over and over */
        if (audio_on && song < 2 && bgm_now && !strcmp(bgm_now, SONGS[song]) && !audio_core()->cur) song++;
        bgm_play(SONGS[song], song == 2);
    }
}
static void jb_trim(const char *in, char *out, size_t n, size_t maxc) {                      /* shorten a title to fit its box */
    snprintf(out, n, "%s", in);
    if (strlen(out) > maxc) { out[maxc - 2] = '.'; out[maxc - 1] = '.'; out[maxc] = 0; }
}

static void load_home_lines(void) {
    FILE *f = fopen(lfile("home.txt"), "r");
    if (!f) return;
    char line[700];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *tab = strchr(line, '\t');
        int k = atoi(line);
        if (!tab || k < 1 || k > 24) continue;
        snprintf(home_txt[k], sizeof home_txt[k], "%s", tab + 1);
        for (char *c = home_txt[k]; *c; c++) if (*c == '|') *c = '\n';
    }
    fclose(f);
}

static void load_tracks(void) {
    FILE *f = fopen("romfs:/audio.tsv", "r");
    if (!f) return;
    char line[200];
    if (!fgets(line, sizeof line, f)) { fclose(f); return; }                    /* header */
    while (ntracks < 96 && fgets(line, sizeof line, f)) {
        char kind[8], name[40]; double secs;
        if (sscanf(line, "%7s %39s %lf", kind, name, &secs) != 3 || strcmp(kind, "music")) continue;
        Track *t = &tracks[ntracks];
        snprintf(t->name, sizeof t->name, "%s", name);
        line[strcspn(line, "\r\n")] = 0;
        char *title = line;                                                         /* 5th tab-separated field: the game's own title */
        for (int tabs = 0; tabs < 4 && title; tabs++) { title = strchr(title, '\t'); if (title) title++; }
        t->listed = title && title[0];
        if (title && title[0]) snprintf(t->title, sizeof t->title, "%s", title);
        else {
            snprintf(t->title, sizeof t->title, "%s", name);
            int up = 1;                                                            /* no game title: "a_city_that_never_sleeps" -> "A City That Never Sleeps" */
            for (char *c = t->title; *c; c++) { if (*c == '_') { *c = ' '; up = 1; } else { if (up && *c >= 'a' && *c <= 'z') *c -= 32; up = 0; } }
        }
        t->secs = (int)(secs + 0.5);
        track_names[ntracks] = t->name;
        ntracks++;
    }
    fclose(f);
}

static char str_tod[5][200] = { "", "Truth", "Dare", " picked ", ",\nwho chose " }, str_beer[3][64] = { "Beers so far: ", "Cans left: ", "Remaining beer: " };
static char str_end[5][260], str_enddate[6][64];       /* the talk after the credits; the date of each ending */
static void load_strings(void) {
    for (int i = 0; i < 16; i++) { free(intro_txt[i]); intro_txt[i] = NULL; }
    snprintf(str_savedone, sizeof str_savedone, "%s", T("Your game is saved."));
    FILE *f = fopen(lfile("strings.txt"), "r");
    if (!f) return;
    char line[1500];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *tab = strchr(line, '\t');
        if (!tab) continue;
        *tab = 0;
        char *val = tab + 1;
        for (char *c = val; *c; c++) if (c[0] == '\\' && c[1] == 'n') { c[0] = '\n'; memmove(c + 1, c + 2, strlen(c + 2) + 1); }
        if (!strcmp(line, "titlenew")) snprintf(str_titlenew, sizeof str_titlenew, "%s", val);
        else if (!strcmp(line, "titleload")) snprintf(str_titleload, sizeof str_titleload, "%s", val);
        else if (!strcmp(line, "clicktostart_str")) snprintf(str_clicktostart, sizeof str_clicktostart, "%s", val);
        else if (!strcmp(line, "titlesettings")) snprintf(str_titlesettings, sizeof str_titlesettings, "%s", val);
        else if (!strcmp(line, "titleexit")) snprintf(str_titleexit, sizeof str_titleexit, "%s", val);
        else if (!strcmp(line, "copyright")) snprintf(str_copyright, sizeof str_copyright, "%s", val);
        else if (!strcmp(line, "savedone")) snprintf(str_savedone, sizeof str_savedone, "%s", val);
        else if (!strcmp(line, "pinkpopend")) snprintf(str_ngsave, sizeof str_ngsave, "%s", val);
        else if (!strcmp(line, "whitepopend")) snprintf(str_nginfo, sizeof str_nginfo, "%s", val);
        else if (!strcmp(line, "bluepopend")) snprintf(str_ngthanks, sizeof str_ngthanks, "%s", val);
        else if (!strncmp(line, "book_", 5)) {                /* the recipe book */
            static const char *const B[4] = { "abs", "rum", "fed", "tea" }, *const Q[3] = { "searchbyname", "searchbyflavor", "searchbytype" };
            for (int i = 0; i < 4; i++) if (!strncmp(line + 5, B[i], 3) && (!line[8] || !strcmp(line + 8, "text"))) snprintf(str_bkbottle[i][line[8] ? 1 : 0], sizeof str_bkbottle[0][0], "%s", val);
            for (int i = 0; i < 3; i++) if (!strcmp(line + 5, Q[i])) snprintf(str_bksearch[i], sizeof str_bksearch[0], "%s", val);
            if (!strcmp(line + 5, "notebottle")) snprintf(str_bknote, sizeof str_bknote, "%s", val); }
        else if (!strncmp(line, "tod", 3)) { static const char *const K[5] = { "message", "truth", "dare", "picked", "chose" };
            for (int i = 0; i < 5; i++) if (!strcmp(line + 3, K[i])) snprintf(str_tod[i], sizeof str_tod[i], "%s", val); }
        else if (!strncmp(line, "beer", 4) && line[4] >= '1' && line[4] <= '3') snprintf(str_beer[line[4] - '1'], sizeof str_beer[0], "%s", val);
        else if (!strncmp(line, "endstring", 9) && line[9] >= '1' && line[9] <= '5') snprintf(str_end[line[9] - '1'], sizeof str_end[0], "%s", val);
        else if (!strncmp(line, "enddate2", 8) && line[8] >= '0' && line[8] <= '5') snprintf(str_enddate[line[8] - '0'], sizeof str_enddate[0], "%s", val);
        else if (!strcmp(line, "welcome")) snprintf(str_welcome, sizeof str_welcome, "%s", val);
        else if (!strcmp(line, "funds")) snprintf(str_funds, sizeof str_funds, "%s", val);
        else if (!strncmp(line, "date", 4) && atoi(line + 4) >= 1 && atoi(line + 4) <= 20) snprintf(dates[atoi(line + 4)], sizeof dates[0], "%s", val);
        else if (!strncmp(line, "ng", 2) && line[2] >= '1' && line[2] <= '4' && !line[3]) snprintf(str_ngpop[line[2] - '1'], sizeof str_ngpop[0], "%s", val);
        else if (!strncmp(line, "preintro", 8)) { int n = atoi(line + 8); if (n > 0 && n < 16 && !intro_txt[n]) intro_txt[n] = strdup(val); }
    }
    fclose(f);
}

static void load_colors(void) {
    FILE *f = fopen("romfs:/colors.txt", "r");
    if (!f) return;
    char line[100];
    while (fgets(line, sizeof line, f)) {
        int id, r, g, b;
        if (sscanf(line, "%d %d %d %d", &id, &r, &g, &b) == 4 && id >= 0 && id < 64) {
            if (r + g + b < 120) { r = g = b = 255; }                       /* black on black would vanish */
            name_cols[id] = C2D_Color32(r, g, b, 255); name_col_ok[id] = 1;
        }
    }
    fclose(f);
}

static char *mind_txt[40];                                    /* what goes through Jill's head when she is distracted */
static void load_orders(void) {
    for (int i = 0; i < 512; i++) { free(order_txt[i]); order_txt[i] = NULL; if (i < 40) { free(mind_txt[i]); mind_txt[i] = NULL; } }
    FILE *f = fopen(lfile("orders.tsv"), "r");
    if (!f) return;
    char line[1500];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *tab = strchr(line, '\t');
        int mind = !strncmp(line, "distract", 8);
        if (!tab || (!mind && strncmp(line, "odstr", 5))) continue;
        for (char *h = tab + 1; *h; h++) if (*h == '#') *h = '\n';               /* the game's line break */
        if (mind) { int k = atoi(line + 8); if (k > 0 && k < 40 && !mind_txt[k]) mind_txt[k] = strdup(tab + 1); continue; }
        int n = atoi(line + 5);
        if (n > 0 && n < 512 && !order_txt[n]) order_txt[n] = strdup(tab + 1);
    }
    fclose(f);
}
static const char *order_hint(const char *key) {
    if (!strncmp(key, "distract", 8)) { int k = atoi(key + 8); return (k > 0 && k < 40 && mind_txt[k]) ? mind_txt[k] : ""; }
    int n = strncmp(key, "odstr", 5) ? 0 : atoi(key + 5);
    return (n > 0 && n < 512 && order_txt[n]) ? order_txt[n] : "";
}

static void sunday_refs(void);
static SprRef r_end[7], r_over, r_roll, r_thanks;      /* endings by EndPic, game over, the credits */
static void resolve_refs(void) {
    { static const char *const E[7] = { "none", "alma_and_jill_spr", "curry_spr", "concert_spr", "hair_spr", "anna_doro_spr", "vacation_spr" };
      for (int i = 0; i < 7; i++) r_end[i] = spr_ref(E[i]); }
    r_over = spr_ref("game_over_spr"); r_roll = spr_ref("credits_roll"); r_thanks = spr_ref("credits_thanks");
    r_break = spr_ref("break_skin"); r_annaroom = spr_ref("anna_cg");
    r_panelalt = spr_ref("panelalt"); r_headalt = spr_ref("headalt"); r_annaid = spr_ref("annaid_spr"); r_hacktop = spr_ref("hacktop"); r_hackbot = spr_ref("hackbottom");
    r_minicg[0] = spr_ref("almashout_minicg_spr"); r_minicg[1] = spr_ref("annapants_minicg_spr"); r_minicg[2] = spr_ref("dorojust_minicg_spr");
    r_crutch = spr_ref("annacrutch_cg"); r_pulse = spr_ref("pulse_truth"); r_aglitch = spr_ref("annew_glitch"); r_asmall = spr_ref("annew_smallglitch");
    sunday_refs();
    shmup_refs();
    r_boot[0] = spr_ref("sukebanlogo"); r_boot[1] = spr_ref("yslogo");
    { static const char *const TV[TV_PICS] = { "tvoff_spr", "burrito_channel_spr", "wk_channel_spr", "dollar_channel_spr", "news_channel_spr", "yiik_channel_spr",
          "toku_channel_spr", "mwj_channel_spr", "hassy_channel_spr", "ramen_channel_spr", "wrestle_channel_spr", "no_signal_spr", "anna_channel" };
      for (int i = 0; i < TV_PICS; i++) r_tvch[i] = spr_ref(TV[i]); }
    for (int i = 0; i < 7; i++) { char n[16]; snprintf(n, sizeof n, "chat_%s", MOOD[i]); r_chat[i] = spr_ref(n); }
    r_egg = spr_ref("easter_egg_1"); r_more = spr_ref("spr_textbox_arrow"); r_scam = spr_ref("stream_cam"); r_daki = spr_ref("stream_daki"); r_tipsy = spr_ref("tipsy_gaby");
    r_bg = spr_ref("barground"); r_dlg = spr_ref("dialog_frame_spr"); r_panel = spr_ref("panelbg"); r_book = spr_ref("recipes");
    r_shaker = spr_ref("shaker_spr"); r_cellN = spr_ref("slot_n"); r_cellB = spr_ref("slot_b");
    r_bkwin = spr_ref("recipe_window"); r_bkhome = spr_ref("recipe_intro"); r_bkalma = spr_ref("recipe_intro_alma"); r_bkarrow = spr_ref("bookarrow");
    r_mixhead = spr_ref("mixhead"); r_mixlogo = spr_ref("mixlogo"); r_marco = spr_ref("marcodefault");
    r_age = spr_ref("agesprite"); r_ice = spr_ref("icesprite"); r_addendum = spr_ref("addendumbutt");
    r_slot = spr_ref("slotsprite"); r_slotout = spr_ref("slotout"); r_slotdone = spr_ref("slotdone"); r_reset = spr_ref("resetsprite");
    r_fan = spr_ref("fan_spr"); r_proeye = spr_ref("stella_proeye"); r_bump[0] = spr_ref("bumper1"); r_bump[1] = spr_ref("bumper2");
    { static const char *const PC[6] = { "shakerpulse_red", "shakerpulse_yellow", "shakerpulse_blue", "shakerpulse_green", "shakerpulse_cyan", "shakerpulse_white" };
      for (int i = 0; i < 6; i++) r_pulsec[i] = spr_ref(PC[i]); }
    r_word[0] = spr_ref("failtext"); r_word[1] = spr_ref("successtext"); r_shmix = spr_ref("shaker_nohit"); r_shover_in = spr_ref("shake_hover_spr");
    r_mixnoh = spr_ref("mixspriteno_hover"); r_mixyesh = spr_ref("mixspriteyes_hover"); r_sloth = spr_ref("slotsprite_hover"); r_slotdoneh = spr_ref("slotdone_hover");
    r_slotoff = spr_ref("slotoff"); r_slotoffh = spr_ref("slotoff_hover"); r_reseth = spr_ref("resetsprite_hover");
    r_mixno = spr_ref("mixspriteno"); r_mixyes = spr_ref("mixspriteyes");
    r_introcity = spr_ref("citybase_ch2_spr"); r_city = spr_ref("city_backdrop"); r_jill = spr_ref("jilltitle_spr"); r_jillng = spr_ref("jilltitle_ngplus_spr"); r_logo = spr_ref("intrologo2");
    r_sintro = spr_ref("saveintro_spr"); r_spage = spr_ref("savepage_spr"); r_lpage = spr_ref("loadpage_spr");
    r_shover = spr_ref("savehover_spr"); r_lhover = spr_ref("loadhover_spr"); r_sslot = spr_ref("saveslot_spr");
    r_ret = spr_ref("return_spr"); r_homebtn = spr_ref("home_spr");
    for (int i = 0; i < shop.nlayers; i++) r_layer[i] = spr_ref(shop.layer[i].sprite);
    r_shopbg = spr_ref("shopfront"); r_shoparrow = spr_ref("shoparrow");
    r_hroom = spr_ref("jillroom_default_spr"); r_hdlg = spr_ref("dialog_window_spr"); r_wallp = spr_ref("tablet_bg1_spr"); r_lock = spr_ref("candado_spr");
    r_clock = spr_ref("clockicon_spr"); r_addbig = spr_ref("addappicon_spr"); r_addsm = spr_ref("addappsmall_spr"); r_aeicon = spr_ref("augmentedeyeicon_spr");
    r_duicon = spr_ref("dangeruicon_spr"); r_dualert = spr_ref("dange_alert_spr"); r_mkicon = spr_ref("mikiicon_spr"); r_mkalert = spr_ref("miki_alert_spr"); r_ncicon = spr_ref("nanocamo_spr");
    r_hoodie = spr_ref("jill_hoodie_spr"); r_blink = spr_ref("jillblink_spr"); r_cat = spr_ref("catbreath_spr"); r_clothes = spr_ref("room_clothes_spr"); r_cover = spr_ref("room_kotatsu_spr");
    r_shadows = spr_ref("shadows_spr"); r_dark = spr_ref("blackout_overlay"); r_shopsign = spr_ref("shopbutton");
    r_aealert = spr_ref("ae_alert_spr"); r_musicic = spr_ref("musicicon_spr"); r_saveic = spr_ref("save_icon"); music_refs();
    r_konbini = spr_ref("konbini_base_spr"); r_tv = spr_ref("konbini_tv_spr"); r_barintro = spr_ref("barintro_spr");
    for (int i = 0; i < 5; i++) {
        char off[32]; snprintf(off, sizeof off, "%s_off", CAN[i]);
        r_can[i] = spr_ref(CAN[i]); r_canoff[i] = spr_ref(off); snprintf(off, sizeof off, "%s_hover", CAN[i]); r_canhov[i] = spr_ref(off); r_on[i] = spr_ref(ON[i]); r_big[i] = spr_ref(BIG[i]);
    }
}

/* ------------------------------------------------------------------ drawing helpers */
#ifndef VA11_MISSING_TRACE
#define VA11_MISSING_TRACE(sheet) ((void)0)
#endif
static void draw_ref_a(SprRef r, int frame, float x, float y, float z, float alpha) {   /* alpha < 1 draws the sprite faded */
    if (r.first < 0 || r.count <= 0) return;
    const Spr *s = &sprs[r.first + (frame % r.count)];
    if (s->slot < 0 || s->slot >= nsheets || !sheets[s->slot].h) { VA11_MISSING_TRACE(s->slot >= 0 && s->slot < nsheets ? sheets[s->slot].name : "?"); return; }
    C2D_Image img = C2D_SpriteSheetGetImage(sheets[s->slot].h, (size_t)s->idx);
    C2D_ImageTint tint;
    if (alpha < 1.0f) C2D_AlphaImageTint(&tint, alpha);
    C2D_DrawImageAt(img, x + s->ox, y + s->oy, z, alpha < 1.0f ? &tint : NULL, 1.0f, 1.0f);
}
static void draw_ref_s(SprRef r, int frame, float x, float y, float z, float alpha, float sx, float sy) {      /* faded and stretched about (x, y) */
    if (r.first < 0 || r.count <= 0 || alpha <= 0 || sx <= 0 || sy <= 0) return;
    const Spr *s = &sprs[r.first + (frame % r.count)];
    if (s->slot < 0 || s->slot >= nsheets || !sheets[s->slot].h) { VA11_MISSING_TRACE(s->slot >= 0 && s->slot < nsheets ? sheets[s->slot].name : "?"); return; }
    C2D_ImageTint tint;
    if (alpha < 1.0f) C2D_AlphaImageTint(&tint, alpha);
    C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheets[s->slot].h, (size_t)s->idx), x + s->ox * sx, y + s->oy * sy, z, alpha < 1.0f ? &tint : NULL, sx, sy);
}
static void draw_shape(SprRef r, int frame, float x, float y, float z, float alpha) {      /* only its black outline, filled */
    if (r.first < 0 || r.count <= 0) return;
    const Spr *s = &sprs[r.first + (frame % r.count)];
    if (s->slot < 0 || s->slot >= nsheets || !sheets[s->slot].h) { VA11_MISSING_TRACE(s->slot >= 0 && s->slot < nsheets ? sheets[s->slot].name : "?"); return; }
    C2D_ImageTint tint; C2D_PlainImageTint(&tint, C2D_Color32(0, 0, 0, (int)(alpha * 255)), 1.0f);
    C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheets[s->slot].h, (size_t)s->idx), x + s->ox, y + s->oy, z, &tint, 1.0f, 1.0f);
}
static void draw_ref(SprRef r, int frame, float x, float y, float z) { draw_ref_a(r, frame, x, y, z, 1.0f); }
static void draw_ref_rot(SprRef r, float x, float y, float z, float angle) {       /* turned about the middle of the picture */
    if (r.first < 0 || r.count <= 0) return;
    const Spr *s = &sprs[r.first];
    if (s->slot < 0 || s->slot >= nsheets || !sheets[s->slot].h) return;
    C2D_DrawImageAtRotated(C2D_SpriteSheetGetImage(sheets[s->slot].h, (size_t)s->idx), x + s->ox + s->w * 0.5f, y + s->oy + s->h * 0.5f, z, angle, NULL, 1.0f, 1.0f);
}
/* the finished drink, as the game's mixer shows it */
static const char *const DRINK_SPR[][2] = {
    {"abs","abs_spr"}, {"rum","rum_spr"}, {"tea","tea_spr"}, {"fed","fed_spr"}, {"fmoai","flaming_moai_spr"}, {"srush","sugar_sush_spr"},
    {"sstar","sparkle_star_spr"}, {"bfairy","blue_fairy_spr"}, {"fdream","fluffy_dream_spr"}, {"scloud","sunshine_cloud_spr"}, {"moblast","moonblast_spr"},
    {"gpunch","gut_punch_spr"}, {"pdriver","piledriver_spr"}, {"splex","suplex_spr"}, {"mablast","marsblast_spr"}, {"cspike","crevice_spike_spr"},
    {"beer","beer_spr"}, {"fwater","beer_spr"}, {"bjane","bleeding_jane_spr"}, {"btouch","badtouch_spr"}, {"btini","brandtini_spr"},
    {"cvelvet","cobalt_velvet_spr"}, {"fweaver","fringe_weaver_spr"}, {"meblast","mercuryblast_spr"}, {"gtemple","grizzly_temple_spr"},
    {"blight","bloom_light_spr"}, {"zstar","zen_star_spr"}, {"pman","piano_man_spr"}, {"pwman","piano_woman_spr"} };
static SprRef drink_ref(const MixRule *r) {
    for (unsigned i = 0; r && i < sizeof DRINK_SPR / sizeof *DRINK_SPR; i++)
        if (!strcmp(DRINK_SPR[i][0], r->id)) return spr_ref(DRINK_SPR[i][1]);
    return spr_ref("glitchbottle");                                             /* a failed drink */
}

static size_t utf8_prefix(const char *s, int n) {
    size_t i = 0;
    while (s[i] && n > 0) { i++; while (((unsigned char)s[i] & 0xC0) == 0x80) i++; n--; }
    return i;
}

/* the game's own pixel font (romfs:/font.txt + gfx/font0), drawn at whole-number scales */
#ifndef VA11_TEXT_TRACE
#define VA11_TEXT_TRACE(str, x, y, sz, color, wrap) ((void)0)
#endif
typedef struct { int code, idx, shift, off; } Glyph;
static Glyph glyphs[400]; static int nglyphs, font_h;
static C2D_SpriteSheet font_sheet;
static void load_font(void) {
    if (font_sheet) C2D_SpriteSheetFree(font_sheet);
    font_sheet = NULL; nglyphs = 0;
    FILE *f = fopen(lfile("font.txt"), "r");
    if (!f) return;
    if (fscanf(f, "%d", &font_h) == 1)
        while (nglyphs < 400 && fscanf(f, "%d %d %d %d", &glyphs[nglyphs].code, &glyphs[nglyphs].idx, &glyphs[nglyphs].shift, &glyphs[nglyphs].off) == 4) nglyphs++;
    fclose(f);
    font_sheet = C2D_SpriteSheetLoad(lang ? "romfs:/gfx/font0r.t3x" : "romfs:/gfx/font0.t3x");
    if (!font_sheet) nglyphs = 0;
}
static const Glyph *glyph_of(int code) {
    for (int i = 0; i < nglyphs; i++) if (glyphs[i].code == code) return &glyphs[i];
    return NULL;
}
/* one UTF-8 character; punctuation the font does not have is mapped to ASCII */
static int next_char(const char **p, const char **extra) {
    const unsigned char *s = (const unsigned char *)*p;
    int c = *s++, more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (more) c &= 0x3F >> more;
    while (more-- > 0 && (*s & 0xC0) == 0x80) c = (c << 6) | (*s++ & 0x3F);
    *p = (const char *)s;
    if (c == 0x201C || c == 0x201D) return '"';
    if (c == 0x2018 || c == 0x2019) return '\'';
    if (c == 0x2013 || c == 0x2014) return '-';
    if (c == 0xA9 && !glyph_of(c)) { *extra = "c)"; return '('; }
    if ((c == 0xAB || c == 0xBB) && !glyph_of(c)) return '"';
    if (c == 0x200A) return ' ';
    if (c == 0x2026) { *extra = ".."; return '.'; }
    return c;
}
static float word_width(const char *s, int sc) {
    float w = 0; const char *extra = NULL;
    while (*s && *s != ' ' && *s != '\n') {
        const Glyph *g = glyph_of(next_char(&s, &extra));
        if (!g) g = glyph_of('?');
        if (g) w += (float)(g->shift * sc * (extra ? 3 : 1));
        extra = NULL;
    }
    return w;
}
/* indent = where the first line starts, relative to x */
static float text_z = 0.9f;                                      /* how near the words are; higher only over a card */
static void draw_glyphs(const char *str, float x, float y, int sc, u32 color, float wrap, float indent) {
    C2D_ImageTint tint; C2D_PlainImageTint(&tint, color, 1.0f);
    float cx = indent, cy = y;
    const char *p = str;
    int word_start = 1;
    while (*p) {
        if (wrap > 0 && word_start && *p != ' ' && *p != '\n' && cx > 0 && cx + word_width(p, sc) > wrap) { cx = 0; cy += (float)(font_h * sc); }
        const char *extra = NULL;
        int c = next_char(&p, &extra);
        word_start = c == ' ' || c == '\n';
        if (c == '\n') { cx = 0; cy += (float)(font_h * sc); continue; }
        while (c) {
            const Glyph *g = glyph_of(c);
            if (!g) g = glyph_of('?');
            if (!g) break;
            if (g->idx >= 0) C2D_DrawImageAt(C2D_SpriteSheetGetImage(font_sheet, (size_t)g->idx), (float)(int)(x + cx) + (float)(g->off * sc), (float)(int)cy, text_z, &tint, (float)sc, (float)sc);
            cx += (float)(g->shift * sc);
            c = (extra && *extra) ? *extra++ : 0;
        }
    }
}
static float text_width(const char *s) {
    float w = 0;
    while (*s) { const char *extra = NULL; const Glyph *g = glyph_of(next_char(&s, &extra)); if (g) w += (float)g->shift; }
    return w;
}

static void draw_text(C2D_TextBuf buf, const char *str, float x, float y, float sz, u32 color, float wrap) {
    VA11_TEXT_TRACE(str, x, y, sz, color, wrap);
    if (nglyphs) { draw_glyphs(str, x, y, sz >= 0.6f ? 2 : 1, color, wrap, 0); return; }
    C2D_Text t;
    C2D_TextBufClear(buf);
    C2D_TextParse(&t, buf, str);
    C2D_TextOptimize(&t);
    if (wrap > 0) C2D_DrawText(&t, C2D_WithColor | C2D_WordWrap, x, y, text_z, sz, sz, color, wrap);
    else          C2D_DrawText(&t, C2D_WithColor, x, y, text_z, sz, sz, color);
}

/* one of the app's own words: x is where the English one starts, and a translation keeps the same middle */
static void draw_mid_word(C2D_TextBuf buf, const char *en, float x, float y, float sz, u32 color) {
    const char *t = T(en);
    draw_text(buf, t, t == en || !nglyphs ? x : (float)(int)(x + (text_width(en) - text_width(t)) / 2), y, sz, color, 0);
}
static void slot_title(const SaveInfo *i, char *out, size_t n) {      /* save_title in the language that is on */
    if (!lang) save_title(i, out, n);
    else if (!i->valid) snprintf(out, n, "%s", T("-- empty --"));
    else if (i->day < 0) snprintf(out, n, T("Prologue %d"), -1 - i->day);
    else if (i->day == 0 && i->phase == BAR_DONE) snprintf(out, n, "NG+");
    else snprintf(out, n, T("Day %d- %s"), i->day, T(i->phase == BAR_DONE ? "Break" : "Bar"));
}

/* ------------------------------------------------------------------ stage (portraits) */
static void stage_resolve(StageChar *sc) {
    const Chr *c = &chrs[sc->chr];
    const char *bo = "-", *ov = "-", *lp = "-", *ey = "-";
    for (int i = 0; i < nfaces; i++)
        if (!strcmp(faces[i].obj, c->obj) && !strcmp(faces[i].name, sc->face)) { bo = faces[i].body; ov = faces[i].overlay; lp = faces[i].lips; ey = faces[i].eyes; break; }
    sc->body = spr_ref(!strcmp(bo, "-") ? c->body : bo);
    if (!strcmp(c->prefix, "stel")) {                             /* Stella's ears follow her mood */
        const char *f = sc->face;
        sc->ears = spr_ref(!strcmp(f, "surprise") || !strcmp(f, "happy") ? "stella_ears_high" : !strcmp(f, "baka") || !strcmp(f, "sad") ? "stella_ears_low" : "stella_ears");
    } else sc->ears.first = -1;
    sc->overlay = spr_ref(ov);
    sc->lips = spr_ref(!strcmp(lp, "-") ? c->lips : lp);
    sc->eyes = spr_ref(!strcmp(ey, "-") ? c->eyes : ey);
}
/* What comes over a scene. The game counts in steps of 1/30 s; here 1 step = 2 frames. */
static int pic_hold;                                             /* frames in which the text and the buttons wait */
static int card, card_t, card_out;                               /* 1 Alma, 2 Anna, 3 Dorothy; first a black shape, then the picture */
static int idcard_t, id_out, hack_t, glitch_t, truth, truth_t, bar_alt;      /* Anna's ID card, Alma's hack, Anna's glitch, the end of her chapter, the panel's other look */
static int white_t, box_gone;                                    /* the slow white before the credits; the last line was clicked away */
static void pics_reset(void) { white_t = box_gone = pic_hold = card = card_t = card_out = idcard_t = id_out = hack_t = glitch_t = truth = truth_t = bar_alt = 0; }
/* what the viewers write flies across the picture, right to left */
static struct { float x, y, v; int mood, frame; } fly[140]; static int nfly;
static unsigned fly_rnd(unsigned n) { static unsigned r = 20160621u; r = r * 1103515245u + 12345u; return (r >> 16) % n; }
static void chat_add(const char *mood) {
    int m = 0;
    while (m < 7 && strcmp(MOOD[m], mood)) m++;
    if (m == 7 || r_chat[m].count < 3) return;
    for (int n = 20 + (int)fly_rnd(6); n > 0 && nfly < 140; n--) {
        fly[nfly].x = (430 - 18 + (float)fly_rnd(190)) * 400 / 330; fly[nfly].y = 4 + (float)fly_rnd(148);      /* the dialogue box covers the rest here */
        fly[nfly].v = (5 + fly_rnd(500) / 100.0f) * 400 / 330 / 2;
        fly[nfly].mood = m; fly[nfly++].frame = (int)fly_rnd((unsigned)r_chat[m].count);
    }
}
/* the panel's other look: Jill can tap the title plate, and Anna plays with it */
static int panel_alt(void) { const char *v = ctx_get(&bar.ctx, "framebar"); return (v && !strcmp(v, "1")) != bar_alt; }
static int book_pink(void) { const char *v = ctx_get(&bar.ctx, "wallpaperbar"); return v && !strcmp(v, "1"); }      /* the recipe book's other look, for those who beat the game on the CRT */
static void stage_extra(const char *prefix) { for (int i = 0; i < nstage; i++) if (!strcmp(chrs[stage[i].chr].prefix, prefix)) stage[i].extra = 1; }
static void stage_drop(int i) { memmove(&stage[i], &stage[i + 1], sizeof(StageChar) * (size_t)(nstage - i - 1)); nstage--; }
static void stage_show(const char *obj, int x) {
    if (!strcmp(obj, "dana_shake") || !strcmp(obj, "doro_shake")) {
        for (int i = 0; i < nstage; i++) if (!strncmp(chrs[stage[i].chr].prefix, obj, 4)) stage[i].shake = 1;
        return;
    }
    if (!strcmp(obj, "sprite_brien")) obj = "sprite_brian";      /* a typo in the game's script7 */
    int ci = find_chr_obj(obj);
    if (ci < 0) return;
    for (int i = 0; i < nstage; i++) if (stage[i].chr == ci) { stage[i].x = x; stage[i].gone = 0; return; }      /* walks over there */
    if (nstage == MAX_STAGE) { int k = 0; for (int i = 0; i < nstage; i++) if (stage[i].gone) { k = i; break; } stage_drop(k); }      /* one who is on the way out first */
    StageChar *sc = &stage[nstage++];
    memset(sc, 0, sizeof *sc);
    sc->chr = ci; sc->x = x; sc->px = (float)x; sc->since = tick;
    stage_resolve(sc);
}
static void stage_hide(const char *prefix) {
    for (int i = 0; i < nstage; i++)
        if (!strcmp(chrs[stage[i].chr].obj, "sprite_seimask")) { if (!strcmp(prefix, "sei") && !stage[i].leave) { stage[i].leave = 1; pic_hold = 80; } }      /* the helmet opens first */
        else if (!strncmp(chrs[stage[i].chr].prefix, prefix, strlen(prefix))) stage[i].gone = 1;
}
/* Guests come as a black shape that takes on its colours, and go the same way back; one who is sent elsewhere glides there, 5 pixels a step. */
#define FADE_FULL 64
static void stage_tick(void) {
    for (int i = 0; i < nstage; i++) {
        StageChar *g = &stage[i];
        if (g->leave && ++g->leave > 56) { stage_drop(i--); continue; }
        if (g->gone) { if (--g->fade <= 0) { stage_drop(i--); continue; } }
        else if (g->fade < FADE_FULL) g->fade++;
        float d = (float)g->x - g->px; g->px = d > 2.5f ? g->px + 2.5f : d < -2.5f ? g->px - 2.5f : (float)g->x;
    }
}
static void stage_face(const char *prefix, const char *face) {
    for (int i = 0; i < nstage; i++)
        if (!strncmp(chrs[stage[i].chr].prefix, prefix, strlen(prefix))) { 
            const char *p = chrs[stage[i].chr].prefix;
            snprintf(stage[i].face, sizeof stage[i].face, "%s", face); stage[i].since = tick; stage_resolve(&stage[i]);
            if ((!strcmp(p, "dana") && strcmp(face, "intensify")) || (!strcmp(p, "doro") && !strcmp(face, "think"))) stage[i].shake = 0;
        }
}
static void stage_hide_all(void) { for (int i = 0; i < nstage; i++) { if (strcmp(chrs[stage[i].chr].obj, "sprite_seimask")) stage[i].gone = 1; else stage_drop(i--); } }
static void face_cue(const char *s) { char p[32]; snprintf(p, sizeof p, "%s", s); char *f = strchr(p, ','); if (f) { *f = 0; stage_face(p, f + 1); } }
/* who was there when each of the last lines came up: B goes back to a line, and those who have left since are back too */
#define WHO_MAX 128
static struct { const DLine *l; int n; StageChar who[MAX_STAGE]; } who_log[WHO_MAX]; static int who_at;
static Cue who_cue[MAX_CUES]; static int who_ncue;               /* the old line on the screen: what happens at its end is still to come */
static void stage_back(const DLine *l) {
    for (int k = 1; k <= WHO_MAX; k++) {
        int i = (who_at - k + WHO_MAX) % WHO_MAX;
        if (who_log[i].l != l) continue;
        nstage = who_log[i].n; memcpy(stage, who_log[i].who, sizeof stage); memcpy(who_cue, l->cue, sizeof who_cue); who_ncue = l->ncue;
        for (int g = 0; g < nstage; g++) { if (stage[g].gone) { stage_drop(g--); continue; } stage[g].fade = FADE_FULL; stage[g].px = (float)stage[g].x; }
        return;
    }
}
static void apply_line(const DLine *l) {
    for (int i = 0; i < who_ncue; i++) {
        const Cue *c = &who_cue[i];
        if (c->kind == CUE_LEAVE) stage_hide(c->name); else if (c->kind == CUE_ALL_LEAVE) stage_hide_all(); else if (c->kind == CUE_FACE) face_cue(c->name);
        else if (c->kind == CUE_CARD && strcmp(c->name, "anna")) stage_hide(c->name);
    }
    who_ncue = 0;
    if (l->hide_all) stage_hide_all();
    for (int i = 0; i < l->nhide; i++) stage_hide(l->hide[i]);
    for (int i = 0; i < l->nshow; i++) stage_show(l->show[i].obj, l->show[i].x);
    for (int i = 0; i < l->nface; i++) stage_face(l->face[i].prefix, l->face[i].face);
    snprintf(talker, sizeof talker, "%s", l->talker);
    bar_order(&bar, l->order);
    who_log[who_at].l = l; who_log[who_at].n = nstage; memcpy(who_log[who_at].who, stage, sizeof stage); who_at = (who_at + 1) % WHO_MAX;
}

/* Streaming-chan brings her own song: it plays once over the music, which goes on when it ends or she leaves */
static void stream_music(void) {
    static int was;
    int on = 0;
    for (int i = 0; i < nstage; i++) on |= !strcmp(chrs[stage[i].chr].obj, "sprite_stream");
    if (audio_on && on && !was) { VA11_BGM_TRACE("(over it) go_go_streaming_chan"); ac_interrupt(audio_core(), "go_go_streaming_chan"); }
    if (audio_on && !on && was) ac_resume(audio_core());
    was = on;
}
/* the sounds written into the lines */
#ifndef VA11_SHAKE_TRACE
#define VA11_SHAKE_TRACE() ((void)0)
#endif
static int shake_left, anna_music;                               /* frames the picture still shakes; Anna's chapter: 1 = her song plays */
static void settings_save(void);
static const char *const CUE_SFX[] = { "carcrash", "shot", "shot_alt", "plomamentazon", "door" };
static void cue_fire(const Cue *c) {
    switch (c->kind) {
        case CUE_CRASH: audio_sfx("carcrash"); shake_left = 40; VA11_SHAKE_TRACE(); break;       /* the picture shakes too */
        case CUE_SHAKE: shake_left = 40; VA11_SHAKE_TRACE(); break;
        case CUE_BOOM: audio_sfx((tick * 2654435761u) >> 31 ? "shot" : "shot_alt"); break;
        case CUE_BANG: audio_sfx("plomamentazon"); break;
        case CUE_DOOR: audio_sfx("door"); break;
        case CUE_SOUND: audio_sfx(c->name); break;
        case CUE_CG_OFF: anna_music = 1; card_out = 1; break;                      /* the opening picture goes and the song starts */
        case CUE_STOPMUSIC: anna_music = 0; break;
        case CUE_CARD: card = c->name[1] == 'l' ? 1 : c->name[0] == 'a' ? 2 : 3; card_t = card_out = 0; if (card != 2) stage_hide(c->name); break;      /* Alma and Dorothy step aside */
        case CUE_GLITCH: glitch_t = pic_hold = 60; break;
        case CUE_ID: idcard_t = 1; id_out = 0; break;
        case CUE_ID_OFF: id_out = 1; break;
        case CUE_HACK: hack_t = 1; pic_hold = 106; break;
        case CUE_TRUTHBOX: truth = 1; truth_t = 0; break;
        case CUE_TRUTH: truth = 2; truth_t = 0; pic_hold = 120; if (!truth_known) { truth_known = 1; settings_save(); } break;
        case CUE_FRAME: bar_alt = !bar_alt; break;
        case CUE_PAUSE: { int n = atoi(c->name) * 2; if (n > 0 && n < 600 && pic_hold < n) pic_hold = n; break; }
        case CUE_CHAT: chat_add(c->name); break;
        case CUE_CHANNEL: tv_set(&tv, atoi(c->name)); break;
        case CUE_CHANGE: tv_unlock(&tv); break;
        case CUE_ANNATV: tv_anna(&tv); break;
        case CUE_FADE: white_t = 1; break;
        case CUE_LEAVE: stage_hide(c->name); break;                    /* the goodbye has been said */
        case CUE_ALL_LEAVE: stage_hide_all(); break;
        case CUE_FACE: face_cue(c->name); break;
        case CUE_DAKI: stage_extra("stream"); break;                      /* she brought a pillow */
        case CUE_TIPSY: stage_extra("gaby"); break;
        case CUE_GOGO: ctx_set(&bar.ctx, "streamingsong", "1"); break;
        default: break;                                              /* the last day's music: last_day_music */
    }
}
static int cue_run(const DLine *l, float reveal) {                   /* every frame while a line is up; 1 = the text has to wait before it starts */
    static const DLine *last; static float seen; static int fired;
    int held = pic_hold;
    if (l != last || reveal < seen) fired = reveal > 1000 ? l->ncue : 0;      /* a new line; going back to an old one stays quiet */
    last = l; seen = reveal;
    while (fired < l->ncue && (int)utf8_prefix(l->text, (int)reveal) >= l->cue[fired].at) cue_fire(&l->cue[fired++]);
    if (held || !pic_hold || !fired || l->cue[fired - 1].at) return 0;
    seen = 0; return 1;
}
static void pics_tick(void) {                                        /* every frame of a scene */
    if (card) {
        if (!card_out) { if (card_t < 64) card_t++; }
        else if (card_t > 0) card_t--;
        else card = card_out = 0;
    }
    if (idcard_t) { if (!id_out) { if (idcard_t < 21) idcard_t++; } else if (++id_out > 21) idcard_t = id_out = 0; }
    if (glitch_t) glitch_t--;
    if (hack_t && ++hack_t > 106) hack_t = 0;
    if (truth) truth_t++;
    if (white_t) white_t++;
    for (int i = 0; i < nfly; i++) if ((fly[i].x -= fly[i].v) < -520 * 400 / 330.0f) fly[i--] = fly[--nfly];
    stage_tick();
}
static int hack_frame(void) { int s = hack_t / 2; return s < 22 ? s / 2 : s < 43 ? 11 : 12 + (s - 43) / 2 > 15 ? 15 : 12 + (s - 43) / 2; }      /* half a picture a step, and a stop at the rabbit */
static void cue_load(const Script *s, int a, int e) {                /* have the big sounds of a scene ready, and only those */
    unsigned want = 0;
    for (int i = a; i < e; i++) for (int c = 0; c < s->lines[i].ncue; c++) {
        CueKind k = s->lines[i].cue[c].kind;
        want |= k == CUE_CHAT ? 128 : k == CUE_CARD || k == CUE_ID ? 32 : k == CUE_HACK ? 64 : k == CUE_CRASH ? 1 : k == CUE_BOOM ? 6 : k == CUE_BANG ? 8 : k == CUE_DOOR ? 16 : 0;
    }
    for (int i = 0; i < 5; i++) if (want >> i & 1) audio_preload(CUE_SFX[i]); else audio_forget(CUE_SFX[i]);
    pics_reset();
    if (want & 32) sheets_load("pic"); else sheets_free("pic");
    if (want & 64) sheets_load("hack"); else sheets_free("hack");
    if (want & 128) sheets_load("chat"); else { nfly = 0; sheets_free("chat"); }
}

/* the scene window: background, portraits (clipped to the window by masks) and a thin border */
/* Everything drawn between stretch_begin and stretch_end has its (x, y, w, h) area blown up to the whole 400x240 top screen. */
static C3D_Mtx stretch_saved;
static void stretch_begin(float x, float y, float w, float h) {
    C2D_ViewSave(&stretch_saved);
    C2D_ViewScale(400.0f / w, 240.0f / h);
    C2D_ViewTranslate(-x, -y);
}
static void stretch_end(void) { C2D_ViewRestore(&stretch_saved); }
/* a see-through strip that keeps text readable over a picture */
static void shade(float y, float h) { C2D_DrawRectSolid(0, y, 0.8f, 400, h, C2D_Color32(0, 0, 0, 190)); }

static void draw_window(int typing, u32 bgcolor) {
    const float wx = (400 - WIN_W * SCALE) / 2.0f, ww = WIN_W * SCALE, wh = WIN_H * SCALE;
    stretch_begin(wx, TOP_Y, ww, wh);
    draw_ref(r_bg, 0, wx, TOP_Y, 0.1f);
    draw_ref_rot(r_fan, wx + (193.3f - WIN_X) * SCALE, TOP_Y + (61.3f - WIN_Y) * SCALE, 0.105f, -(float)(tick % 360u) * 0.01745329f);      /* the fan: 2 degrees a step */
    if (!panel_alt()) draw_ref(r_egg, 0, wx + (11 - WIN_X) * SCALE, TOP_Y + (18 - WIN_Y) * SCALE, 0.11f);
    {   /* the TV on the wall: L / R change the channel, as tapping it does on PC */
        float tx = wx + (239 - WIN_X) * SCALE, ty = TOP_Y + (44 - WIN_Y) * SCALE;
        SprRef r = r_tvch[tv_pic(&tv)];
        int in = tv.since / 2 < 5 ? tv.since / 2 : 5;                          /* a new picture drops into place */
        draw_ref_a(r, tv_frame(&tv, r.count), tx, ty - (float)(5 - in) * SCALE, 0.12f, 0.5f + 0.1f * (float)in);
        if (tv.label > 0 && tv.ch != 9 && !tv.anna_t && nglyphs) { char ch[8]; snprintf(ch, sizeof ch, "Ch%d", tv.ch + 1); draw_glyphs(ch, tx + 5, ty + 2, 1, C2D_Color32(52, 255, 0, 255), 0, 0); }
    }
    for (int i = 0; i < nstage; i++) {
        const StageChar *sc = &stage[i];
        const Chr *c = &chrs[sc->chr];
        float x = wx + (sc->px - WIN_X) * SCALE, y = TOP_Y + (CHAR_BASE_Y - WIN_Y) * SCALE;
        const float z = 0.30f + 0.024f * (float)i;                             /* each one wholly in front of the one before */
        int bodyf = (int)(tick / 8);                                          /* a quarter of a picture a step */
        unsigned bt = tick + (unsigned)i * 97u, bk = bt / 240u;                /* a blink every 3 to 5 s, never quite regular */
        int bl = (int)(bt % 240u) - (int)((bk * 2654435761u >> 16) % 7u) * 20;
        int eyef = bl < 0 || bl >= 24 ? 0 : bl / 8 + 1; if (eyef >= sc->eyes.count) eyef = 0;
        int lipf = -1;                                                        /* the mouth is part of the face until it talks */
        int talks = talker[0] && (!strncmp(c->prefix, talker, strlen(talker)) || (!strcmp(c->obj, "sprite_doge_a") && !strcmp(talker, "rad")));      /* both of the prologue's dogs talk with Rad's voice */
        if (typing && talks && sc->lips.count > 0)
            lipf = (int)(tick / (!strcmp(c->prefix, "dana") ? 7u : 8u)) % sc->lips.count;
        if (!strcmp(c->obj, "sprite_seimask")) bodyf = sc->leave / 4 > 7 ? 7 : sc->leave / 4;
        else if (!strcmp(c->prefix, "sei")) { int masked = 0; for (int k = 0; k < nstage; k++) masked |= stage[k].leave; if (masked) continue; }      /* still inside the helmet */
        if (sc->shake && (tick / 2) % 2) { unsigned h = tick * 2654435761u; int r = !strcmp(c->prefix, "dana") || !strcmp(sc->face, "wah") ? 3 : 2; x += (float)((int)((h >> 8) % (unsigned)(2 * r + 1)) - r); y += (float)((h >> 20) % 3); }
        if (sc->fade < FADE_FULL && strcmp(c->obj, "sprite_seimask")) {       /* four shades of black, then four of the picture over it */
            int p = sc->fade / 8; float black = p > 4 ? 1.0f : p / 4.0f, col = p > 4 ? (p - 4) / 4.0f : 0;
            int cat = !strcmp(sc->face, "cat");
            if (p) { draw_shape(sc->body, bodyf, x, y, z, black); draw_shape(sc->ears, 0, x + c->ex, y + c->ey, z + 0.001f, black); if (cat) draw_shape(sc->overlay, 0, x, y, z + 0.001f, black); }
            if (col > 0) { draw_ref_a(sc->body, bodyf, x, y, z + 0.004f, col); draw_ref_a(sc->ears, 0, x + c->ex, y + c->ey, z + 0.006f, col); if (cat) draw_ref_a(sc->overlay, 0, x, y, z + 0.006f, col); }
            continue;
        }
        if (!strcmp(c->prefix, "annew")) {
            if (glitch_t) { draw_ref(r_aglitch, (60 - glitch_t) / 8, x, y, z); continue; }
            unsigned t = (tick - sc->since) % 330;                             /* with her plain face she flickers now and then */
            if (!sc->face[0] && t >= 300) draw_ref(r_asmall, (int)(t - 300) / 8, x, y, z); else draw_ref(sc->body, bodyf, x, y, z);
        } else
        draw_ref(sc->body, bodyf, x, y, z);
        int steam = sc->overlay.first >= 0 && strstr(sprs[sc->overlay.first].name, "steam") != NULL;      /* rises before the face */
        if (!steam) draw_ref(sc->overlay, bodyf, x, y, z + 0.005f);
        if (sc->ears.first >= 0) {                                             /* they twitch every four seconds */
            int et = (int)(tick % 264u) - 240;
            draw_ref(sc->ears, et < 0 ? 0 : et / 8, x + c->ex, y + c->ey, z + 0.006f);
            draw_ref(r_proeye, 0, x + c->ex, y + c->ey, z + 0.008f);
        }
        draw_ref(sc->eyes, eyef, x + c->ex, y + c->ey, z + 0.010f);
        if (lipf >= 0) draw_ref(sc->lips, lipf, x + c->lx, y + c->ly, z + 0.015f);
        if (steam) draw_ref(sc->overlay, bodyf, x, y, z + 0.017f);
        if (!strcmp(c->prefix, "stream")) { int cm = (int)(tick % 300) - 240; draw_ref(r_scam, cm < 0 ? 0 : cm / 8 > 5 ? 5 : cm / 8, x - 19 * SCALE, y - 220 * SCALE, z + 0.017f); if (sc->extra) draw_ref(r_daki, 0, x, y, z + 0.019f); }
        else if (sc->extra && !strcmp(c->prefix, "gaby")) draw_ref(r_tipsy, 0, x, y, z + 0.019f);
    }
    C2D_DrawRectSolid(0, 0, 0.40f, wx, 240, bgcolor);                         /* masks: portraits must not leave the window */
    C2D_DrawRectSolid(wx + ww, 0, 0.40f, 400 - wx - ww, 240, bgcolor);
    C2D_DrawRectSolid(wx, 0, 0.40f, ww, TOP_Y, bgcolor);
    C2D_DrawRectSolid(wx, TOP_Y + wh, 0.40f, ww, 240 - TOP_Y - wh, bgcolor);
    stretch_end();
}

static void draw_pics(void) {                                       /* over the scene, under the dialogue box */
    if (card && r_minicg[card - 1].first >= 0) {
        const Spr *s = &sprs[r_minicg[card - 1].first];
        int a = card_t / 8, b = a > 4 ? a - 4 : 0; if (a > 4) a = 4;
        C2D_DrawRectSolid(200.0f + s->ox, 86.0f + s->oy, 0.42f, s->w, s->h, C2D_Color32(0, 0, 0, a * 255 / 4));
        if (b) draw_ref_a(r_minicg[card - 1], 0, 200, 86, 0.43f, b / 4.0f);
    }
    if (idcard_t) { float o = id_out / 2 * 0.1f; draw_ref_s(r_annaid, 0, 202, 128, 0.44f, 1.0f - o * 1.2f, idcard_t / 2 * 0.1f, 1.0f - o); }
    for (int i = 0; i < nfly; i++) if (fly[i].x < 400) draw_ref(r_chat[fly[i].mood], fly[i].frame, (float)(int)fly[i].x, fly[i].y, 0.46f + 0.0002f * (float)i);
    if (hack_t) draw_ref_s(r_hacktop, hack_frame(), 0, 0, 0.45f, 1.0f, 400 / 330.0f, 240 / 241.0f);
}

/* dialogue box under the window; speaker may be "" */
static void draw_dialogue(C2D_TextBuf tb, const char *speaker, const char *body, u32 name_col, u32 body_col) {
    const Spr *fr = r_dlg.first >= 0 ? &sprs[r_dlg.first] : NULL;
    draw_ref_a(r_dlg, 0, fr ? -(float)fr->ox : 0, fr ? DLG_Y - (float)fr->oy : DLG_Y, 0.5f, 0.85f);
    float ty = DLG_Y + 3;
    float indent = 0;
    if (!body[0]) return;                       /* nothing to say: an empty box, not a lone name */
    if (speaker[0]) {
        char who[80]; snprintf(who, sizeof who, "%s:", speaker);
        draw_text(tb, who, 8, ty, 0.42f, name_col, 0);
        indent = text_width(who) + 6;
    }
    if (nglyphs) { VA11_TEXT_TRACE(body, 8, ty, 0.4f, body_col, 384); draw_glyphs(body, 8, ty, 1, body_col, 384, indent); }
    else draw_text(tb, body, 8, ty + (speaker[0] ? 13 : 0), 0.4f, body_col, 384);
}

/* ---- trophies: earned once for good, whatever the save */
#define TROPHY_FILE SAVE_DIR "/trophies.txt"
#ifndef VA11_TROPHY_SHOW
#define VA11_TROPHY_SHOW 1                                       /* the tests of other things run without the announcements */
#define VA11_TROPHY_TRACE(id) ((void)0)
#endif
static Trophies trophies; static int toast = -1, toast_t, tro_sel;
static void trophy(int id) {
    if (dev_tools || !trophy_earn(&trophies, id)) return;
    VA11_TROPHY_TRACE(TROPHY[id].id);
    if (id != TR_PLATINUM && trophies.queue[trophies.nqueue - 1] == TR_PLATINUM) VA11_TROPHY_TRACE(TROPHY[TR_PLATINUM].id);
    save_mkdirs(SAVE_DIR); trophy_save(&trophies, TROPHY_FILE);
}
static int have_all(const char *const *f) { for (; *f; f++) if (!(!strcmp(*f, "streamingsong") ? ctx_on(*f) : have_flag(*f))) return 0; return 1; }
/* what the game looks at when Jill is at home (show_room and show_shop) */
static void trophies_home(void) {
    static const char *const CLUTTER[] = { "shop_casitas", "shop_maneki", "shop_miki", "shop_poster", "shop_carts", "shop_daruma", "shop_y2k", "shop_snatcher", "shop_christmas",
        "shop_turing", "shop_crt", "shop_fan", "shop_plant", "shop_shoulder", "shop_tea", NULL };
    static const char *const SONGS[] = { "streamingsong", "mikisong", "frontiersong", "staffsong", "ironheartsong", "hopesshop", "eltonsshop", "havenshop", "shootersong", "barshop",
        "endingshop", "friendlyshop", "gotmeshop", NULL };
    static const char *const MIND[] = { "shop_plant", "mikisong", "porndl", "shop_fan", "shop_daruma", "shop_shoulder", "shop_beerlot", "shop_poster", "shop_christmas", "lightdl",
        "shop_y2k", "shop_snatcher", "shop_maneki", "shop_miki", "housedl", NULL };
    if (hub_day == 1) trophy(TR_CHAPTER_1);
    if (hub_day == 7) trophy(TR_CHAPTER_2);
    if (hub_day == 14) trophy(TR_CHAPTER_3);
    if ((bills & 7) == 7) trophy(TR_DEADLINE);
    if (have_all(MIND)) trophy(TR_DISTRACTION);
    if (have_all(CLUTTER)) trophy(TR_ROOM_BUY);
    if (have_all(SONGS)) trophy(TR_JUKEBOX);
    if (camo.wall == 11 && camo.table == 1) trophy(TR_CYBERFUNK);
    if ((camo.owned & 0xE1FFEu) == 0xE1FFEu) trophy(TR_NANOCAMO);       /* walls 1-12 and the three covers; the last three walls are not asked for */
}
static void draw_cup(float x, float y, float z, float k, u32 c) {
    static const signed char R[9][4] = { {2,0,8,5}, {3,5,6,1}, {0,1,2,1}, {0,2,1,2}, {1,4,1,1}, {10,1,2,1}, {11,2,1,2}, {10,4,1,1}, {3,8,6,2} };
    for (int i = 0; i < 9; i++) C2D_DrawRectSolid(x + R[i][0] * k, y + R[i][1] * k, z, R[i][2] * k, R[i][3] * k, c);
    C2D_DrawRectSolid(x + 5 * k, y + 6 * k, z, 2 * k, 2 * k, c);
}
#define CUP_GOLD C2D_Color32(255, 200, 60, 255)
#define CUP_GREY C2D_Color32(90, 80, 110, 255)
static int tro_secret(int i) { return i == TR_ANNA && !trophies.got[i]; }
/* the announcement: a plate that comes down over the top screen for four seconds */
static void draw_toast(C2D_TextBuf tb, u32 white) {
    if (toast < 0 || ++toast_t > 260) { toast = trophy_next(&trophies); toast_t = 0; if (toast >= 0 && VA11_TROPHY_SHOW) audio_sfx("ok_sound"); }
    if (toast < 0 || !VA11_TROPHY_SHOW) return;
    const char *n = T(TROPHY[toast].name), *h = T("Trophy");
    float w = (text_width(n) > text_width(h) ? text_width(n) : text_width(h)) + 52, x = (float)(int)(200 - w / 2), y = toast_t < 10 ? toast_t * 4 - 36.0f : toast_t > 250 ? (260 - toast_t) * 4 - 36.0f : 4;
    C2D_DrawRectSolid(x, y, 0.981f, w, 36, CUP_GOLD); C2D_DrawRectSolid(x + 1, y + 1, 0.982f, w - 2, 34, C2D_Color32(16, 8, 32, 255));
    draw_cup(x + 8, y + 8, 0.983f, 2, CUP_GOLD);
    text_z = 0.985f; draw_text(tb, h, x + 42, y + 5, 0.4f, CUP_GOLD, 0); draw_text(tb, n, x + 42, y + 19, 0.4f, white, 0); text_z = 0.9f;
}
#define TRO_ROWS 8
static int trophies_input(u32 down, int tx, int ty) {            /* 1 = back to the title */
    const int pages = (TROPHIES + TRO_ROWS - 1) / TRO_ROWS; int page = tro_sel / TRO_ROWS, old = tro_sel, turn = 0;
    if (down & KEY_B) return 1;
    if (down & KEY_DDOWN) tro_sel = (tro_sel + 1) % TROPHIES;
    if (down & KEY_DUP) tro_sel = (tro_sel + TROPHIES - 1) % TROPHIES;
    if (down & (KEY_R | KEY_DRIGHT)) turn = 1;
    if (down & (KEY_L | KEY_DLEFT)) turn = pages - 1;
    if (down & KEY_TOUCH) {
        if (ty >= 212) { if (tx < 60) turn = pages - 1; else if (tx >= 100 && tx < 160) turn = 1; else if (tx >= 210) return 1; }
        else if (ty >= 4 && (ty - 4) / 25 < TRO_ROWS && page * TRO_ROWS + (ty - 4) / 25 < TROPHIES) tro_sel = page * TRO_ROWS + (ty - 4) / 25;
    }
    if (turn) tro_sel = (page + turn) % pages * TRO_ROWS;
    if (tro_sel != old) audio_sfx("mouse_hover");
    return 0;
}
static void draw_trophies(C2D_TextBuf tb, int bottom, u32 gold, u32 white, u32 dim) {
    if (!bottom) {
        int got = trophies.got[tro_sel]; char t[80];
        snprintf(t, sizeof t, T("Trophies: %d of %d"), trophy_count(&trophies), TROPHIES);
        draw_text(tb, t, 20, 14, 0.45f, gold, 0);
        C2D_DrawRectSolid(20, 34, 0.2f, 360, 8, CUP_GREY); C2D_DrawRectSolid(20, 34, 0.22f, 360.0f * (float)trophy_count(&trophies) / TROPHIES, 8, CUP_GOLD);
        C2D_DrawRectSolid(20, 62, 0.2f, 360, 150, got ? CUP_GOLD : CUP_GREY); C2D_DrawRectSolid(21, 63, 0.22f, 358, 148, C2D_Color32(16, 8, 32, 255));
        draw_cup(38, 98, 0.3f, 6, got ? CUP_GOLD : CUP_GREY);
        draw_text(tb, tro_secret(tro_sel) ? "???" : T(TROPHY[tro_sel].name), 126, 84, 0.45f, got ? gold : white, 244);
        draw_text(tb, T(tro_secret(tro_sel) ? "This one is a secret." : TROPHY[tro_sel].text), 126, 120, 0.4f, white, 244);
        draw_text(tb, T(got ? "Earned" : "Not earned yet"), 126, 184, 0.4f, got ? CUP_GOLD : dim, 0);
        return;
    }
    int page = tro_sel / TRO_ROWS;
    for (int i = 0; i < TRO_ROWS && page * TRO_ROWS + i < TROPHIES; i++) {
        int k = page * TRO_ROWS + i; float y = 4 + i * 25.0f;
        C2D_DrawRectSolid(6, y, 0.2f, 308, 23, k == tro_sel ? C2D_Color32(120, 70, 20, 255) : C2D_Color32(40, 28, 70, 255));
        draw_cup(13, y + 6, 0.3f, 1, trophies.got[k] ? CUP_GOLD : CUP_GREY);
        draw_text(tb, tro_secret(k) ? "???" : T(TROPHY[k].name), 34, y + 6, 0.4f, k == tro_sel ? gold : trophies.got[k] ? white : dim, 0);
    }
    char pg[24]; snprintf(pg, sizeof pg, "%d/%d", page + 1, (TROPHIES + TRO_ROWS - 1) / TRO_ROWS);
    C2D_DrawRectSolid(6, 212, 0.2f, 50, 24, C2D_Color32(40, 28, 70, 255)); draw_text(tb, "<", 28, 218, 0.45f, white, 0);
    draw_text(tb, pg, (float)(int)(79 - text_width(pg) / 2), 218, 0.45f, dim, 0);
    C2D_DrawRectSolid(102, 212, 0.2f, 50, 24, C2D_Color32(40, 28, 70, 255)); draw_text(tb, ">", 124, 218, 0.45f, white, 0);
    C2D_DrawRectSolid(214, 212, 0.2f, 100, 24, C2D_Color32(40, 28, 70, 255)); draw_mid_word(tb, "Back  (B)", 236, 218, 0.45f, white);
}

/* ---- the log of past lines */
static TextLog tlog;
#define LOG_LINE(l_) textlog_add(&tlog, (l_)->speaker, (l_)->text)
static void draw_log_top(C2D_TextBuf tb, u32 white) {
    const u32 black = C2D_Color32(0, 0, 0, 255);
    float k = tlog.t < 20 ? (float)(tlog.t / 2 + 1) / 10.0f : 1.0f, w = 380 * (k > 1 ? 1 : k), x = 200 - w / 2;      /* the window widens from its middle */
    C2D_DrawRectSolid(0, 0, 0.955f, 400, 240, C2D_Color32(0, 0, 0, 128));
    C2D_DrawRectSolid(x, 7, 0.956f, w, 225, white); C2D_DrawRectSolid(x + 1, 8, 0.957f, w - 2, 223, black);
    if (w > 8) { C2D_DrawRectSolid(x + 2, 9, 0.958f, w - 4, 221, white); C2D_DrawRectSolid(x + 3, 10, 0.959f, w - 6, 219, black); }
    if (k < 1) return;
    text_z = 0.965f;
    for (int i = 0; i < 3; i++) { const char *s = textlog_get(&tlog, tlog.top + i); if (s) draw_text(tb, s, 26, (float)(162 - 70 * i), 0.4f, white, 330); }
    if (!tlog.n) draw_text(tb, T("Nothing has been said yet."), 26, 162, 0.4f, white, 330);
    text_z = 0.9f;
    if (tlog.n > 3) C2D_DrawRectSolid(368, (float)(int)(192 - 175 * textlog_bar(&tlog)), 0.965f, 10, 20, white);
}
static void draw_log_bottom(C2D_TextBuf tb, u32 white) {
    C2D_DrawRectSolid(0, 0, 0.955f, 320, 240, C2D_Color32(0, 0, 0, 190));
    C2D_DrawRectSolid(70, 90, 0.956f, 180, 56, white); C2D_DrawRectSolid(71, 91, 0.957f, 178, 54, C2D_Color32(0, 0, 0, 255));
    text_z = 0.965f;
    const char *a = T("Up / Down: scroll"), *b = T("B or tap: close");
    draw_text(tb, a, (float)(int)(160 - text_width(a) / 2), 100, 0.45f, white, 0); draw_text(tb, b, (float)(int)(160 - text_width(b) / 2), 122, 0.45f, white, 0);
    text_z = 0.9f;
}

/* ------------------------------------------------------------------ control panel (bottom screen) */
typedef struct { int x, y, w, h; } Rect;
static int in_rect(const char *pos, int w, int h, int gx, int gy) {
    const UiPos *p = upos(pos);
    return gx >= p->x && gx < p->x + w && gy >= p->y && gy < p->y + h;
}
/* Ingredients are dragged into the shaker: 0..4 the cans, 5 ice, 6 age.  A tap still switches ice / age. */
#define DRAG_ICE 5
#define DRAG_AGE 6
static int drag = -1, drag_x, drag_y, drag_x0, drag_y0;
static int over_shaker(void) {                                    /* the shaker's middle, with room around it */
    const UiPos *sh = upos("shaker_a"); int gx = drag_x + 330, gy = drag_y + 32;
    return gx >= sh->x - 44 && gx < sh->x + 44 && gy >= sh->y - 38 && gy < sh->y + 56;
}
/* the mixer's little shows: the shaker flashes in the colour of what went in, a word says how the drink came out, the pay floats up */
#define PULSE_WHITE 5
static int fx_pulse, fx_pulse_c, fx_word, fx_word_ok, fx_pay_t, fx_pay;      /* frames left; 2 are one step of the game */
static int hold_x = -1, hold_y;                                   /* where the stylus is */
static int pressed(const char *pos) { return hold_x >= 0 && drag < 0 && in_rect(pos, 71, 25, hold_x + 330, hold_y + 32); }
static void fx_flash(int colour) { fx_pulse = 20; fx_pulse_c = colour; }
static void fx_clear(void) { fx_pulse = fx_word = 0; }              /* the pay goes on over the next scene */
static void fx_tick(void) { if (fx_pulse) fx_pulse--; if (fx_word) fx_word--; if (fx_pay_t) fx_pay_t--; }

static void draw_panel(C2D_TextBuf tb, int active, int money, u32 text_col) {
    draw_ref(panel_alt() ? r_panelalt : r_panel, 0, PX(353), PY(90), 0.1f);
    draw_ref(panel_alt() ? r_headalt : r_mixhead, 0, PX(353), 0, 0.1f);
    C2D_DrawRectSolid(PX(353), 0, 0.15f, 76, 58, book_pink() ? C2D_Color32(255, 77, 184, 255) : C2D_Color32(40, 76, 255, 255));
    draw_ref(r_mixlogo, book_pink(), PX(357), 1, 0.18f);
    for (int i = 0; i < 5; i++) {
        const UiPos *cp = upos(CANPOS[i]), *bp = upos(BTNPOS[i]);
        int bottle = mx_done && !mx.total;                                      /* nothing goes with what comes out of a bottle */
        if (drag != i) draw_ref(active && !shaking && !bottle ? r_can[i] : r_canoff[i], 0, PX(cp->x), PY(cp->y), 0.2f);
        const UiGrid *g = ugrid(GRID[i]);
        int n = mx.amount[i];
        for (int k = 0; k < 10; k++)                                            /* the ten empty cells, faint as on PC */
            if (k >= n) draw_ref_a(r_on[i], 0, PX(g->x + (k % g->cols) * g->dx), PY(g->y + (k / g->cols) * g->dy), 0.22f, 0.3f);
        for (int k = 0; k < n && k < 20; k++) {
            int kk = k % 10;
            draw_ref(k < 10 ? r_on[i] : r_big[i], 0, PX(g->x + (kk % g->cols) * g->dx), PY(g->y + (kk / g->cols) * g->dy), 0.25f);
        }
        static const char *const CARD[5] = { "Adelhyde", "Bronson Ext", "Pwd Delta", "Flanergide", "Karmotrine" };
        draw_text(tb, T(CARD[i]), PX(bp->x) + 4, PY(bp->y) + 2, 0.32f, text_col, 0);
    }
    draw_ref(r_marco, 0, PX(478), PY(250), 0.2f);                               /* the units-in-the-shaker box */
    const UiGrid *m = ugrid("mod_slot_a");
    for (int k = 0; k < mx.total && k < 20; k++) {
        int kk = k % 10;
        draw_ref(k < 10 ? r_cellN : r_cellB, 0, PX(m->x + (kk % m->cols) * m->dx), PY(m->y + (kk / m->cols) * m->dy), 0.25f);
    }
    const UiPos *sh = upos("shaker_a");
    if (shaking) {
        int t = (int)shake_t, b = t > SHAKE_BLEND_FRAMES ? t - SHAKE_BLEND_FRAMES : 0;
        float p = fmodf((t - b) * 2.5f + b * 7.5f, 120.0f);                     /* 5 and 15 degrees a step at the game's 30 fps */
        float deg = p < 30 ? p : p < 90 ? 60 - p : p - 120;
        draw_ref_rot(r_shmix, PX(sh->x), PY(sh->y), 0.3f, deg * 3.14159265f / 180.0f);
    } else if (active && mx_done) draw_ref(drink_ref(mx_result), 0, PX(sh->x), PY(sh->y), 0.3f);
    else draw_ref(drag >= 0 && over_shaker() ? r_shover_in : r_shaker, 0, PX(sh->x), PY(sh->y), 0.3f);
    if (fx_pulse) { int st = (20 - fx_pulse) / 2; draw_ref_s(r_pulsec[fx_pulse_c], 0, PX(sh->x), PY(sh->y), 0.32f, 1.0f - 0.1f * st, 1.0f + 0.08f * st, 1.0f + 0.08f * st); }
    if (fx_word) { int st = (40 - fx_word) / 2; draw_ref_a(r_word[fx_word_ok], st * 2 / 5, PX(sh->x), PY(sh->y) - 2 * st, 0.5f, 1.0f - 0.05f * st); }
    if (fx_pay_t) {
        int st = (40 - fx_pay_t) / 2; char pay[24];
        if (fx_pay < 0) snprintf(pay, sizeof pay, "%s", T("Free Bar")); else snprintf(pay, sizeof pay, "%d", fx_pay);
        float keep = text_z; text_z = 0.95f; draw_text(tb, pay, PX(fx_pay < 0 ? 360 : 370), PY(85) - 2 * st, 0.45f, (text_col & 0xffffffu) | (u32)(255 - 255 * st / 20) << 24, 0); text_z = keep;
    }
    if (active && mx_done && !shaking) {                                         /* what came out of the shaker */
        C2D_DrawRectSolid(101, 43, 0.45f, 196, 15, C2D_Color32(0, 0, 0, 240));
        draw_text(tb, T(mx_result ? mx_result->name : "Failed drink"), 107, 44, 0.45f, C2D_Color32(255, 214, 90, 255), 0);
    }
    const UiPos *s1 = upos("slot1"), *s2 = upos("slot2"), *rs = upos("reset_btn"), *mxw = upos("mixw");
    int dns[2];                                                                         /* a button under the stylus is lit and one line lower */
    /* inactive mixer: every button is the grey style, like the PC game while a scene is playing */
    for (int i = 0; i < 2; i++) {                                                       /* the active slot is red, a finished one cyan */
        const UiPos *sp = i ? s2 : s1;
        int on = active && i < slots_avail, dn = dns[i] = on && pressed(i ? "slot2" : "slot1");
        SprRef sr = !on ? r_slotout : mx_slot == i ? (dn ? r_sloth : r_slot) : mx_fin[i] ? (dn ? r_slotdoneh : r_slotdone) : dn ? r_slotoffh : r_slotoff;
        draw_ref(sr, 0, PX(sp->x), PY(sp->y) + dn, 0.2f);
    }
    int dr = active && pressed("reset_btn"), dm = active && pressed("mixw"), can_mix = shaking || (mx_done ? mx_result != NULL : mx.total > 0);
    draw_ref(!active ? r_slotout : dr ? r_reseth : r_reset, 0, PX(rs->x), PY(rs->y) + dr, 0.2f);
    draw_ref(!active ? r_slotout : can_mix ? (dm ? r_mixyesh : r_mixyes) : dm ? r_mixnoh : r_mixno, 0, PX(mxw->x), PY(mxw->y) + dm, 0.2f);
    const UiPos *ot = upos("otr_toggle"), *ag = upos("age_toggle");
    draw_ref(r_addendum, 0, PX(ot->x), PY(ot->y), 0.2f);
    draw_ref(r_addendum, 0, PX(ag->x), PY(ag->y), 0.2f);
    if (drag != DRAG_ICE) draw_ref_a(r_ice, 0, PX(ot->x), PY(ot->y), 0.25f, mx.otr ? 1.0f : 0.35f);                 /* the icons are always there, faded when off */
    if (drag != DRAG_AGE) draw_ref_a(r_age, 0, PX(ag->x), PY(ag->y), 0.25f, mx.age ? 1.0f : 0.45f);
    draw_text(tb, T("Slot 1"), PX(s1->x) + 16, PY(s1->y) + 6 + dns[0], 0.38f, text_col, 0);
    draw_text(tb, T("Slot 2"), PX(s2->x) + 16, PY(s2->y) + 6 + dns[1], 0.38f, text_col, 0);
    draw_text(tb, T("Reset"), PX(rs->x) + 20, PY(rs->y) + 6 + dr, 0.38f, text_col, 0);
    draw_text(tb, T(shaking ? "Stop" : active && mx_done ? (slots_avail == 2 && !mx_fin[mx_slot ^ 1] ? "Next" : "Serve") : "Mix"), PX(mxw->x) + (!shaking && active && mx_done ? 14 : 22), PY(mxw->y) + 6 + dm, 0.38f, text_col, 0);
    draw_text(tb, T("Ice"), PX(ot->x) + 5, PY(ot->y) + 4, 0.32f, text_col, 0);
    draw_text(tb, T("Age"), PX(ag->x) + 5, PY(ag->y) + 4, 0.32f, text_col, 0);
    char money_s[24]; snprintf(money_s, sizeof money_s, "$ %d", money);
    const UiPos *mp = upos("scorecount_obj");
    draw_text(tb, money_s, PX(mp->x) + 6, PY(mp->y) + 3, 0.45f, text_col, 0);
}

static Book book;
static void mix_reset_all(void) {
    book_reset(&book);                          /* the book opens on its welcome page again */
    mix_reset(&mxs[0]); mix_reset(&mxs[1]);
    fx_clear();
    mx_res[0] = mx_res[1] = NULL; mx_fin[0] = mx_fin[1] = 0; mx_slot = 0; shaking = 0;
}

static void drag_start(int px, int py) {
    int gx = px + 330, gy = py + 32;
    if (shaking || mx_done) return;
    for (int i = 0; i < ING_COUNT; i++) if (in_rect(BTNPOS[i], 75, 57, gx, gy)) drag = i;
    if (in_rect("otr_toggle", 33, 57, gx, gy)) drag = DRAG_ICE;
    if (in_rect("age_toggle", 33, 57, gx, gy)) drag = DRAG_AGE;
    drag_x = drag_x0 = px; drag_y = drag_y0 = py;
}
static void drag_drop(void) {
    int in = over_shaker();
    int tap = abs(drag_x - drag_x0) < 8 && abs(drag_y - drag_y0) < 8;
    if (!shaking && !mx_done) {
        if (drag < ING_COUNT) { if (in && mix_add(&mx, drag)) { audio_sfx("addingredient"); fx_flash(drag); } }
        else if (in || tap) {
            int *flag = drag == DRAG_ICE ? &mx.otr : &mx.age;
            int on = in ? 1 : !*flag;                              /* dropped in: on; tapped: toggled */
            if (*flag != on) { *flag = on; audio_sfx(!on ? "buttonnoclick" : drag == DRAG_ICE ? "iceadd" : "ageadd"); }
        }
    }
    drag = -1;
}
static void draw_drag(void) {
    if (drag < 0) return;
    SprRef r = drag == DRAG_ICE ? r_ice : drag == DRAG_AGE ? r_age : r_canhov[drag];
    if (r.first < 0) return;
    const Spr *s = &sprs[r.first];
    draw_ref(r, 0, drag_x - s->ox - s->w * 0.5f, drag_y - s->oy - s->h * 0.5f, 0.9f);
}

static int over_shaker_at(int gx, int gy) { const UiPos *sh = upos("shaker_a"); return gx >= sh->x - 30 && gx < sh->x + 30 && gy >= sh->y - 34 && gy < sh->y + 34; }
/* touch on the panel; returns 1 when the player serves the finished drink */
static int panel_touch(int px, int py) {
    int gx = px + 330, gy = py + 32;                          /* back to the game's coordinates */
    if (in_rect("mixw", 71, 25, gx, gy)) {
        if (mx_done && !shaking) { if (mx_result) return 1; audio_sfx("buttonnoclick"); return 0; }      /* Serve; what went wrong can only be thrown away */
        if (!shaking) {
            if (mx.total > 0) { shaking = 1; shake_t = 0; mx.mixed = 1; mx.failed = 0; audio_sfx("mixdone"); }
            else audio_sfx("buttonnoclick");
        } else {                                              /* stop: past 5 s the drink counts as blended */
            int blended = shake_t >= SHAKE_BLEND_FRAMES;
            mx.mixed = !blended; mx.failed = blended;
            mx_result = mix_match(rules, nrules, &mx);
            mx_done = 1; shaking = 0;
            fx_word = 40; fx_word_ok = mx_result != NULL;
            audio_sfx("mixdone");
        }
        return 0;
    }
    if (shaking) return 0;                                    /* hands are busy */
    for (int i = 0; i < 2; i++)
        if (in_rect(i ? "slot2" : "slot1", 71, 25, gx, gy)) { if (i < slots_avail) { audio_sfx(mx_slot != i ? "buttonclick" : "buttonnoclick"); mx_slot = i; } return 0; }
    if (in_rect("reset_btn", 71, 25, gx, gy)) {
        audio_sfx(mx.total || mx_done ? "buttonclick" : "buttonnoclick");
        if (mx.total) fx_flash(PULSE_WHITE);
        mix_reset(&mx); mx_done = 0; mx_result = NULL; return 0;
    }
    if (mx_done && mx_result && over_shaker_at(gx, gy)) return 1;      /* the drink itself can be tapped too */
    return 0;
}

/* ------------------------------------------------------------------ title screen and intro */
static const float TITLE_X[4] = { 152, 252, 352, 452 };         /* menu items: 100 px apart, text at +2 (from the PC game's menu objects) */
#define LOGO_X 320                                              /* the logo sprite is anchored at its centre; position measured from a PC screenshot */
#define LOGO_Y 200

/* ---- settings: two volumes in ten steps, kept on the SD card */
#define SETTINGS_FILE SAVE_DIR "/settings.txt"
static int set_vol[2] = { 10, 10 };              /* music, sounds */
static void settings_apply(void) {
    if (!audio_on) return;
    ac_set_volume(audio_core(), set_vol[0] * 256 / 10);
    audio_sfx_volume(set_vol[1] * 256 / 10);
}
static void settings_load(void) {
    FILE *f = fopen(SETTINGS_FILE, "r");
    if (!f) return;
    int a, b, c = 0, d = 0, e = 0;
    if (fscanf(f, "%d %d %d %d %d", &a, &b, &c, &d, &e) >= 2 && a >= 0 && a <= 10 && b >= 0 && b <= 10) { set_vol[0] = a; set_vol[1] = b; game_done = c == 1; truth_known = d == 1; lang = e == 1 && have_ru; }      /* the last ones are missing in older files */
    fclose(f);
}
static void settings_save(void) {
    FILE *f = fopen(SETTINGS_FILE, "w");
    if (f) { fprintf(f, "%d %d %d %d %d\n", set_vol[0], set_vol[1], game_done, truth_known, lang); fclose(f); }
}

/* ---- the game's screen change (its sprite test1, tiled): a black grid closes over the old picture hole by hole and opens on the new one,
 * ten pictures each way, half a picture a step.  Its 32 pixel squares are 20 here, as everything of the 640x360 window is on the 400 wide screen */
#define MOSAIC_FRAMES 72
#ifndef VA11_WIPES
#define VA11_WIPES 1                                              /* the tests of other things run without the change between places */
#endif
static void draw_mosaic(int frame, int width) {
    static const int HOLE[10] = { 0, 2, 4, 6, 8, 12, 14, 16, 18, 20 };
    int k = (frame < MOSAIC_FRAMES / 2 ? MOSAIC_FRAMES / 2 - frame : frame - MOSAIC_FRAMES / 2) / 4, bar = 20 - HOLE[k > 9 ? 9 : k];
    const u32 K = C2D_Color32(0, 0, 0, 255);
    if (!bar) return;
    if (bar == 20) { C2D_DrawRectSolid(0, 0, 0.99f, width, 240, K); return; }
    for (int x = 0; x <= width; x += 20) C2D_DrawRectSolid(x - bar / 2, 0, 0.99f, bar, 240, K);
    for (int y = 0; y <= 240; y += 20) C2D_DrawRectSolid(0, y - bar / 2, 0.99f, width, bar, K);
}

/* the typing blip: the game has a low one for the men and a high one for everyone else */
static const char *voice_of(const char *speaker) {
    static const char *const LOW[] = { "Don", "Ingram", "Jamie", "Rad", "Nacho", "Gil", "Art", "Deal", "Brian", "Mario", "Taylor" };
    for (unsigned i = 0; i < sizeof LOW / sizeof *LOW; i++) {
        size_t n = strlen(LOW[i]);
        if (!strncmp(speaker, LOW[i], n) && (!speaker[n] || speaker[n] == ' ' || !strcmp(speaker + n, "ovan"))) return "bleep_low";
    }
    return "bleep_high";
}

static void draw_title_top(C2D_TextBuf tb, int sel, u32 gold, u32 white, int plus_open, int plus_sel, int prompt) {
    draw_ref(r_city, 0, 0, 0, 0.1f);
    draw_ref(game_done && r_jillng.first >= 0 ? r_jillng : r_jill, (int)(tick / 10), 0, 0, 0.2f);
    shade(204, 36);
    draw_ref(r_logo, 0, LOGO_X * TSCALE, TY + LOGO_Y * TSCALE, 0.3f);
    const char *label[4] = { str_titlenew, str_titleload, str_titlesettings, str_titleexit };
    if (prompt) { if ((tick / 30) % 2 == 0) draw_text(tb, str_clicktostart, lang ? 200 - text_width(str_clicktostart) / 2 : 156, 208, 0.45f, white, 0); }
    else {
        float x = 200 - 24;                                       /* a translation: side by side in the middle, 16 apart */
        for (int i = 0; i < 4; i++) x -= text_width(label[i]) / 2;
        for (int i = 0; i < 4; i++) {
            draw_text(tb, label[i], lang ? (float)(int)x : (TITLE_X[i] + 2) * TSCALE, 208, 0.4f, i == sel ? gold : white, 0);
            x += text_width(label[i]) + 16;
        }
    }
    if (str_copyright[0]) draw_text(tb, str_copyright, 50, 226, 0.33f, white, 0);
    if (!prompt) {   /* the + / - button of the PC title screen, top left; its two options appear under it */
        const u32 B = C2D_Color32(40, 100, 210, 255), K = C2D_Color32(0, 0, 0, 255);
        C2D_DrawRectSolid(10, 24, 0.6f, 26, 18, sel == 4 ? gold : B); C2D_DrawRectSolid(12, 26, 0.62f, 22, 14, sel == 4 ? C2D_Color32(120, 70, 20, 255) : K);
        draw_text(tb, plus_open ? "-" : "+", 19, 25, 0.5f, white, 0);
        if (plus_open) for (int i = 0; i < 3; i++) {
            float y = 46 + i * 20;
            C2D_DrawRectSolid(10, y, 0.6f, 70, 18, i == plus_sel ? gold : B); C2D_DrawRectSolid(12, y + 2, 0.62f, 66, 14, K);
            draw_text(tb, T(i == 2 ? "Opening" : i ? "Anna" : "Prologue"), 16, y + 3, 0.38f, i == plus_sel ? gold : white, 0);
        }
    }
}

static void draw_mid(C2D_TextBuf tb, const char *t, float y, float wrap, u32 col) {      /* wrapped lines, each in the middle of the top screen */
    char line[400]; size_t n = 0; const char *p = t;
    while (*p || n) {
        const char *w = p; while (*w && *w != ' ' && *w != '\n') w++;
        size_t wl = (size_t)(w - p); char tryl[400];
        if (n + wl + 2 >= sizeof line) wl = 0;
        snprintf(tryl, sizeof tryl, "%.*s%s%.*s", (int)n, line, n ? " " : "", (int)wl, p);
        if (wl && (!n || text_width(tryl) <= wrap)) { snprintf(line, sizeof line, "%s", tryl); n = strlen(line); p = *w == ' ' ? w + 1 : w; if (*p && *p != '\n') continue; }
        line[n] = 0; draw_text(tb, line, (float)(int)(200 - text_width(line) / 2), y, 0.45f, col, 0); y += 16; n = 0;
        if (*p == '\n') p++;
        else if (!wl) break;
    }
}

/* the opening: the picture fades in and out above, the words come and go below it */
static void draw_intro_top(C2D_TextBuf tb, int page, int words, int dark, int t, u32 white) {
    const IntroPage *p = &intro_pages[page];
    const u32 BLK = C2D_Color32(0, 0, 0, 255);
    C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, BLK);
    if (p->art == 1) {
        draw_ref(r_konbini, (t / 2) % 195 < 15 ? (t / 2) % 195 / 5 : 0, 0, 0, 0.1f);      /* she blinks now and then */
        draw_ref(r_tv, (int)(tick / 10), (408 - 96) * 400.0f / 448, (29 - 26) * 180.0f / 201, 0.2f);
    } else if (p->art == 2) draw_ref(r_barintro, (int)(tick / 10), 0, 0, 0.1f);
    else if (p->art == 0) draw_ref(r_introcity, 0, 0, 0, 0.1f);
    if (dark > 0 && p->art != 3) C2D_DrawRectSolid(0, 0, 0.3f, 400, 180, C2D_Color32(0, 0, 0, dark * 255 / 10));
    if (words && p->text < 16 && intro_txt[p->text]) draw_text(tb, intro_txt[p->text], page ? (lang ? 10 : 50) : 110, page ? 186 : 208, 0.42f, white, lang ? 380 : 300);
}

/* ------------------------------------------------------------------ save / load screen (bottom screen) */
static void sv_refresh(int page) {
    for (int i = 0; i < SAVE_PER_PAGE; i++) save_info(SAVE_DIR, page * SAVE_PER_PAGE + i, &sv_info[page * SAVE_PER_PAGE + i]);
}
/* Phone geometry (0.8 of the game's 199x260 screen, centred on the bottom screen). All offsets come from
 * the game's sprite origins and from measurements of its PC screen. */
#define PH_OX 160.0f                      /* the phone sprites' origin point = centre of the phone screen */
#define PH_OY 110.0f
#define PH_ROW_X 85.0f                    /* left edge of a slot row (row sprite is 151 px wide) */
#define PH_ROW_W 151
#define PH_ROW_H 35
#define PH_TAB_X 85.2f
#define PH_TAB_Y 194.0f
#define PH_TAB_W 25.2f
#define PH_TAB_H 18
#define PH_NAV_Y 216.0f
static float ph_row_cy(int i) { return PH_OY + (-70 + 49 * i) * 0.8f; }              /* centre of slot row i */

static void draw_save_screen(C2D_TextBuf tb, int state, int page, int sel, const char *msg, u32 gold, u32 white) {
    const u32 BLUE = C2D_Color32(8, 136, 255, 255), ORANGE = C2D_Color32(255, 185, 49, 255), BLACK = C2D_Color32(0, 0, 0, 255);
    (void)gold;
    C2D_DrawRectSolid(78, 3, 0.1f, 165, 236, white);                                    /* phone frame */
    C2D_DrawRectSolid(81, 6, 0.12f, 159, 208, BLUE);                                    /* screen */
    C2D_DrawRectSolid(81, 214, 0.12f, 159, 22, BLACK);                                  /* navigation strip */
    draw_ref(r_ret, 0, 80, PH_NAV_Y, 0.3f);
    draw_ref(r_homebtn, 0, 133, PH_NAV_Y, 0.3f);
    if (state == 0) {
        draw_ref(r_sintro, 0, PH_OX, PH_OY, 0.2f);
        draw_ref(sel == 0 ? r_shover : r_lhover, 0, PH_OX, PH_OY, 0.25f);                /* the orange SAVE / LOAD text of the hovered choice */
    } else if (state == 1 || state == 2) {
        draw_ref(state == 1 ? r_spage : r_lpage, 0, PH_OX, PH_OY, 0.2f);
        for (int i = 0; i < SAVE_PER_PAGE; i++) {
            const SaveInfo *si = &sv_info[page * SAVE_PER_PAGE + i];
            float cy = ph_row_cy(i);
            draw_ref(r_sslot, 0, PH_OX, cy, 0.22f);
            if (i == sel) {                                                             /* selection outline */
                C2D_DrawRectSolid(PH_ROW_X - 1, cy - 18, 0.23f, PH_ROW_W + 2, 2, ORANGE);
                C2D_DrawRectSolid(PH_ROW_X - 1, cy + 16, 0.23f, PH_ROW_W + 2, 2, ORANGE);
            }
            char t[80], st[32];
            slot_title(si, t, sizeof t); save_stamp(si->when, st, sizeof st);
            draw_text(tb, t, PH_ROW_X + 6, cy - 16, 0.4f, white, 0);
            if (si->valid) draw_text(tb, st, PH_ROW_X + 34, cy + 1, 0.34f, white, 0);
        }
        for (int i = 0; i < SAVE_PAGES; i++) {
            float x = PH_TAB_X + i * PH_TAB_W;
            C2D_DrawRectSolid(x, PH_TAB_Y, 0.22f, PH_TAB_W - 1, PH_TAB_H, i == page ? ORANGE : white);
            char n[12]; snprintf(n, sizeof n, "%d", i + 1);
            draw_text(tb, n, x + 9, PH_TAB_Y + 2, 0.42f, i == page ? white : BLUE, 0);
        }
    } else {
        C2D_DrawRectSolid(81, 6, 0.2f, 159, 208, BLUE);
        draw_text(tb, msg, 90, 80, 0.45f, white, 140);
    }
}

/* ------------------------------------------------------------------ apartment hub */
#define HUB_X 81.0f                                  /* the phone screen's top-left on the bottom screen (same as the Life Backup phone) */
#define HUB_Y 6.0f
typedef struct { float x, y, w, h; } FRect;
static const FRect HT_AE = { 84.2f, 55.6f, 75, 41 }, HT_MUSIC = { 160, 55.6f, 75, 41 }, HT_SAVE = { 85, 98, 151, 41 },
                   HT_FORUM = { 84.2f, 13.2f, 38, 41 }, HT_CAMO = { 84.2f, 140.4f, 75, 41 }, HT_BLOG = { 160, 140.4f, 75, 41 };   /* app tiles on the home screen */
static const FRect HB_WORK = { 246, 10, 70, 60 }, HB_SHOP = { 246, 76, 70, 30 }, HB_SET = { 246, 112, 70, 30 }, HB_EXIT = { 246, 148, 70, 30 }, HB_CRT = { 4, 10, 70, 30 }, CRT_YES = { 92, 130, 64, 34 }, CRT_NO = { 166, 130, 64, 34 };
static int in_frect(const FRect *r, int px, int py) { return px >= r->x && px < r->x + r->w && py >= r->y && py < r->y + r->h; }
static void draw_tl(SprRef r, float x, float y, float z) {      /* a sprite with its top-left corner at (x, y) */
    if (r.first < 0) return;
    const Spr *sp = &sprs[r.first];
    draw_ref(r, 0, x - sp->ox, y - sp->oy, z);
}
static const char *hub_date(int day) { return day >= 1 && day <= 20 && dates[day][0] ? dates[day] : ""; }

/* ---- the game on the CRT console */
static Shmup sm; static int shmup_ok, sm_pause, crt_ask, crt_t;   /* crt_ask: the question is up; crt_t: the dark curtain over the room, 1-18 closing, -18 to -1 opening */
static SprRef r_jl[14];
enum { JL_BG, JL_PLAYER, JL_SHOT, JL_BALL, JL_EFLASH, JL_HIT, JL_BOSS, JL_BFLASH, JL_BOOM, JL_BOOML, JL_HEART, JL_PINK, JL_DARK, JL_TILE };
static SprRef r_jenemy, r_jtitle, r_jlost;
static void shmup_refs(void) {
    static const char *const N[14] = { "bg", "player", "shot", "ball", "eflash", "hit", "boss", "bossflash", "boom", "boomleft", "heart", "pink", "dark", "tile" };
    for (int i = 0; i < 14; i++) { char n[24]; snprintf(n, sizeof n, "jl_%s", N[i]); r_jl[i] = spr_ref(n); }
    r_jenemy = spr_ref("jl_enemy"); r_jtitle = spr_ref("jl_title"); r_jlost = spr_ref("jl_lost");
}
/* the console wants its cartridges and electricity */
static int crt_ready(void) { return shmup_ok && have_flag("shop_crt") && have_flag("shop_carts") && !(hub_day >= 12 && !(bills & 2)); }
static const char *const SM_SFX[7] = { "bullet_sound", "explosion2", "hurt", "itai1", "itai2", "uah_eco", "sound3" };      /* in the order of the SHS_ bits */
static void shmup_open(void) { sheets_load("jul"); if (audio_on) for (int i = 0; i < 7; i++) audio_preload(SM_SFX[i]); }
static void shmup_close(void) { sheets_free("jul"); if (audio_on) for (int i = 0; i < 7; i++) audio_forget(SM_SFX[i]); }
/* 480x320 of the game's screen are 360x240 here, with a black edge on both sides */
#define JX(gx) ((float)(int)(20 + ((gx) - 80) * 0.75f + 100) - 100)
#define JY(gy) ((float)(int)(((gy) - 20) * 0.75f + 100) - 100)
static void draw_curtain(SprRef r, int half) {                    /* half steps, see Shmup.curtain */
    if (!half) return;
    int f = (half > 0 ? 18 - half : half + 18) / 2;
    if (f > 9) f = 9;
    for (int y = -15; y < 240; y += 24) for (int x = -16; x < 400; x += 24) draw_ref(r, f, (float)x, (float)y, 0.97f);
}
static void draw_edged(C2D_TextBuf tb, const char *s, float y, u32 c) {      /* in the middle, with a dark edge as on the title picture */
    float x = 200 - (float)(int)(text_width(s) / 2), was = text_z;
    for (int i = 0; i < 4; i++) { text_z = 0.5f; draw_text(tb, s, x + (i == 0) - (i == 1), y + (i == 2) - (i == 3), 0.4f, C2D_Color32(24, 20, 48, 255), 0); }
    text_z = 0.55f; draw_text(tb, s, x, y, 0.4f, c, 0); text_z = was;
}
static void draw_shmup_top(C2D_TextBuf tb, u32 white) {
    const u32 BLACK = C2D_Color32(0, 0, 0, 255);
    int t = sm.t;
    C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, BLACK);
    if (sm.state == SHMUP_TITLE) {
        int o = t * 3 / 4 % 27;
        for (int y = o - 27; y < 240; y += 27) for (int x = 20 - o; x < 380; x += 27) draw_ref(r_jl[JL_TILE], 0, (float)x, (float)y, 0.1f);
        draw_ref(r_jtitle, 0, 20, 0, 0.3f);
        draw_edged(tb, T("PRESS A BUTTON!"), 160, white);
        draw_edged(tb, T("A TO SHOOT / +PAD TO MOVE"), 200, white);
        draw_edged(tb, "\xC2\xA9" "2069 sukeban games", 226, white);
    } else if (sm.state == SHMUP_OVER) {
        char s[180]; snprintf(s, sizeof s, "%s (A)   %s (B)", sm.word[1], sm.word[2]);
        draw_ref(r_jlost, 0, 20, 0, 0.1f); draw_ref(r_jlost, 1, 20, 0, 0.12f);
        draw_text(tb, s, 200 - (float)(int)(text_width(s) / 2), 184, 0.4f, white, 0);
        return;
    } else {
        static const int V[4] = { 2, 1, 4, 5 };                   /* clouds, stars, far trees, near trees */
        for (int i = 0; i < 4; i++) for (int x = -40 - t * V[i] * 3 / 4 % 480; x < 400; x += 480) draw_ref(r_jl[JL_BG], i, (float)x, 0, 0.1f + 0.01f * (float)i);
        float dark = shmup_dark(&sm);
        if (dark > 0) C2D_DrawRectSolid(0, 0, 0.2f, 400, 240, C2D_Color32(0, 0, 0, (int)(dark * 255)));
        if (sm.text) {                                            /* pink and blue in turn, and white over it */
            int k = sm.won_t % 40; float b = (k < 20 ? k : 40 - k) / 20.0f, x = 200 - (float)(int)text_width(sm.word[3]), was = text_z;
            text_z = 0.25f; draw_text(tb, sm.word[3], x, 142, 0.7f, C2D_Color32((int)(255 * (1 - b)), (int)(85 + 170 * b), (int)(225 + 3 * b), 255), 0);
            text_z = 0.26f; draw_text(tb, sm.word[3], x + 4, 146, 0.7f, white, 0); text_z = was;
        }
        if (sm.alive) draw_ref(r_jl[JL_PLAYER], t / 5, JX(sm.x), JY(sm.y), 0.3f);
        for (int i = 0; i < sm.nfoe; i++) {
            const ShmupFoe *f = &sm.foe[i];
            if (!f->alive || f->x > 600) continue;
            SprRef r = f->flash ? r_jl[JL_EFLASH] : r_jenemy;
            if (!f->flash) { r.first += f->kind; r.count = 1; }
            draw_ref_rot(r, JX(f->x), JY(f->y), 0.4f, (float)(t % 72) * 5 * 0.01745329f);
        }
        if (sm.boss.alive && sm.boss.x < 600) draw_ref(r_jl[sm.boss.flash ? JL_BFLASH : JL_BOSS], sm.boss.flash ? 0 : sm.boss.count < 11 ? (int)sm.boss.count : 11, JX(sm.boss.x), JY(sm.boss.y), 0.42f);
        for (int i = 0; i < SHMUP_SHOTS; i++) if (sm.shot[i].alive) draw_ref(r_jl[JL_SHOT], t, JX(sm.shot[i].x), JY(sm.shot[i].y), 0.45f);
        for (int i = 0; i < SHMUP_BALLS; i++) if (sm.ball[i].alive && sm.ball[i].x < 600) draw_ref(r_jl[JL_BALL], t * 3 / 2, JX(sm.ball[i].x), JY(sm.ball[i].y), 0.5f);
        for (int i = 0; i < SHMUP_FX; i++) if (sm.fx[i].alive) {
            const ShmupFx *e = &sm.fx[i];
            draw_ref(r_jl[e->kind == SHF_HIT ? JL_HIT : e->kind == SHF_BOOM ? JL_BOOM : JL_BOOML], e->kind == SHF_HIT ? e->age / 5 : e->age * 3 / 10, JX(e->x), JY(e->y), 0.55f);
        }
        for (int i = 0; i < 3; i++) draw_ref_a(r_jl[JL_HEART], 0, JX(107 + 34 * i), JY(42), 0.85f, sm.hp > i ? 1.0f : 0.3f);
        if (sm_pause) {
            C2D_DrawRectSolid(20, 0, 0.88f, 360, 240, C2D_Color32(0, 0, 0, 150));      /* not over the edges: they are drawn later and lie lower */
            draw_text(tb, T("PAUSE"), 200 - (float)(int)text_width(T("PAUSE")), 108, 0.7f, white, 0);
        }
    }
    C2D_DrawRectSolid(0, 0, 0.8f, 20, 240, BLACK); C2D_DrawRectSolid(380, 0, 0.8f, 20, 240, BLACK);
    draw_curtain(r_jl[JL_PINK], sm.curtain);
}
static void draw_shmup_bottom(C2D_TextBuf tb, u32 white, u32 dim) {
    static const char *const L[4] = { "+Pad / Circle Pad: move", "A or X: shoot (hold)", "L or R: move slowly (hold)", "START: pause" };
    C2D_DrawRectSolid(0, 0, 0.05f, 320, 240, C2D_Color32(0, 0, 0, 255));
    for (int i = 0; i < 4; i++) draw_text(tb, T(L[i]), 60, 66 + 22 * (float)i, 0.42f, white, 0);
    const char *b = sm.state != SHMUP_PLAY || sm_pause ? T("B: back to the room") : "";
    draw_text(tb, b, 60, 172, 0.42f, dim, 0);
}

static C2D_SpriteSheet wall_sheet; static int wall_now = -1;     /* only the wallpaper in use is in memory */
static int room_t;
static C2D_SpriteSheet page_sheet(const char *name) {            /* a single picture: the translated one where there is one */
    char p[64]; C2D_SpriteSheet s = NULL;
    if (lang) { snprintf(p, sizeof p, "romfs:/gfx/%sr.t3x", name); s = C2D_SpriteSheetLoad(p); }
    if (!s) { snprintf(p, sizeof p, "romfs:/gfx/%s.t3x", name); s = C2D_SpriteSheetLoad(p); }
    return s;
}
static void wall_sync(int want) {                                /* want: wallpaper number, -1 = the room is not shown */
    int id = want < 0 ? -1 : want + CAMO_WALLS * lang;
    if (id == wall_now) return;
    if (wall_sheet) C2D_SpriteSheetFree(wall_sheet);
    wall_sheet = NULL; wall_now = id;
    if (want >= 0) { char n[16]; snprintf(n, sizeof n, "wall%d", want); wall_sheet = page_sheet(n); }
}

static void draw_hub_top(C2D_TextBuf tb, const char *hint, u32 white, u32 dim) {
    (void)dim;
    stretch_begin(0, 0, 276, 187);                                 /* the room fills the screen */
    draw_ref(r_hroom, 0, 0, 0, 0.2f);
    if (hub_day > 7 && hub_day != 10) draw_ref(r_hoodie, 0, 0, 0, 0.201f);                 /* colder days */
    int t = room_t++, b = t % 210 / 4, c = t % 170 / 7;
    draw_ref(r_blink, b < 3 ? b : 0, 142, 127, 0.202f);
    if (wall_sheet) C2D_DrawImageAt(C2D_SpriteSheetGetImage(wall_sheet, 0), 0, 21, 0.203f, NULL, 1.0f, 1.0f);
    draw_ref(r_shadows, 0, 0, 0, 0.204f);
    draw_ref(r_cover, camo.table, 0, 21, 0.205f);
    draw_ref(r_cat, c < 6 ? c : 0, 97, 137, 0.206f);
    draw_ref(r_clothes, 0, 0, 21, 0.207f);
    for (int i = 0; i < shop.nlayers; i++) if (shop_owns(&shop, owned, shop.layer[i].flag)) draw_ref(r_layer[i], 0, 0, 21, 0.21f + 0.001f * i);   /* bought decorations */
    if (hub_day >= 12 && !(bills & 2)) draw_ref(r_dark, 0, 3, 32, 0.24f);                   /* the electricity was not paid */
    if (hub_day >= 2) draw_ref(r_shopsign, 0, 0, 0, 0.245f);
    stretch_end();
    if (hint[0]) { shade(188, 52); draw_text(tb, hint, 8, 191, 0.36f, white, 384); }
    char f[96]; if (!popup_open) { snprintf(f, sizeof f, "%s%d", str_funds, funds);            /* the day's notice covers it */
    C2D_DrawRectSolid(286, 27, 0.8f, 112, 14, C2D_Color32(0, 0, 0, 190));                   /* under the two signs */
    draw_text(tb, f, 292, 28, 0.38f, white, 0); }
    draw_curtain(r_jl[JL_DARK], crt_t);
}

static const FRect *const HT_ALL[6] = { &HT_FORUM, &HT_AE, &HT_MUSIC, &HT_SAVE, &HT_CAMO, &HT_BLOG };
static int ph_sel = -1;                                          /* the tile picked with the D-pad */
static void ph_move(u32 down) {
    static const signed char DN[6] = { 1, 3, 3, 4, 4, 5 }, UP[6] = { 0, 0, 0, 1, 3, 3 }, LR[6] = { 0, 2, 1, 3, 5, 4 };
    if (!(down & (KEY_DDOWN | KEY_DUP | KEY_DLEFT | KEY_DRIGHT))) return;
    if (ph_sel < 0) ph_sel = 1;
    else ph_sel = (down & KEY_DDOWN ? DN : down & KEY_DUP ? UP : LR)[ph_sel];
    audio_sfx("mouse_hover");
}
static void outline(float x, float y, float w, float h, float z, u32 c) {
    C2D_DrawRectSolid(x, y, z, w, 2, c); C2D_DrawRectSolid(x, y + h - 2, z, w, 2, c);
    C2D_DrawRectSolid(x, y, z, 2, h, c); C2D_DrawRectSolid(x + w - 2, y, z, 2, h, c);
}

/* ---- the two music players: the phone's, and the small one the bar has once the jukebox was set */
static SprRef r_mhome, r_mnext, r_mback, r_mpause, r_mloop, r_mshuf, r_msmall, r_msmallp, r_msloop, r_msshuf, r_mload;
static void music_refs(void) {
    r_mhome = spr_ref("musichome_spr"); r_mnext = spr_ref("nextmusic_spr"); r_mback = spr_ref("backmusic_spr"); r_mpause = spr_ref("pause_spr");
    r_mloop = spr_ref("loop_spr"); r_mshuf = spr_ref("shuffle_spr"); r_msmall = spr_ref("small_jukebox_spr"); r_msmallp = spr_ref("small_jukebox_pause_spr");
    r_msloop = spr_ref("loop_small_spr"); r_msshuf = spr_ref("shuffle_small_spr"); r_mload = spr_ref("previewload_spr");
}
enum { MB_BACK, MB_PLAY, MB_NEXT, MB_SHUFFLE, MB_LOOP, MB_N };    /* the buttons from left to right */
static const char *mus_list[96]; static int mus_n;              /* the songs the phone can play: those of the jukebox that are unlocked */
static int mus_page, mus_row, mus_btn, mus_ring_t, mus_ring_row, mus_flash, mus_flash_t;      /* mus_row: 0 = the buttons, 1-5 = the songs */
static int juke_small, juke_btn;                                 /* the bar's small player is open */
static void music_button(int b, int round) {
    AudioCore *ac = audio_core();
    if (b == MB_PLAY) { if (ac->cur) ac_set_paused(ac, !ac->paused); }
    else if (b == MB_BACK || b == MB_NEXT) { ac_step(ac, b == MB_NEXT ? 1 : -1, round); mus_flash = b; mus_flash_t = 14; }
    else if (b == MB_SHUFFLE) { ac->shuffle = !ac->shuffle; ac->repeat = 0; }
    else if (b == MB_LOOP) { ac->repeat = !ac->repeat; ac->shuffle = 0; }
}
static const char *music_title(void) {                           /* of the list's song that plays or waits */
    if (!audio_on) return "";
    AudioCore *ac = audio_core();
    int i = ac->held.m ? ac->held.index : ac->index;
    return i >= 0 && i < ac->nlist ? track_title(ac->list[i]) : "";
}
static void music_open_app(void) {                               /* the room's music stops; the song is chosen by hand */
    sheets_load("mus");
    mus_page = mus_row = mus_ring_t = mus_flash_t = 0; mus_btn = MB_PLAY; mus_n = 0;
    for (int i = 0; i < jb_n && mus_n < 96; i++) if (song_ok(tracks[jb_idx[i]].name)) mus_list[mus_n++] = tracks[jb_idx[i]].name;
    if (!audio_on) return;
    AudioCore *ac = audio_core();
    ac_stop(ac); bgm_now = NULL; ac->repeat = ac->shuffle = 0;
    ac_set_list(ac, mus_list, mus_n);
}
static void music_close_app(void) {
    sheets_free("mus");
    if (!audio_on) return;
    AudioCore *ac = audio_core();
    ac_stop(ac); ac->repeat = ac->shuffle = 0;
}
#define MUS_Y(r_) (78.0f + 24.0f * (float)(r_))                   /* the middle of a song's line */
static const short MB_END[2][MB_N] = { { 49, 75, 112, 152, 199 }, { 40, 63, 101, 140, 188 } };      /* where the buttons' areas end on the pictures: phone, bar */
static int music_input(u32 down, int px, int py) {               /* the phone's player; 1 = back to the phone */
    int pages = (jb_n + 4) / 5, touched = (down & KEY_TOUCH) != 0, play = -1, press = -1, row0 = mus_row, page0 = mus_page;
    if (mus_ring_t) mus_ring_t--;
    if (mus_flash_t) mus_flash_t--;
    if ((down & KEY_B) || (touched && py >= (int)PH_NAV_Y && px >= 78 && px < 243)) return 1;
    #define MUS_ROWS (jb_n - mus_page * 5 < 5 ? jb_n - mus_page * 5 : 5)
    int turn = (down & KEY_R) ? 1 : (down & KEY_L) ? -1 : 0;
    if (down & KEY_DDOWN) mus_row = mus_row < MUS_ROWS ? mus_row + 1 : mus_row;
    if (down & KEY_DUP) mus_row = mus_row > 0 ? mus_row - 1 : 0;
    if (mus_row == 0) { if ((down & KEY_DRIGHT) && mus_btn < MB_N - 1) mus_btn++; if ((down & KEY_DLEFT) && mus_btn > 0) mus_btn--; }
    else if (down & KEY_DRIGHT) turn = 1; else if (down & KEY_DLEFT) turn = -1;
    if (down & KEY_A) { if (mus_row) play = mus_row - 1; else press = mus_btn; }
    if (touched && px >= (int)HUB_X && px < 240) {
        int x = (int)((px - HUB_X) / 0.8f), y = (int)((py - HUB_Y) / 0.8f);
        if (y >= 14 && y < 52) { press = 0; while (press < MB_N - 1 && x >= MB_END[0][press]) press++; mus_row = 0; mus_btn = press; }
        else if (py >= 66 && py < 186) { int r = (py - 66) / 24; if (r < MUS_ROWS) { play = r; mus_row = r + 1; } }
        else if (py >= 186 && py < 214) turn = px < 134 ? -1 : px >= 187 ? 1 : 0;
    }
    if (turn) { if (mus_page + turn >= 0 && mus_page + turn < pages) { mus_page += turn; audio_sfx("buttonclick"); } else audio_sfx("buttonnoclick"); }
    if (mus_row > MUS_ROWS) mus_row = MUS_ROWS;
    if (mus_row != row0 && mus_page == page0 && !touched) audio_sfx("mouse_hover");
    if (play >= 0) {
        const char *name = tracks[jb_idx[mus_page * 5 + play]].name;
        mus_ring_t = 20; mus_ring_row = play;
        if (!song_ok(name)) audio_sfx("buttonnoclick");
        else if (audio_on) for (int i = 0; i < mus_n; i++) if (mus_list[i] == name) ac_play_index(audio_core(), i);
    }
    if (press >= 0 && audio_on) music_button(press, 0);
    return 0;
}
static void draw_middle(C2D_TextBuf tb, const char *s, float cx, float y, float sz, u32 c) { draw_text(tb, s, (float)(int)(cx - text_width(s) / 2), y, sz, c, 0); }
static void draw_music_bottom(C2D_TextBuf tb, u32 white, u32 dim) {
    const u32 BLACK = C2D_Color32(0, 0, 0, 255), BLUE = C2D_Color32(61, 132, 208, 255), ORANGE = C2D_Color32(255, 185, 49, 255);
    C2D_DrawRectSolid(78, 3, 0.1f, 165, 236, white);
    C2D_DrawRectSolid(HUB_X, HUB_Y, 0.12f, 159, 208, BLACK);
    C2D_DrawRectSolid(HUB_X, 214, 0.12f, 159, 22, BLACK);
    draw_ref(r_ret, 0, 80, PH_NAV_Y, 0.3f); draw_ref(r_homebtn, 0, 133, PH_NAV_Y, 0.3f);
    draw_ref(r_mhome, 0, PH_OX, PH_OY, 0.2f);
    if (audio_on) {
        const AudioCore *ac = audio_core();
        if (ac->cur && !ac->paused) draw_ref(r_mpause, 0, PH_OX, PH_OY, 0.22f);
        if (ac->shuffle) draw_ref(r_mshuf, 0, PH_OX, PH_OY, 0.22f);
        if (ac->repeat) draw_ref(r_mloop, 0, PH_OX, PH_OY, 0.22f);
        if (mus_flash_t) draw_ref(mus_flash == MB_NEXT ? r_mnext : r_mback, 0, PH_OX, PH_OY, 0.22f);
    }
    if (mus_row == 0) { float a = HUB_X + 0.8f * (mus_btn ? MB_END[0][mus_btn - 1] : 12) + 1, b = HUB_X + 0.8f * (mus_btn == MB_LOOP ? 190 : MB_END[0][mus_btn]) - 1; C2D_DrawRectSolid(a, 46, 0.24f, b - a, 2, ORANGE); }
    char t[64];
    jb_trim(music_title(), t, sizeof t, 24); draw_middle(tb, t, 160, 49, 0.34f, white);
    for (int i = 0; i < 5 && mus_page * 5 + i < jb_n; i++) {
        const Track *k = &tracks[jb_idx[mus_page * 5 + i]];
        float y = MUS_Y(i) - 10;
        C2D_DrawRectSolid(84, y, 0.2f, 153, 20, mus_row == i + 1 ? ORANGE : BLUE); C2D_DrawRectSolid(85, y + 1, 0.21f, 151, 18, BLACK);
        jb_trim(song_ok(k->name) ? k->title : "???", t, sizeof t, 24);
        draw_middle(tb, t, 160, y + 5, 0.34f, white);
        if (mus_ring_t && mus_ring_row == i) { float g = (float)(20 - mus_ring_t) / 3; int w = 255 * mus_ring_t / 20; outline(84 - g, y - g, 153 + 2 * g, 20 + 2 * g, 0.4f, C2D_Color32(255, 255, 255, w)); }
    }
    snprintf(t, sizeof t, "%d/%d", mus_page + 1, (jb_n + 4) / 5);
    draw_middle(tb, t, 160, 196, 0.4f, white);
    draw_text(tb, "<", 106, 193, 0.5f, mus_page > 0 ? white : dim, 0); draw_text(tb, ">", 208, 193, 0.5f, (mus_page + 1) * 5 < jb_n ? white : dim, 0);
    draw_text(tb, T("A: play\nL/R: page\nB: back"), 248, 60, 0.34f, dim, 70);
}
/* the bar's */
#define JS_X 66
#define JS_Y 62
static int juke_ready(void) { return juke_on && !bgm_now && bar.day != 0 && bar.day != 19 && pl_count(&plist) > 0; }
static void small_open(int on) {
    if (on == juke_small) return;
    juke_small = on; juke_btn = MB_PLAY; mus_flash_t = 0;
    if (on) { sheets_load("mus"); audio_sfx("mixdone"); } else { sheets_free("mus"); audio_sfx("cancel_sound"); }
}
static void small_input(u32 down, int px, int py) {
    int press = -1;
    if (mus_flash_t) mus_flash_t--;
    if ((down & KEY_DRIGHT) && juke_btn < MB_N - 1) { juke_btn++; audio_sfx("mouse_hover"); }
    if ((down & KEY_DLEFT) && juke_btn > 0) { juke_btn--; audio_sfx("mouse_hover"); }
    if (down & KEY_A) press = juke_btn;
    if (down & KEY_TOUCH) {
        int x = px - JS_X, y = py - JS_Y;
        if (x < 0 || x >= 188 || y < 0 || y >= 78) { small_open(0); return; }       /* a touch beside it closes it */
        if (y >= 14 && y < 48) { press = 0; while (press < MB_N - 1 && x >= MB_END[1][press]) press++; juke_btn = press; }
    }
    if (down & (KEY_B | KEY_Y)) { small_open(0); return; }
    if (press >= 0 && audio_on) music_button(press, 1);
}
static void draw_note(float x, float y, float z, u32 c) {        /* a small pair of notes */
    C2D_DrawRectSolid(x, y + 7, z, 4, 3, c); C2D_DrawRectSolid(x + 7, y + 6, z, 4, 3, c);
    C2D_DrawRectSolid(x + 3, y, z, 1, 8, c); C2D_DrawRectSolid(x + 10, y - 1, z, 1, 8, c); C2D_DrawRectSolid(x + 3, y - 1, z, 8, 2, c);
}
static void draw_small_player(C2D_TextBuf tb, u32 white) {
    const u32 ORANGE = C2D_Color32(255, 185, 49, 255), BLACK = C2D_Color32(0, 0, 0, 255);
    if (!juke_small) {                                           /* the button at the edge */
        C2D_DrawRectSolid(299, 62, 0.5f, 21, 40, C2D_Color32(40, 76, 255, 255)); C2D_DrawRectSolid(301, 64, 0.51f, 19, 36, BLACK);
        draw_note(305, 70, 0.52f, white); draw_text(tb, "Y", 307, 86, 0.34f, white, 0);
        return;
    }
    const AudioCore *ac = audio_core();
    float was = text_z;
    C2D_DrawRectSolid(JS_X - 2, JS_Y - 2, 0.91f, 192, 82, BLACK);
    draw_ref(audio_on && ac->cur && !ac->paused ? r_msmallp : r_msmall, 0, JS_X, JS_Y, 0.92f);
    if (audio_on && ac->shuffle) draw_ref(r_msshuf, 0, JS_X, JS_Y, 0.93f);
    if (audio_on && ac->repeat) draw_ref(r_msloop, 0, JS_X, JS_Y, 0.93f);
    int a = juke_btn ? MB_END[1][juke_btn - 1] + 2 : 5, b = juke_btn == MB_LOOP ? 178 : MB_END[1][juke_btn] - 2;
    C2D_DrawRectSolid((float)(JS_X + a), JS_Y + 43, 0.94f, (float)(b - a), 2, ORANGE);
    char t[64]; jb_trim(music_title(), t, sizeof t, 28);
    text_z = 0.95f;
    draw_text(tb, t, JS_X + 7, JS_Y + 48, 0.36f, white, 0);
    draw_text(tb, T("+Pad, A: press    B: close"), JS_X + 7, JS_Y + 66, 0.32f, white, 0);
    text_z = was;
}
/* a song of the jukebox's list can be heard before it is put into a slot: it starts when the choice has rested on it for two and a half seconds */
#define PREVIEW_WAIT 150
static int prev_row = -1, prev_t, prev_on;
static void preview_stop(void) { if (prev_on && audio_on) ac_preview_end(audio_core()); prev_on = 0; prev_t = 0; prev_row = -1; }
static void preview_run(int touched_list) {                      /* touched_list: 1 = a song was picked, -1 = something else was */
    int row = jb_page * 5 + jb_sel;
    if (touched_list < 0 || (prev_row >= 0 && row != prev_row)) preview_stop();
    if (touched_list > 0 && row != prev_row && row < jb_n && song_ok(tracks[jb_idx[row]].name)) { prev_row = row; prev_t = 0; }
    if (prev_row < 0 || prev_on) return;
    if (++prev_t >= PREVIEW_WAIT) { prev_on = 1; if (audio_on) { VA11_BGM_TRACE("(to listen)"); ac_preview(audio_core(), tracks[jb_idx[prev_row]].name); } }
}

static void draw_hub_bottom(C2D_TextBuf tb, int day, u32 white, u32 dim) {
    const u32 BLACK = C2D_Color32(0, 0, 0, 255), CRIMSON = C2D_Color32(165, 0, 63, 255), BTN = C2D_Color32(40, 100, 210, 255), ORANGE = C2D_Color32(255, 185, 49, 255);
    C2D_DrawRectSolid(78, 3, 0.1f, 165, 236, white);                                        /* phone frame */
    C2D_DrawRectSolid(HUB_X, 214, 0.12f, 159, 22, BLACK);                                   /* navigation strip */
    draw_ref(r_ret, 0, 80, PH_NAV_Y, 0.3f);
    draw_ref(r_homebtn, 0, 133, PH_NAV_Y, 0.3f);
    if (phone_state == 0) {                                                                 /* lock screen */
        draw_tl(r_wallp, HUB_X, HUB_Y, 0.2f);
        draw_text(tb, hub_date(day), HUB_X + 7, HUB_Y + 4, 0.5f, white, 0);
        draw_text(tb, str_welcome, HUB_X + 7, HUB_Y + 20, 0.5f, white, 0);
        draw_ref(r_lock, 0, 157, 166, 0.3f);
    } else {                                                                                /* home screen with its app tiles */
        C2D_DrawRectSolid(HUB_X, HUB_Y, 0.12f, 159, 208, CRIMSON);
        unsigned open = apps_open_on(day);
        draw_tl(!(open & APP_FORUM) ? r_addsm : app_news & APP_FORUM ? r_dualert : r_duicon, HT_FORUM.x, HT_FORUM.y, 0.2f);
        draw_tl(r_clock, 122.6f, 13.2f, 0.2f);
        draw_text(tb, hub_date(day), 128, 15, 0.36f, white, 0);
        draw_text(tb, str_welcome, 128, 29, 0.36f, white, 0);
        draw_tl(app_news & APP_NEWS ? r_aealert : r_aeicon, HT_AE.x, HT_AE.y, 0.2f);
        draw_tl(r_musicic, HT_MUSIC.x, HT_MUSIC.y, 0.2f);
        draw_tl(r_saveic, HT_SAVE.x, HT_SAVE.y, 0.2f);
        draw_tl(open & APP_CAMO ? r_ncicon : r_addbig, HT_CAMO.x, HT_CAMO.y, 0.2f);
        draw_tl(!(open & APP_BLOG) ? r_addbig : app_news & APP_BLOG ? r_mkalert : r_mkicon, HT_BLOG.x, HT_BLOG.y, 0.2f);
        if (ph_sel >= 0) outline(HT_ALL[ph_sel]->x - 2, HT_ALL[ph_sel]->y - 2, HT_ALL[ph_sel]->w + 4, HT_ALL[ph_sel]->h + 4, 0.3f, ORANGE);
    }
    const struct { const FRect *r; const char *t; u32 c; } bt[4] = { { &HB_WORK, "Go to\nwork >", ORANGE }, { &HB_SHOP, "Shop", BTN }, { &HB_SET, "Settings", BTN }, { &HB_EXIT, "Exit", BTN } };
    for (int i = 0; i < 4; i++) {
        if (i == 1 && day < 2) continue;                                                    /* the shop opens on day 2 */
        C2D_DrawRectSolid(bt[i].r->x, bt[i].r->y, 0.2f, bt[i].r->w, bt[i].r->h, bt[i].c);
        C2D_DrawRectSolid(bt[i].r->x + 2, bt[i].r->y + 2, 0.22f, bt[i].r->w - 4, bt[i].r->h - 4, BLACK);
        draw_text(tb, T(bt[i].t), bt[i].r->x + 6, bt[i].r->y + (i == 0 ? 14 : 7), 0.42f, i == 0 ? ORANGE : white, 0);
    }
    if (crt_ready()) {
        C2D_DrawRectSolid(HB_CRT.x, HB_CRT.y, 0.2f, HB_CRT.w, HB_CRT.h, BTN); C2D_DrawRectSolid(HB_CRT.x + 2, HB_CRT.y + 2, 0.22f, HB_CRT.w - 4, HB_CRT.h - 4, BLACK);
        draw_text(tb, T("Console"), HB_CRT.x + 6, HB_CRT.y + 9, 0.42f, white, 0);
        draw_text(tb, "SELECT", HB_CRT.x + 6, HB_CRT.y + 34, 0.36f, dim, 0);
    }
    if (crt_ask) {                                                                          /* the console's question */
        float was = text_z;
        C2D_DrawRectSolid(80, 74, 0.92f, 162, 98, white); C2D_DrawRectSolid(82, 76, 0.925f, 158, 94, BLACK);
        C2D_DrawRectSolid(CRT_YES.x, CRT_YES.y, 0.93f, CRT_YES.w, CRT_YES.h, C2D_Color32(120, 70, 20, 255)); C2D_DrawRectSolid(CRT_NO.x, CRT_NO.y, 0.93f, CRT_NO.w, CRT_NO.h, C2D_Color32(40, 28, 70, 255));
        char s[96]; text_z = 0.95f;
        draw_text(tb, sm.word[0], 90, 84, 0.42f, white, 146);
        snprintf(s, sizeof s, "%s (A)", sm.word[1]); draw_text(tb, s, CRT_YES.x + (float)(int)((CRT_YES.w - text_width(s)) / 2), CRT_YES.y + 11, 0.42f, white, 0);
        snprintf(s, sizeof s, "%s (B)", sm.word[2]); draw_text(tb, s, CRT_NO.x + (float)(int)((CRT_NO.w - text_width(s)) / 2), CRT_NO.y + 11, 0.42f, white, 0);
        text_z = was;
    }
    char f[48]; snprintf(f, sizeof f, "$ %d", funds);
    draw_text(tb, f, 246, 190, 0.45f, dim, 70);
    if (hub_msg[0]) draw_text(tb, hub_msg, 4, 90, 0.36f, dim, 70);
}

/* ------------------------------------------------------------------ The Augmented Eye (news on the phone) */
#define AE_X 61.0f                 /* the 199 px wide page, centred, 1:1 */
#define AE_LONG 1000
typedef struct { char *head[3], *comment[3]; char cond[64]; int day; } NewsRow;
static NewsRow news[64]; static int nnews;
static const NewsRow *ae_row;
static C2D_SpriteSheet ae_sheet;
static int ae_art = -1, ae_sel, ae_drag_y, ae_drag;     /* ae_art: article picture on screen, -1 = headline list */
static float ae_scroll;
static const char *ae_say = "";

static void load_news(void) {
    for (; nnews > 0; nnews--) for (int i = 0; i < 3; i++) { free(news[nnews - 1].head[i]); free(news[nnews - 1].comment[i]); }
    FILE *f = fopen(lfile("news.txt"), "r");
    if (!f) return;
    static char line[4096];
    while (nnews < 64 && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *col[8], *p = line; int n = 0;
        while (n < 8) { col[n++] = p; p = strchr(p, '\t'); if (!p) break; *p++ = 0; }
        if (n < 8) continue;
        NewsRow *r = &news[nnews++];
        r->day = atoi(col[0]); snprintf(r->cond, sizeof r->cond, "%s", col[1]);
        for (int i = 0; i < 3; i++) { r->head[i] = strdup(col[2 + i]); r->comment[i] = strdup(col[5 + i]); unescape(r->comment[i]); }
    }
    fclose(f);
}
static int ae_flag(const char *name, int want) {
    if (!strncmp(name, "shop_", 5)) return have_flag(name) == want;
    const char *v = ctx_get(&bar.ctx, name);
    return v && atoi(v) == want;
}
static int ae_cond_ok(const char *cond) {
    if (!strcmp(cond, "-")) return 1;
    char buf[64]; snprintf(buf, sizeof buf, "%s", cond);
    for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) {
        char *op = strpbrk(t, "=!");
        if (!op) continue;
        char kind = *op; *op = 0;
        if (ae_flag(t, atoi(op + 1)) != (kind == '=')) return 0;
    }
    return 1;
}
/* Which article picture a headline opens: the game's aa_button_1..3 rules. */
static int ae_article(int day, int b) {
    if (day == 4 && b == 0 && ae_flag("dondrunk1", 1) && ae_flag("dondrunk3", 1)) return 58;
    if (day == 8 && b == 0 && ae_flag("almadrunk2", 1)) return 59;
    if (day == 2 && b > 0 && ae_flag("dondrunk1", 1)) return b == 1 ? 55 : 56;
    if (day == 3 && b > 0 && ae_flag("dondrunk2", 1)) return b == 1 ? 57 : 60;
    return 3 * (day - 1) + b + 1;
}
static void ae_load(const char *name) {
    if (ae_sheet) C2D_SpriteSheetFree(ae_sheet);
    ae_sheet = page_sheet(name);
}
static void ae_list(void) { ae_art = -1; ae_scroll = 0; ae_say = ""; ae_drag = 0; ae_load("aebase"); }
static void ae_open(int day) {
    ae_row = NULL; ae_sel = 0;
    for (int i = 0; i < nnews; i++) if (news[i].day == day && ae_cond_ok(news[i].cond)) { ae_row = &news[i]; break; }
    ae_list();
}
static void ae_close(void) { if (ae_sheet) { C2D_SpriteSheetFree(ae_sheet); ae_sheet = NULL; } }
static void ae_show(int day, int b) {
    if (!ae_row || !ae_row->head[b][0]) return;
    ae_art = ae_article(day, b); ae_scroll = 0; ae_say = ae_row->comment[b]; ae_drag = 0;
    char n[16]; snprintf(n, sizeof n, "ae%d", ae_art); ae_load(n);
    audio_sfx("buttonclick");
}
/* the page on the screen is moved with the D-pad, the circle pad or the stylus; returns 1 to go back to the list */
static int page_input(u32 down, u32 held, int tx, int ty, int height) {
    if (down & KEY_B) return 1;
    if (held & (KEY_DDOWN | KEY_CPAD_DOWN)) ae_scroll += 4;
    if (held & (KEY_DUP | KEY_CPAD_UP)) ae_scroll -= 4;
    if (down & KEY_TOUCH) { if (tx < AE_X) return 1; ae_drag = 1; ae_drag_y = ty; }
    else if ((held & KEY_TOUCH) && ae_drag) { ae_scroll += ae_drag_y - ty; ae_drag_y = ty; }
    if (!(held & KEY_TOUCH)) ae_drag = 0;
    if (ae_scroll > height - 240) ae_scroll = height - 240;
    if (ae_scroll < 0) ae_scroll = 0;
    return 0;
}
#define AE_BTN_Y(i) (76.0f + 56.0f * (i))
/* returns 1 when the player leaves the app */
static int ae_input(int day, u32 down, u32 held, int tx, int ty) {
    if (ae_art < 0) {
        if (down & KEY_B) return 1;
        if (down & KEY_DDOWN) ae_sel = (ae_sel + 1) % 3;
        if (down & KEY_DUP) ae_sel = (ae_sel + 2) % 3;
        if (down & KEY_A) ae_show(day, ae_sel);
        if (down & KEY_TOUCH) {
            if (tx < AE_X) return 1;
            for (int i = 0; i < 3; i++) if (ty >= AE_BTN_Y(i) && ty < AE_BTN_Y(i) + 50 && tx < AE_X + 199) ae_show(day, i);
        }
        return 0;
    }
    if (page_input(down, held, tx, ty, AE_LONG)) ae_list();
    return 0;
}
static void ae_draw_bottom(C2D_TextBuf tb, u32 white, u32 dim) {
    if (ae_sheet) C2D_DrawImageAt(C2D_SpriteSheetGetImage(ae_sheet, 0), AE_X, ae_art < 0 ? -10.0f : -(float)(int)ae_scroll, 0.2f, NULL, 1.0f, 1.0f);
    if (ae_art < 0)
        for (int i = 0; i < 3 && ae_row; i++) {
            if (!ae_row->head[i][0]) continue;
            C2D_DrawRectSolid(AE_X + 14, AE_BTN_Y(i), 0.3f, 171, 50, i == ae_sel ? C2D_Color32(150, 30, 80, 255) : C2D_Color32(40, 14, 40, 255));
            draw_text(tb, ae_row->head[i], AE_X + 20, AE_BTN_Y(i) + (lang ? 1 : 10), 0.42f, white, 159);
        }
    draw_text(tb, T("< Back"), 8, 222, 0.4f, dim, 0);
}

/* ------------------------------------------------------------------ danger/u/ and Kira Miki's blog: a list of three titles, each opens a long page */
static char *app_name[2][26], *app_say[2][26], app_word[4][90];     /* [0] forum, [1] blog; words: in use, owned, tap again, nothing to say */
static int feed, feed_row;                                       /* feed: 0 forum, 1 blog; the page on the screen is ae_art, -1 = the list */

static void load_apps(void) {
    for (int k = 0; k < 2; k++) for (int i = 0; i < 26; i++) { free(app_name[k][i]); free(app_say[k][i]); app_name[k][i] = app_say[k][i] = NULL; }
    FILE *f = fopen(lfile("apps.txt"), "r");
    if (!f) return;
    static char line[2048];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *col[4], *p = line; int n = 0;
        while (n < 4) { col[n++] = p; p = strchr(p, '\t'); if (!p) break; *p++ = 0; }
        int i = n == 4 ? atoi(col[1]) : -1;
        if (i < 0 || i > 25) continue;
        unescape(col[2]); unescape(col[3]);
        if (!strcmp(col[0], "word")) { if (i < 4) snprintf(app_word[i], sizeof app_word[i], "%s", col[2]); continue; }
        int k = !strcmp(col[0], "blog");
        free(app_name[k][i]); free(app_say[k][i]);
        app_name[k][i] = strdup(col[2]); app_say[k][i] = strdup(col[3]);
    }
    fclose(f);
}
static int feed_page(int day, int row) { return feed ? apps_blog(day, row) : apps_thread(day, row); }
static void feed_list(void) { ae_art = -1; ae_scroll = 0; ae_say = ""; ae_drag = 0; ae_load(feed ? "mkbase" : "dubase"); }
static void feed_open(int which) { feed = which; feed_row = 0; feed_list(); }
static void feed_show(int day, int row) {
    int n = feed_page(day, row);
    if (!feed && n == 9 && ae_flag("streamdrunk1", 1)) n = 24;           /* what happened in the bar changes this one */
    if (!app_name[feed][n]) return;
    feed_row = row; ae_art = n; ae_scroll = 0; ae_drag = 0;
    const char *need = focus_need(day);
    ae_say = day == 10 && need && !have_flag(need) ? app_word[3] : app_say[feed][n];
    char s[16]; snprintf(s, sizeof s, "%s%d", feed ? "mk" : "du", n); ae_load(s);
    audio_sfx("buttonclick");
}
#define FEED_Y(i) (feed ? 101.0f + 47.0f * (i) : 73.0f + 55.0f * (i))
static int feed_input(int day, u32 down, u32 held, int tx, int ty) {     /* returns 1 when the player leaves the app */
    if (ae_art >= 0) { if (page_input(down, held, tx, ty, feed ? 575 : 800)) feed_list(); return 0; }
    if (down & KEY_B) return 1;
    if (down & KEY_DDOWN) feed_row = (feed_row + 1) % 3;
    if (down & KEY_DUP) feed_row = (feed_row + 2) % 3;
    if (down & KEY_A) feed_show(day, feed_row);
    else if (down & KEY_TOUCH) {
        if (tx < AE_X) return 1;
        for (int i = 0; i < 3; i++) if (ty >= FEED_Y(i) && ty < FEED_Y(i) + 44 && tx < AE_X + 199) { feed_show(day, i); break; }
    }
    return 0;
}
static void feed_draw_bottom(C2D_TextBuf tb, int day, u32 white, u32 dim) {
    if (ae_sheet) C2D_DrawImageAt(C2D_SpriteSheetGetImage(ae_sheet, 0), AE_X, ae_art < 0 ? -10.0f : -(float)(int)ae_scroll, 0.2f, NULL, 1.0f, 1.0f);
    if (ae_art < 0)
        for (int i = 0; i < 3; i++) {
            const char *name = app_name[feed][feed_page(day, i)];
            u32 back = feed ? (i == feed_row ? C2D_Color32(130, 215, 222, 255) : C2D_Color32(222, 238, 240, 255)) : i == feed_row ? C2D_Color32(140, 30, 55, 255) : C2D_Color32(40, 40, 44, 255);
            C2D_DrawRectSolid(AE_X + 14, FEED_Y(i), 0.3f, 171, 44, back);
            if (name) draw_text(tb, name, AE_X + 20, FEED_Y(i) + 9, 0.42f, feed ? C2D_Color32(0, 0, 0, 255) : white, 160);
        }
    draw_text(tb, T("< Back"), 8, 222, 0.4f, dim, 0);
}

/* ------------------------------------------------------------------ Nanocamo: the page is the game's, 12/13 of its size */
static int nc_page, nc_row, nc_ask = -1; static char nc_msg[80];  /* page 0 cover, 1-5 goods, 6 about, 7 mascot; nc_ask: the item waiting for a second tap */
#define NC_X 68.0f
#define NC(v) ((v) * 12.0f / 13.0f)
static const FRect NC_HOME[3] = { { 7, 8, 185, 43 }, { 7, 176, 69, 21 }, { 7, 198, 77, 22 } }, NC_TAB[2] = { { 8, 3, 84, 23 }, { 109, 3, 84, 23 } };
static FRect nc_row_box(int i) { FRect r = { 6, 29.0f + 50.0f * i, 187, 49 }; return r; }
static FRect nc_num_box(int i) { FRect r = { 7 + 28.5f * i, 232, 26, 24 }; return r; }
static void nc_goto(int page) {
    char n[8]; snprintf(n, sizeof n, "nc%d", page); ae_load(n);
    nc_page = page; nc_row = 0; nc_ask = -1; nc_msg[0] = 0;
}
static void nc_pick(int row) {
    int item = camo_item(nc_page, row), r;
    nc_row = row; nc_msg[0] = 0;
    if (item < 0) return;
    r = camo_tap(&camo, item, &funds, nc_ask == item);
    nc_ask = r == 2 ? item : -1;
    if (r == -1) snprintf(nc_msg, sizeof nc_msg, "%s", T("Not enough money."));
    if (r != -2) audio_sfx(r == -1 ? "buttonnoclick" : r == 1 ? "glassserve" : r == 0 ? "ok_sound" : "buttonclick");
}
static int nc_input(u32 down, int tx, int ty) {                   /* returns 1 when the player leaves the app */
    int gx = -1, gy = -1, goods = nc_page >= 1 && nc_page <= CAMO_PAGES;
    if (down & KEY_TOUCH) {
        if (tx < AE_X) down |= KEY_B;
        else { gx = (int)((tx - NC_X) * 13 / 12); gy = ty * 13 / 12; }
    }
    if (down & KEY_B) {
        if (!nc_page) return 1;
        nc_goto(0); audio_sfx("buttonclick"); return 0;
    }
    if (!nc_page) {
        int act = down & KEY_A ? nc_row : -1;
        if (down & KEY_DDOWN) nc_row = (nc_row + 1) % 3;
        if (down & KEY_DUP) nc_row = (nc_row + 2) % 3;
        if (gx >= 0) for (int i = 0; i < 3; i++) if (in_frect(&NC_HOME[i], gx, gy)) act = i;
        if (act >= 0) { nc_goto(act ? 5 + act : 1); audio_sfx("buttonclick"); }
        return 0;
    }
    if (!goods) return 0;
    int row = down & KEY_A ? nc_row : -1, page = nc_page;
    if (down & (KEY_DDOWN | KEY_DUP)) { nc_row = (nc_row + (down & KEY_DDOWN ? 1 : 3)) % 4; nc_ask = -1; nc_msg[0] = 0; }
    if (down & (KEY_R | KEY_DRIGHT)) page = page % CAMO_PAGES + 1;
    if (down & (KEY_L | KEY_DLEFT)) page = (page + CAMO_PAGES - 2) % CAMO_PAGES + 1;
    if (gx >= 0) {
        for (int i = 0; i < 4; i++) {
            FRect a = nc_row_box(i), b = nc_num_box(i);
            if (in_frect(&a, gx, gy)) row = i;
            if (page < CAMO_PAGES && in_frect(&b, gx, gy)) page = i + 1;
        }
        if (in_frect(&NC_TAB[0], gx, gy) && nc_page == CAMO_PAGES) page = 1;
        if (in_frect(&NC_TAB[1], gx, gy)) page = CAMO_PAGES;
    }
    if (page != nc_page) { nc_goto(page); audio_sfx("buttonclick"); }
    else if (row >= 0) nc_pick(row);
    return 0;
}
static void nc_box(FRect r, u32 c) { outline(NC_X + NC(r.x), NC(r.y), NC(r.w), NC(r.h), 0.3f, c); }
static void nc_draw_bottom(C2D_TextBuf tb, u32 dim) {
    const u32 ORANGE = C2D_Color32(255, 185, 49, 255), INK = C2D_Color32(0, 0, 0, 255);
    if (ae_sheet) C2D_DrawImageAt(C2D_SpriteSheetGetImage(ae_sheet, 0), nc_page > CAMO_PAGES ? AE_X : NC_X, 0, 0.2f, NULL, 1.0f, 1.0f);
    if (!nc_page) nc_box(NC_HOME[nc_row], ORANGE);
    else if (nc_page <= CAMO_PAGES) {
        for (int i = 0; i < 4; i++) {
            int item = camo_item(nc_page, i); FRect r = nc_row_box(i); char s[96];
            if (nc_ask == item) {
                C2D_DrawRectSolid(NC_X + NC(r.x), NC(r.y), 0.25f, NC(r.w), NC(r.h), ORANGE);
                draw_text(tb, app_word[2], NC_X + 92 - text_width(app_word[2]) / 2, NC(r.y) + 16, 0.42f, INK, 0);
                continue;
            }
            if (camo_has(&camo, item)) snprintf(s, sizeof s, "%s", app_word[camo_is_set(&camo, item) ? 0 : 1]);
            else snprintf(s, sizeof s, "$%d", camo_price(item));
            draw_text(tb, s, NC_X + NC(10), NC(r.y) + 2, 0.42f, INK, 0);
            if (i == nc_row) nc_box(r, INK);
        }
        nc_box(NC_TAB[nc_page == CAMO_PAGES], ORANGE);
        if (nc_page < CAMO_PAGES) nc_box(nc_num_box(nc_page - 1), ORANGE);
    }
    draw_text(tb, T("< Back"), 8, 222, 0.4f, dim, 0);
}

/* ------------------------------------------------------------------ shop: 3 pages of 10 items */
static int shop_index(void) { return shop_sel < 0 || shop_sel > 9 ? -1 : shop_page * 10 + shop_sel; }
/* The PC shop screen, all in its own size: the shop front and the framed text box (its left column) on the top screen, the framed
 * list and Return on the bottom screen.  shop_sel 10 is Return. */
#define SHW_X 72
#define SHW_Y 3
#define SH_ROW_Y(i) (SHW_Y + 16 + 20 * (i))                       /* centre of list row i */
static int shop_ask, shop_bar;                                    /* "about to buy" is up; how far the white bar has faded in */
static void shop_frame(float x, float y, float w, float h, u32 line) {      /* 1 px white line with cut corners, black inside */
    C2D_DrawRectSolid(x + 1, y, 0.15f, w - 2, h, line); C2D_DrawRectSolid(x, y + 1, 0.15f, w, h - 2, line);
    C2D_DrawRectSolid(x + 1, y + 1, 0.16f, w - 2, h - 2, C2D_Color32(0, 0, 0, 255));
}
static int shop_flicker(void) {                                   /* the neon sign fails for half a second every 2 to 4 seconds */
    static u32 next, until;
    if ((int)(tick - next) > 600 || !next) { next = tick; }       /* just came in: it starts with a flicker */
    if ((int)(tick - next) >= 0) { until = next + 30; next = until + 120 + 60 * ((tick * 7u >> 3) % 3); }
    return (int)(until - tick) > 0 && (tick >> 1 & 1);
}
static void draw_shop_top(C2D_TextBuf tb, u32 white) {
    const u32 PINK = C2D_Color32(252, 23, 131, 255);
    char t[400], d[500];
    C2D_DrawRectSolid(0, 0, 0.1f, 400, 240, C2D_Color32(0, 0, 0, 255));
    draw_ref(r_shopbg, shop_flicker(), 62, 3, 0.2f);
    shop_frame(62, 155, 276, 64, white);
    int i = shop_index();
    if (i >= 0 && i < shop.nitems && shop_ask) {
        snprintf(t, sizeof t, T("You're about to buy the %s for $%d"), shop.item[i].name, shop.item[i].price);
        draw_text(tb, t, 72, 159, 0.38f, PINK, 256);
        draw_text(tb, T("Please tap again or press A to confirm."), 72, 189, 0.36f, white, 256);
    } else if (i >= 0 && i < shop.nitems) {
        snprintf(t, sizeof t, "\"%s\" - $%d", shop.item[i].name, shop.item[i].price);
        draw_text(tb, t, 72, 159, 0.38f, PINK, 0);
        if (shop_msg[0]) snprintf(d, sizeof d, "%s", shop_msg); else snprintf(d, sizeof d, "\"%s\"", shop.item[i].desc);
        draw_text(tb, d, 72, 176, 0.34f, white, 256);
    } else {
        draw_text(tb, T("Tap an item to examine it."), 72, 159, 0.38f, PINK, 0);
        draw_text(tb, T("Tap it again to buy it."), 72, 176, 0.36f, white, 256);
    }
    snprintf(t, sizeof t, "%s%d", str_funds, funds);
    draw_text(tb, t, 62, 223, 0.4f, white, 0);
}
static void draw_shop_bottom(C2D_TextBuf tb, u32 white) {
    const u32 BLACK = C2D_Color32(0, 0, 0, 255), PINK = C2D_Color32(252, 23, 131, 255);
    if (shop_bar < 10) shop_bar++;
    const u32 BAR = C2D_Color32(255, 255, 255, (unsigned char)(shop_bar * 255 / 10));
    int pages = shop_pages(ng_plus());
    C2D_DrawRectSolid(0, 0, 0.1f, 320, 240, BLACK);
    shop_frame(SHW_X, SHW_Y, 176, 234, white);
    for (int c = 0; c < 10; c++) {
        int i = shop_page * 10 + c, cy = SH_ROW_Y(c), hot = c == shop_sel;
        if (!shop_on_sale(&shop, i, hub_day)) continue;                                        /* its line stays empty */
        if (hot) C2D_DrawRectSolid(SHW_X + 6, cy - 10, 0.2f, 164, 19, BAR);
        draw_text(tb, shop.item[i].name, SHW_X + 10, cy - 7, 0.4f, hot ? BLACK : white, 0);
        if (owned >> i & 1u) draw_text(tb, T("SOLD!"), SHW_X + 137, cy - 7, 0.4f, PINK, 0);
    }
    draw_ref_a(r_shoparrow, 0, SHW_X + 8, SHW_Y + 207, 0.2f, shop_page > 0 ? 1.0f : 0.4f);
    draw_ref_a(r_shoparrow, 1, SHW_X + 144, SHW_Y + 207, 0.2f, shop_page + 1 < pages ? 1.0f : 0.4f);
    char pg[24]; snprintf(pg, sizeof pg, "%d/%d", shop_page + 1, pages);
    draw_text(tb, pg, SHW_X + 79, SHW_Y + 213, 0.4f, white, 0);
    if (shop_sel == 10) C2D_DrawRectSolid(253, 212, 0.2f, 62, 20, BAR);
    draw_text(tb, T("Return"), 266, 216, 0.4f, shop_sel == 10 ? BLACK : white, 0);
}
/* the first press asks, the second buys */
static void shop_try_buy(void) {
    int i = shop_index();
    if (!shop_on_sale(&shop, i, hub_day)) return;
    if (owned >> i & 1u) { audio_sfx("buttonnoclick"); snprintf(shop_msg, sizeof shop_msg, T("You already have %s."), shop.item[i].name); }
    else if (!shop_can_buy(&shop, owned, funds, i)) { audio_sfx("buttonnoclick"); snprintf(shop_msg, sizeof shop_msg, T("Not enough money: %s costs $%d."), shop.item[i].name, shop.item[i].price); }
    else if (!shop_ask) { shop_ask = 1; audio_sfx("prompt"); }
    else { shop_buy(&shop, &owned, &funds, i); shop_ask = 0; audio_sfx("glassserve"); snprintf(shop_msg, sizeof shop_msg, T("Bought: %s."), shop.item[i].name); }
}
static void shop_turn(int step) {
    int to = shop_page + step, ok = to >= 0 && to < shop_pages(ng_plus());
    audio_sfx(ok ? "jukepick" : "jukechange");
    if (ok) { shop_page = to; shop_sel = -1; }
}

/* ------------------------------------------------------------------ main */
static MixRule bottles[6]; static int nbottles;
static const MixRule *rm_bottle;            /* a bottle picked from the book, to be served */
/* The bottled drinks are the rows of drinks.tsv with no mixing conditions: they are served as they are. */
static void load_bottles(void) {
    FILE *f = fopen("romfs:/drinks.tsv", "r");
    if (!f) return;
    char line[512];
    while (nbottles < 6 && fgets(line, sizeof line, f)) {
        char *col[8], *p = line; int n = 0;
        line[strcspn(line, "\r\n")] = 0;
        while (n < 8) { col[n++] = p; p = strchr(p, '\t'); if (!p) break; *p++ = 0; }
        if (n < 8 || col[7][0] || !strcmp(col[0], "name")) continue;
        MixRule *r = &bottles[nbottles++];
        memset(r, 0, sizeof *r);
        snprintf(r->name, sizeof r->name, "%s", col[0]); snprintf(r->id, sizeof r->id, "%s", col[1]);
        snprintf(r->flavor, sizeof r->flavor, "%s", col[2]); snprintf(r->kind, sizeof r->kind, "%s", col[3]);
        snprintf(r->size, sizeof r->size, "%s", col[4]); snprintf(r->alcohol, sizeof r->alcohol, "%s", col[5]);
        r->score = atoi(col[6]);
    }
    fclose(f);
}
/* The recipe book takes the character's place while a drink is being made, as on the PC (book.c has its rules). */
static int bk_shelf(BookBottle out[3]) {
    const char *s1 = ctx_get(&bar.ctx, "stel1"), *s2 = ctx_get(&bar.ctx, "stel2");
    return book_bottles(dev_tools ? 5 : bar.day, s1 && s2 && !strcmp(s1, "right") && !strcmp(s2, "right"), dev_tools || shop_owns(&shop, owned, "shop_tea"), out);
}
static const MixRule *bk_rule(BookBottle b) {
    for (int i = 0; i < nbottles; i++) if (!strcmp(bottles[i].id, book_bottle_id(b))) return &bottles[i];
    return NULL;
}
/* L/R change tab, the pad moves, A opens, B goes back; A on a bottle takes it */
static void bk_input(u32 down, int can_take) {
    static const struct { u32 key; int bk; } K[] = { {KEY_DUP, BKEY_UP}, {KEY_DDOWN, BKEY_DOWN}, {KEY_DLEFT, BKEY_LEFT}, {KEY_DRIGHT, BKEY_RIGHT},
        {KEY_A, BKEY_A}, {KEY_B, BKEY_B}, {KEY_L, BKEY_PREV}, {KEY_R, BKEY_NEXT} };
    int k = 0;
    for (unsigned i = 0; i < sizeof K / sizeof *K; i++) if (down & K[i].key) { k = K[i].bk; break; }
    if (!k || (k == BKEY_A && !can_take)) return;             /* a finished drink: A serves it */
    BookBottle sh[3]; int n = bk_shelf(sh);
    switch (book_input(&book, k, sh, n)) {
        case BOOK_TAB: audio_sfx("jukeselect"); break;
        case BOOK_PICK: audio_sfx("jukepick"); break;
        case BOOK_OPEN: audio_sfx("jukechange"); break;
        case BOOK_TAKE: rm_bottle = bk_rule(sh[book.bottle]); if (rm_bottle) audio_sfx("addingredient"); break;
        default: break;
    }
}
static void draw_book_top(C2D_TextBuf tb, u32 white, u32 dim) {
    static const char *const TAB[4] = { "By Name", "By Flavor", "By Type", "Bottled Drinks" };
    static const float TAB_POS[2][4] = { { 8, 64, 130, 186 }, { 8, 70, 132, 194 } };        /* the game's 0/60/123/174, opened up a little for the letters */
    const u32 BLACK = C2D_Color32(0, 0, 0, 255), GOLD = C2D_Color32(255, 187, 49, 255), GREY = C2D_Color32(128, 128, 128, 255), LINE = C2D_Color32(255, 255, 255, 255);
    const float WX = 2, WY = -2;                              /* the window: a 15 px white bar with the tabs, then the page */
    const float *TAB_X = TAB_POS[lang];
    char n[120];
    C2D_DrawRectSolid(0, 0, 0.40f, 400, 240, book_pink() ? C2D_Color32(255, 77, 184, 255) : C2D_Color32(38, 75, 255, 255));
    draw_ref(r_bkwin, 0, WX, WY, 0.41f);
    draw_ref(r_mixlogo, book_pink(), 329, 6, 0.42f);
    /* the pictures first: some are a full black page that reaches under the tabs */
    if (book.view == BOOK_HOME) draw_ref(bar.day == 11 && bar.stage >= 8 ? r_bkalma : r_bkhome, 0, WX + 4, WY + 7, 0.42f);
    if (book.view == BOOK_PAGE) {
        const Spr *s = r_book.first >= 0 ? &sprs[r_book.first + book.page % r_book.count] : NULL;
        int tall = lang || book.page == 9 || (s && s->h < 214 && s->oy + s->h > 165);         /* seven lines: they end right above the text box */
        draw_ref(r_book, book.page, WX + 4, lang ? -1 : tall ? -3 : 2, 0.42f);
    }
    C2D_DrawRectSolid(WX, 0, 0.425f, 323, WY + 15, LINE);
    for (int i = 0; i < 4; i++) {
        int on = book.view == BOOK_INDEX && (int)book.tab == i;       /* as on the PC, no tab is lit while a page is open */
        if (on) C2D_DrawRectSolid(TAB_X[i] - 3, 0, 0.43f, text_width(T(TAB[i])) + 6, WY + 15, BLACK);
        draw_text(tb, T(TAB[i]), TAB_X[i], WY + BK_TEXT_DY, 0.36f, on ? white : BLACK, 0);
    }
    if (book.view == BOOK_HOME) {
        draw_text(tb, T("L/R: tabs"), 330, 80, 0.36f, white, 0);
        return;
    }
    if (book.view == BOOK_PAGE) {
        draw_ref_a(r_bkarrow, 0, 334, 92, 0.45f, book.page > 1 ? 1.0f : 0.3f);
        draw_ref_a(r_bkarrow, 1, 368, 92, 0.45f, book.page < BOOK_PAGES ? 1.0f : 0.3f);
        snprintf(n, sizeof n, "%d/%d", book.page, BOOK_PAGES);
        draw_text(tb, n, 363 - text_width(n) / 2, 120, 0.36f, white, 0);
        draw_text(tb, T("B: list"), 334, 146, 0.36f, white, 0);
        return;
    }
    if (book.tab == TAB_BOTTLES) {
        BookBottle sh[3]; int ns = bk_shelf(sh);
        for (int i = 0; i < ns; i++) {
            float x = WX + 25 + 138.0f * (float)(sh[i] & 1), y = 20 + 67.0f * (float)(sh[i] >> 1);
            const MixRule *r = bk_rule(sh[i]);
            u32 edge = book.bottle == i ? GOLD : LINE;
            C2D_DrawRectSolid(x, y, 0.43f, 130, 60, edge);
            C2D_DrawRectSolid(x + 1, y + 1, 0.44f, 128, 58, BLACK);
            draw_ref(drink_ref(r), 0, x + 19, y + 30, 0.45f);
            draw_text(tb, str_bkbottle[sh[i]][0][0] ? str_bkbottle[sh[i]][0] : r ? T(r->name) : "", x + 37, y + 3, 0.36f, book.bottle == i ? GOLD : white, 0);
            if (str_bkbottle[sh[i]][1][0]) { snprintf(n, sizeof n, "\"%s\"", str_bkbottle[sh[i]][1]); draw_text(tb, n, x + 37, y + 18, 0.36f, white, 90); }
        }
        draw_text(tb, str_bknote, WX + 25, 152, 0.36f, dim, 0);
        draw_text(tb, T("A: take it"), 330, 80, 0.36f, white, 0);
        return;
    }
    int list[BOOK_LIST], nd = book_list(book.tab, book.group[book.tab], list), letters = book.tab == TAB_NAME;
    draw_text(tb, str_bksearch[book.tab], WX + 20, 22, 0.36f, white, 0);
    for (int g = 0; g < book_groups(book.tab); g++) {
        float x = WX + (letters ? 20 + 66 * (g & 1) : 20), y = 46 + 23.0f * (float)(letters ? g >> 1 : g);
        int open = g == book.group[book.tab];
        if (open && !book.in_drinks) { C2D_DrawRectSolid(x, y - 2, 0.43f, letters ? 58 : 124, 19, GOLD); C2D_DrawRectSolid(x + 1, y - 1, 0.44f, letters ? 56 : 122, 17, BLACK); }
        draw_text(tb, T(book_group_name(book.tab, g)), x + (letters ? 25 : 8), y, 0.36f, open ? white : GREY, 0);
    }
    for (int i = 0; i < nd; i++) {
        float x = WX + 172, y = 23 + 24.0f * (float)i;
        int at = book.in_drinks && i == book.drink;
        if (at) { C2D_DrawRectSolid(x, y - 2, 0.43f, 124, 19, GOLD); C2D_DrawRectSolid(x + 1, y - 1, 0.44f, 122, 17, BLACK); }
        draw_text(tb, T(book_drink_name(list[i])), x + 8, y, 0.36f, at ? white : GREY, 0);
    }
    draw_text(tb, T(book.in_drinks ? "A: open\nB: back" : "A: drinks"), 334, 80, 0.36f, white, 0);
}

/* ------------------------------------------------------------------ days 6 and 13 outside the bar */
static Sunday sun;
static int sun_picking, sun_sel = PICK_DORO, sun_fade;
static char dare_who[2][40]; static int dare_act;             /* the caption of truth or dare */
static SprRef r_outside, r_jdrink, r_jdrunk, r_dblink, r_ddrink, r_btn[5], r_monitor, r_todtop, r_todban, r_callbg, r_pulse_sm, r_pulse_call;
static SprRef r_face_big[6], r_face_sm[6], r_face_call[7], r_callpic[4], r_chewed, r_card[4];
static int call_pic, call_t, call_out;                        /* picture shown during a call: 0 none, else index + 1 */
static int jill_sip, dana_sip, dana_wait = 90, dana_blink;    /* animation clocks, in the game's 1/30 s steps */
/* the six at the table, in the game's places: doro jill alma / dana gil dog */
static const struct { const char *spr, *talk; int x, y; SunPick pick; } SEAT[6] = {
    { "doros2", "doro", 231, 71, PICK_DORO }, { "jills2", "jill", 391, 71, PICK_NONE }, { "almas2", "alma", 551, 71, PICK_ALMA },
    { "danas2", "dan", 231, 167, PICK_DANA }, { "gils2", "gil", 391, 167, PICK_GIL }, { "rads2", "rad", 551, 167, PICK_DOG } };
#define SEAT_X(i) (59 + ((i) % 3) * 101)                      /* portrait centres on the bottom screen */
#define SEAT_Y(i) (50 + ((i) / 3) * 88)
#define DRINK_X 90
#define DRINK_Y 164

static void sunday_refs(void) {
    static const char *const BTN[5] = { "drinkbutton_idle", "drinkbutton_pressed", "openbutton_idle", "openbutton_pressed", "out_of_beer" };
    static const char *const PIC[4] = { "codec_cigars_spr", "codec_pic_spr", "codec_fore_spr", "codec_letter_spr" };
    static const char *const CARD[4] = { "card_citybase_ch2_spr", "card_citybase_ch2_snow", "card_moon_spr", "card_jillmoon_spr" };
    r_outside = spr_ref("outside_base"); r_jdrink = spr_ref("outside_jilldrink"); r_jdrunk = spr_ref("outside_jilldrunk");
    r_dblink = spr_ref("outside_danablink"); r_ddrink = spr_ref("outside_danadrink"); r_monitor = spr_ref("beermonitor");
    r_todtop = spr_ref("todtop"); r_todban = spr_ref("todbanner"); r_callbg = spr_ref("callbg");
    r_pulse_sm = spr_ref("sm_pulse"); r_pulse_call = spr_ref("call_pulse");
    for (int i = 0; i < 5; i++) r_btn[i] = spr_ref(BTN[i]);
    r_chewed = spr_ref("codec_chewedletter_spr");
    for (int i = 0; i < 4; i++) { r_callpic[i] = spr_ref(PIC[i]); r_card[i] = spr_ref(CARD[i]); }
    for (int i = 0; i < 6; i++) {
        char n[32];
        r_face_big[i] = spr_ref(SEAT[i].spr);
        snprintf(n, sizeof n, "sm_%s", SEAT[i].spr); r_face_sm[i] = spr_ref(n);
        snprintf(n, sizeof n, "call_%s", SEAT[i].spr); r_face_call[i] = spr_ref(n);
    }
    r_face_call[6] = spr_ref("call_sei_codec");               /* Sei only ever calls */
}
/* drawn around the picture's own centre point, stretched */
static void draw_ref_scaled(SprRef r, float x, float y, float z, float sx, float sy, float alpha) {
    if (r.first < 0 || r.count <= 0 || sx <= 0 || sy <= 0) return;
    const Spr *s = &sprs[r.first];
    if (s->slot < 0 || s->slot >= nsheets || !sheets[s->slot].h) return;
    C2D_ImageTint tint; C2D_AlphaImageTint(&tint, alpha);
    C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheets[s->slot].h, (size_t)s->idx), x + s->ox * sx, y + s->oy * sy, z, &tint, sx, sy);
}
/* the tags of a line that only these scenes use; `end` = the ones written after its text */
static void sunday_tags(const DLine *l, int end) {
    if (l->has_dare && !!(l->late & 4) == end) {
        for (int k = 0; k < 2; k++) if (l->has_dare >> k & 1) { snprintf(dare_who[k], sizeof dare_who[k], "%s", l->dare[k]); for (char *h = dare_who[k]; *h; h++) if (*h == '#') *h = '\n'; }
        if (l->has_dare & 4) dare_act = l->dare3;
    }
    if (l->codec_hide && !!(l->late & 2) == end && call_pic) { call_out = 1; call_t = 0; }
    if (!!(l->late & 1) == end) for (int i = 0; i < l->nshow; i++) {
        static const char *const OBJ[4] = { "codec_cigar", "codec_pic", "codec_fore", "codec_letter" };
        for (int k = 0; k < 4; k++) if (!strcmp(l->show[i].obj, OBJ[k]) && call_pic != k + 1) { call_pic = k + 1; call_t = 0; call_out = 0; }
    }
}
static void sunday_clock(void) {
    if (sun_fade > 0) sun_fade--;
    if (tick % 2) return;                                      /* the game runs at 30 steps a second */
    if (jill_sip > 0 && ++jill_sip > 56) jill_sip = 0;         /* up 8, held 40, down 8 */
    if (dana_sip > 0) { if (++dana_sip > 56) dana_sip = 0; }
    else if (--dana_wait <= 0) { unsigned h = tick * 2654435761u; if (h % 3 == 0) dana_sip = 1; dana_wait = (h >> 8) % 2 ? 150 : 120; }
    dana_blink = (dana_blink + 1) % 90;
    call_t++;
    if (call_out && call_t > 10) { call_pic = 0; call_out = 0; }
}
static int sip_frame(int t) { int f = t <= 8 ? t / 4 : t <= 48 ? 2 : (56 - t) / 4; return f < 0 ? 0 : f > 2 ? 2 : f; }
static void draw_pulse(SprRef r, float x, float y) { int t = (tick / 2) % 12; float k = 1.0f + 0.025f * t; if (t < 10) draw_ref_scaled(r, x, y, 0.25f, k, k, 1.0f - 0.1f * t); }      /* behind the face: on the console the ring's see-through middle would hide it */

static void draw_sunday_top(C2D_TextBuf tb, const DLine *l, float reveal, u32 name_col, u32 white) {
    int typing = l && utf8_prefix(l->text, (int)reveal) < strlen(l->text);
    if (sun.place == SUN_BALCONY) {
        C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, C2D_Color32(0, 0, 0, 255));
        draw_ref(r_outside, 0, 40, 0, 0.1f);
        if (sun.beers >= 7) draw_ref(r_jdrunk, 0, 40, 0, 0.12f);
        if (jill_sip) draw_ref(sun.beers >= 7 ? r_jdrunk : r_jdrink, sip_frame(jill_sip), 40, 0, 0.13f);
        if (dana_sip) draw_ref(r_ddrink, sip_frame(dana_sip), 40, 0, 0.13f);
        else if (dana_blink >= 78) draw_ref(r_dblink, (dana_blink - 78) / 4, 40, 0, 0.13f);
    } else if (sun.place == SUN_TABLE) {
        C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, C2D_Color32(36, 70, 70, 255));
        draw_ref(r_todtop, 0, 0, 0, 0.1f);
        float bx = -(float)((tick / 2 * 2) % 400);
        draw_ref(r_todban, 0, bx, 144, 0.2f); draw_ref(r_todban, 0, bx + 400, 144, 0.2f);
        for (int i = 0; i < 6; i++) {
            float x = SEAT[i].x * 0.625f, y = SEAT[i].y * 0.625f;
            if (typing && !strcmp(l->talker, SEAT[i].talk)) draw_pulse(r_pulse_sm, x, y);
            draw_ref_a(r_face_sm[i], 0, x, y, 0.3f, SEAT[i].pick == PICK_DOG && sun.dog_done ? 0.3f : 1.0f);
        }
    } else {
        C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, C2D_Color32(0, 0, 0, 255));
        C2D_DrawRectSolid(0, 0, 0.06f, 400, 16, C2D_Color32(54, 112, 144, 255));
        for (int i = 0; i < 3; i++) draw_text(tb, "VA-11 HALL-A: CYBERPUNK BARTENDING ACTION", (float)(i * 350) - (float)((tick / 2 * 3) % 350), 2, 0.36f, white, 0);
        draw_ref(r_callbg, 0, 0, 28, 0.1f);
        for (int side = 0; side < 2; side++) {                 /* Jill on the left, the caller on the right */
            const char *talk = side ? sunday_caller(sun.day) : "jill"; int who = 0;
            while (who < 6 && talk && strcmp(SEAT[who].talk, talk)) who++;
            float x = ((side ? 507 : 133) - 80) / 1.2f, y = 28 + (148 - 58) / 1.2f;
            if (typing && talk && !strcmp(l->talker, talk)) draw_pulse(r_pulse_call, x, y);
            draw_ref(r_face_call[who], 0, x, y, 0.3f);
        }
        if (call_pic) {
            float t = call_t > 10 ? 1.0f : call_t / 10.0f;
            draw_ref_scaled(call_pic == 4 && ng_plus() && r_chewed.first >= 0 ? r_chewed : r_callpic[call_pic - 1], (318 - 80) / 1.2f, 28 + (133 - 58) / 1.2f, 0.32f, call_out ? 1.0f : t, call_out ? 1.0f - t : 1.0f, call_out ? 1.0f - t : t);
        }
    }
    char shown[1400] = "";
    if (l) { size_t n = utf8_prefix(l->text, (int)reveal); if (n > sizeof shown - 1) n = sizeof shown - 1; memcpy(shown, l->text, n); shown[n] = 0; }
    draw_dialogue(tb, l ? l->speaker : "", shown, name_col, white);
    if (sun_fade > 0) C2D_DrawRectSolid(0, 0, 0.98f, 400, 240, C2D_Color32(0, 0, 0, sun_fade * 255 / 24));
}
static void draw_sunday_bottom(C2D_TextBuf tb, u32 gold, u32 white, u32 dim) {
    if (sun.place == SUN_BALCONY) {
        C2D_DrawRectSolid(0, 0, 0.05f, 320, 240, C2D_Color32(0, 0, 0, 255));
        draw_ref(r_monitor, 0, 39, 0, 0.1f);
        char t[96];
        snprintf(t, sizeof t, "%s%d", str_beer[0], sun.beers); draw_text(tb, t, 89, 56, 0.4f, white, 0);
        snprintf(t, sizeof t, "%s%d", str_beer[1], sun.cans); draw_text(tb, t, 89, 71, 0.4f, white, 0);
        snprintf(t, sizeof t, "%s%d%%", str_beer[2], sun.level); draw_text(tb, t, 89, 86, 0.4f, white, 0);
        int b = sun.cans == 0 && sun.level == 0 ? 4 : (sun.level == 0 ? 2 : 0) + (jill_sip != 0);
        draw_ref(r_btn[b], 0, DRINK_X, DRINK_Y, 0.2f);
        draw_text(tb, "(Y)", DRINK_X + 150, DRINK_Y + 24, 0.4f, dim, 0);
    } else if (sun.place == SUN_TABLE) {
        C2D_DrawRectSolid(0, 0, 0.05f, 320, 240, C2D_Color32(36, 70, 70, 255));
        for (int i = 0; i < 6; i++) {
            float x = SEAT_X(i), y = SEAT_Y(i);
            C2D_DrawRectSolid(x - 37, y - 37, 0.1f, 81, 81, C2D_Color32(16, 40, 44, 255));       /* the shadow */
            if (sun_picking && (int)SEAT[i].pick == sun_sel) C2D_DrawRectSolid(x - 42, y - 42, 0.15f, 84, 84, gold);
            draw_ref_a(r_face_big[i], 0, x, y, 0.2f, SEAT[i].pick == PICK_DOG && sun.dog_done ? 0.3f : 1.0f);
        }
        C2D_DrawRectSolid(8, 190, 0.2f, 304, 46, white); C2D_DrawRectSolid(9, 191, 0.22f, 302, 44, C2D_Color32(0, 0, 0, 255));
        char t[700] = "";
        if (sun_picking) snprintf(t, sizeof t, "%s", str_tod[0]);
        else if (dare_who[0][0]) snprintf(t, sizeof t, "%s%s%s%s%s.", dare_who[0], str_tod[3], dare_who[1], str_tod[4], str_tod[dare_act ? 2 : 1]);
        draw_text(tb, t, 15, 197, 0.4f, white, 290);
    } else { draw_mid_word(tb, "A / tap: next    B: back", 78, 112, 0.45f, dim); draw_mid_word(tb, "SELECT: past lines", 97, 132, 0.45f, dim); }
}
static void draw_chapter(C2D_TextBuf tb, int chapter, int t, u32 white) {
    C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, C2D_Color32(0, 0, 0, 255));
    float in = t < 60 ? t / 60.0f : 1.0f;
    if (chapter == 2) {
        draw_ref(r_card[0], 0, 0, 14, 0.1f);
        draw_ref_a(r_card[1], 0, 0, 14, 0.2f, in);
    } else if (t < 180) draw_ref_a(r_card[2], (int)(tick / 40), 0, 14, 0.1f, t < 60 ? in : t < 120 ? 1.0f : (180 - t) / 60.0f);
    else draw_ref_a(r_card[3], (int)(tick / 40), 0, 14, 0.1f, t < 240 ? (t - 180) / 60.0f : 1.0f);
    if (t > (chapter == 2 ? 90 : 240)) draw_text(tb, chapter == 2 ? "Chapter 2: Amarga" : "Chapter 3: Dulce", 146, 208, 0.45f, white, 0);
}

/* the credits roll over white; at their end two children say good night, then the thanks */
#define CR_WAIT 180                     /* frames before the roll moves (the game: 90 steps of 1/30 s) */
#define CR_END 1518.0f                  /* how far it rolls */
#define CR_LINE 720                     /* frames a line of the talk stays (360 steps) */
static void draw_centered(C2D_TextBuf tb, const char *str, float y, float sz, u32 col) {
    char line[120]; const char *p = str;
    while (*p) {                                                 /* break at spaces and at line ends */
        size_t n = 0, cut = 0; int chars = 0;
        while (p[n] && p[n] != '\n' && n < sizeof line - 3 && chars < 47) { if (p[n] == ' ') cut = n; n++; chars += (p[n] & 0xC0) != 0x80; }
        if (p[n] && p[n] != '\n' && cut) n = cut;
        memcpy(line, p, n); line[n] = 0; p += n;
        if (*p == '\n' || *p == ' ') p++;
        draw_text(tb, line, 200 - (nglyphs ? text_width(line) : 7.0f * (float)n) / 2, y, sz, col, 0);
        y += 16;
    }
}
static void draw_credits(C2D_TextBuf tb, float y, int talk, int talk_t) {
    C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, C2D_Color32(255, 255, 255, 255));
    if (talk < 0) for (int i = 0; i < 2; i++) { float ty = (float)(int)(i * 939 - y); if (ty < 240 && ty > -939) draw_ref(r_roll, i, 0, ty, 0.1f); }
    else if (talk < 5) draw_centered(tb, str_end[talk], 104, 0.45f, talk == 1 || talk == 3 ? C2D_Color32(152, 93, 112, 255) : C2D_Color32(97, 126, 232, 255));
    else draw_ref_a(r_thanks, 0, 100, 85, 0.1f, talk_t < 30 ? talk_t / 30.0f : 1.0f);
}

/* a press that leads to another place waits until the mosaic has closed, and is then acted on as if it came just now */
static int touch_again; static touchPosition touch_was;
static void touch_read(touchPosition *tp) { if (touch_again) *tp = touch_was; else hidTouchRead(tp); }

/* everything that is written in the language: pictures, letters and texts */
static void load_language(void) {
    char was[MAX_SHEETS][16]; int nwas = 0;                        /* the pictures that are in memory now, without the translation's r */
    for (int i = 0; i < nsheets; i++) if (sheets[i].h) {
        snprintf(was[nwas], sizeof was[0], "%s", sheets[i].name);
        size_t k = strlen(was[nwas]); if (k > 1 && was[nwas][k - 1] == 'r' && was[nwas][k - 2] <= '9') was[nwas][k - 1] = 0;
        nwas++; C2D_SpriteSheetFree(sheets[i].h); sheets[i].h = NULL;
    }
    nspr = nchr = nfaces = nsheets = 0;
    load_index(); load_words(); load_strings(); load_orders(); load_font(); load_news(); load_apps(); shmup_ok = shmup_load(&sm, lfile("shmup.txt")) > 0; load_home_lines();
    shop_ok = shop_load(&shop, lfile("shop.tsv")) == 0;
    book_language(lang);
    resolve_refs();
    for (int i = 0; i < nstage; i++) stage_resolve(&stage[i]);
    for (int k = 0; k < nwas; k++) for (int i = 0; i < nsheets; i++) {
        size_t n = strlen(was[k]);
        if (!sheets[i].h && !strncmp(sheets[i].name, was[k], n) && (!sheets[i].name[n] || !strcmp(sheets[i].name + n, "r"))) sheets_load(sheets[i].name);
    }
}

int main(void) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    Result rc = romfsInit();
    C2D_TextBuf tb = C2D_TextBufNew(4096);
    const u32 WHITE = C2D_Color32(255, 255, 255, 255), GOLD = C2D_Color32(255, 214, 90, 255);
    const u32 BG = C2D_Color32(24, 12, 40, 255), DIM = C2D_Color32(170, 170, 190, 255);

    { FILE *f = fopen("romfs:/ru/index.txt", "r"); if (f) { have_ru = 1; fclose(f); } }
    settings_load();
    trophy_load(&trophies, TROPHY_FILE);
    int ok = 0;
    if (R_SUCCEEDED(rc)) { FILE *f = fopen("romfs:/index.txt", "r"); if (f) { ok = 1; fclose(f); } }
    if (ok) {
        load_ui();
        nrules = mix_load_rules(rules, 96, "romfs:/drinks.tsv");
        if (nrules < 0) nrules = 0;
        load_bottles();
        if (story_load(&story, "romfs:/story.tsv") < 0) memset(&story, 0, sizeof story);
        load_colors();
        load_tracks();
        audio_on = audio_init("romfs:/music") == 0;
        jb_load();
        load_language();
        sheets_load("ui");
        sheets_load("title");
        if (audio_on) {
            ac_set_list(audio_core(), track_names, ntracks);
            static const char *const mixer_sfx[] = { "addingredient", "buttonclick", "buttonnoclick", "iceadd", "ageadd", "mixdone", "glassserve", "bleep_high", "bleep_low", "pageturn", "opencan", "sipcan" };
            for (unsigned i = 0; i < sizeof mixer_sfx / sizeof *mixer_sfx; i++) audio_preload(mixer_sfx[i]);
        }
    }

    int cur = 0, li = 0, mode = 0, page = 0, tsel = 0, ipage = 0, intro_text = 0, intro_dark = 10, quit_app = 0;
    int jb_shift = 0;                              /* 1 = jukebox before the shift starts, 2 = opened in the middle of it */
    int chapter_card = 0;                          /* frames left of the "Chapter 1" card */
    int res_pct = 0, res_pay = 0, res_bonus = 0, res_total = 0, res_flawless = 0, res_mistakes = 0;
    char title_msg[128] = "";
    Anna anna = { 0, 0, 0 };                      /* Anna's chapter */
    int an_asking = 0, an_q[3] = { 0 }, an_n = 0, an_sel = 0, an_e = 0, an_s = 0;
    #define ANNA_FILE SAVE_DIR "/anna.txt"
    /* what comes next in Anna's chapter: a scene, a choice of questions, or the end */
    #define ANNA_PLAY_SCENE(ptr_) do { int a_, e_; if (script_segment(&sc, (ptr_), &a_, &e_) == 0) { an_asking = 0; an_s = a_; an_e = e_; li = a_; reveal = 0; apply_line(&sc.lines[li]); cue_load(&sc, a_, e_); } } while (0)
    #define ANNA_GO() do { int p_; AnnaStep k_ = anna_next(&anna, &p_, an_q, &an_n); \
        if (k_ == ANNA_PLAY) ANNA_PLAY_SCENE(p_); \
        else if (k_ == ANNA_ASK) { an_asking = 1; an_sel = 0; } \
        else { mode = MODE_TITLE; sheets_free("anna"); TITLE_ART(); audio_sfx("door2"); } } while (0)      /* Anna leaves */
    int plus_open = 0, plus_sel = 0;               /* the title screen's + / - button and its Prologue / Anna options */
    int sv_state = 0, sv_page = 0, sv_sel = 0, sv_return = 3;     /* save screen: 0 root, 1 save list, 2 load list, 3 message */
    char sv_msg[240] = "";
    u32 wipe_kd = 0;
    int ngpop = 0, in_bar = 0, boot_step = 0, boot_t = 0, trans = 0, trans_to = 0, title_prompt = 0, set_return = MODE_TITLE, set_row = 0;
    /* mode 0 dialogue, 1 recipe book, 2 mixer, 3 bar shift (experimental), 4 jukebox */
    float reveal = 0;
    memset(&bar, 0, sizeof bar); bar.phase = BAR_DONE;
    int seg_s = 0, seg_e = 0;
    char served_msg[160] = "";
    int brk_ng = 0;                                               /* the break screen after the endings: 0 is New Game Plus there */
    int brk_in = 0, brk_skip = 0, brk_out = 0;                    /* CALiCOMP starts: frames so far, and since it was skipped; it shuts down */
    int brk_sel = 0;                                              /* break screen: 0 return, 1 save, 2 title */
    Script sc = {0};
    char path[96];
    #define LOAD_SCRIPT() do { script_free(&sc); nstage = 0; li = 0; reveal = 0; \
        snprintf(path, sizeof path, "romfs:/scripts/%s/%s.txt", SCR_DIR, SCRIPTS[cur]); \
        if (script_load(&sc, path) > 0) apply_line(&sc.lines[0]); } while (0)
    /* enter the scene bar.script/bar.pointer; scenes that cannot be found are skipped */
    #define BAR_ENTER() do { \
        sheets_load("scene");                  /* gone after days 6 and 13; otherwise already there */ \
        for (int g_ = 0; g_ < 64 && bar.phase == BAR_SCENE; g_++) { \
            int a_, e_; script_free(&sc); \
            snprintf(path, sizeof path, "romfs:/scripts/%s/%s.txt", SCR_DIR, bar.script); \
            if (script_load(&sc, path) > 0 && script_segment(&sc, bar.pointer, &a_, &e_) == 0) { \
                seg_s = a_; seg_e = e_; li = a_; reveal = 0; apply_line(&sc.lines[li]); cue_load(&sc, a_, e_); \
                for (int l_ = a_; l_ < e_; l_++) { if (sc.lines[l_].has_step) bar_note_step(&bar, sc.lines[l_].next_step); \
                    if (sc.lines[l_].has_client) bar_note_client(&bar, sc.lines[l_].next_client); \
                    if (sc.lines[l_].juke) bar_note_juke(&bar); } \
                break; } \
            bar_scene_done(&bar, 0); } \
        if (bar.phase == BAR_MIX) mix_reset_all(); } while (0)
    /* can Jill keep her mind on the orders today? */
    #define JILL_MIND(day_) do { const char *n_ = focus_need(day_); bar_seed((unsigned)time(NULL)); ctx_set(&bar.ctx, "distracted", n_ && !have_flag(n_) ? "1" : "0"); } while (0)
    #define BAR_START() do { juke_on = 0; nstage = 0; mix_reset_all(); served_msg[0] = 0; JILL_MIND(hub_day); \
        bar_next_day(&bar, &story, hub_day, hub_day == 1 ? 0 : 1, 1); BAR_ENTER(); } while (0)      /* earlier choices stay */
    /* enter the apartment hub for a day (phone locked) */
    #define HUB_ENTER(day_) do { hub_day = (day_); phone_state = 0; ph_sel = -1; app_news = apps_news_on(hub_day); hub_msg[0] = 0; sheets_free("title"); sheets_load("hub"); sheets_load("phone"); mode = MODE_HUB; come_home(hub_day); } while (0)
    /* New Game Plus: the story and the bills start over; money, shop items and career stay (the game's newgame_reset without its freshnew_reset) */
    #define NG_RESET() do { static const char *const KEEP_[4] = { "streamingsong", "shooterdone", "framebar", "wallpaperbar" }; int kept_ = 0; for (int k_ = 0; k_ < 4; k_++) { kept_ |= ctx_on(KEEP_[k_]) << k_; } ctx_clear(&bar.ctx); \
        for (int k_ = 0; k_ < 4; k_++) { if (kept_ & 1 << k_) ctx_set(&bar.ctx, KEEP_[k_], "1"); } ctx_set(&bar.ctx, "ngplus_flag", "1"); bills = 0; nstage = 0; served_msg[0] = 0; mix_reset_all(); hub_day = 0; phone_state = 0; \
        bar_next_day(&bar, &story, 0, 1, 0); } while (0)
    #define NG_GO() do { sheets_free("title"); sheets_free("brk"); sheets_free("phone"); sheets_free("hub"); NG_RESET(); mode = 3; BAR_ENTER(); } while (0)
    /* after the endings: the break screen, where the finished game can be saved for later.  BAR_DONE on day 0 is that save. */
    #define NG_BREAK() do { sheets_free("end"); sheets_free("cred"); script_free(&sc); li = 0; NG_RESET(); bar.phase = BAR_DONE; \
        sheets_load("brk"); brk_sel = 0; brk_ng = 1; brk_in = brk_out = 0; mode = MODE_BREAK; } while (0)
    /* the next day begins at home, except day 6: Jill spent the night at the bar, so it begins on the break screen */
    #define DAY_ENTER(day_) do { int d_ = (day_); \
        if (d_ == 6) { hub_day = 6; phone_state = 0; sheets_free("title"); sheets_free("hub"); sheets_free("phone"); sheets_load("scene"); nstage = 0; \
            bar_next_day(&bar, &story, 6, 1, 1); bar.phase = BAR_BREAK; mode = 3; } \
        else if (d_ == 0) NG_GO(); \
        else HUB_ENTER(d_); } while (0)
    /* days 6 and 13 outside the bar */
    int boot_art = 0;
    /* the end of the game */
    Endings en; memset(&en, 0, sizeof en); EndPic en_pic = END_NONE;
    int en_s = 0, en_e = 0, en_card = 0, cr_talk = -1, cr_t = 0, over_t = 0; float cr_y = 0;
    #define TO_TITLE() do { sheets_free("end"); sheets_free("cred"); script_free(&sc); li = 0; mode = MODE_TITLE; title_prompt = 0; TITLE_ART(); } while (0)
    #define END_GO() do { int p_; en_pic = endings_next(&en, &p_); \
        if (en_pic != END_NONE && script_segment(&sc, p_, &en_s, &en_e) == 0) { li = en_s; reveal = 0; en_card = 120; } else NG_BREAK(); } while (0)
    #define END_START() do { sheets_free("cred"); sheets_load("end"); script_free(&sc); nstage = 0; \
        endings_start(&en, &bar.ctx, (bills & 4) != 0); mode = MODE_ENDING; \
        snprintf(path, sizeof path, "romfs:/scripts/%s/epilogues.txt", SCR_DIR); \
        if (script_load(&sc, path) > 0) END_GO(); else TO_TITLE(); } while (0)
    int sun_s = 0, sun_e = 0, chapter = 0, chapter_t = 0;
    #define SUN_SCENE(ptr_) do { int a_, e_; if (script_segment(&sc, (ptr_), &a_, &e_) == 0) { sun_picking = 0; sun_s = a_; sun_e = e_; li = a_; reveal = 0; apply_line(&sc.lines[li]); sunday_tags(&sc.lines[li], 0); } } while (0)
    #define SUN_GO() do { int p_; SunPlace was_ = sun.place; SunStep k_ = sunday_next(&sun, &p_); \
        if (sun.place != was_) { sun_fade = 24; call_pic = call_out = 0; } \
        if (k_ == SUN_PLAY) SUN_SCENE(p_); \
        else if (k_ == SUN_PICK) { sun_picking = 1; if (!sunday_can_pick(&sun, (SunPick)sun_sel)) sun_sel = PICK_DORO; } \
        else { if (sun.drunk) ctx_set(&bar.ctx, "jilldrunk1", "1"); sheets_free("sun"); sheets_load("chap"); \
            chapter = sun.day == 6 ? 2 : 3; chapter_t = 0; mode = MODE_CHAPTER; } } while (0)
    #define SUN_START(day_) do { int d_ = (day_); const char *s1_ = ctx_get(&bar.ctx, "stel1"), *s2_ = ctx_get(&bar.ctx, "stel2"); \
        script_free(&sc); snprintf(path, sizeof path, "romfs:/scripts/%s/script%d.txt", SCR_DIR, d_); script_load(&sc, path); \
        nstage = 0; sheets_free("phone"); sheets_free("book"); sheets_free("brk"); sheets_free("scene"); sheets_load("sun");   /* the bar's art does not fit beside this */ \
        mode = MODE_SUNDAY; sun_fade = 24; \
        dare_who[0][0] = dare_who[1][0] = 0; dare_act = 0; call_pic = call_out = 0; jill_sip = dana_sip = 0; dana_wait = 90; sun_sel = PICK_DORO; \
        sunday_start(&sun, d_, s1_ && s2_ && !strcmp(s1_, "right") && !strcmp(s2_, "right")); SUN_GO(); } while (0)
    #define SV_OPEN(state_, ret_) do { sheets_load("phone"); if ((ret_) != MODE_HUB) sheets_load("brk"); sv_state = (state_); sv_return = (ret_); sv_page = 0; sv_sel = 0; sv_msg[0] = 0; mode = MODE_SAVE; sv_refresh(0); } while (0)
    /* write the current bar shift into a slot */
    #define SV_SAVE(slot_) do { static SaveData sd_; static Bar tmp_; tmp_ = bar; \
        if (sv_return == MODE_HUB || sv_return == MODE_RESULTS) { memset(&tmp_, 0, sizeof tmp_); tmp_.ctx = bar.ctx; tmp_.story = &story; tmp_.phase = BAR_DONE; tmp_.drunk = -1; \
            tmp_.day = sv_return == MODE_HUB ? hub_day : bar.day < 19 ? bar.day + 1 : 19; } /* after a shift: home, next day */ \
        save_capture(&sd_, &tmp_, audio_on ? audio_core()->volume : 256, (long long)time(NULL)); sd_.funds = funds; sd_.owned = owned; sd_.career = career; sd_.bills = bills; sd_.wall = camo.wall; sd_.table = camo.table; sd_.camo = camo.owned; \
        for (int g_ = 0; g_ < nstage; g_++) if (stage[g_].gone) stage_drop(g_--); \
        sd_.nactors = sv_return == MODE_HUB || sv_return == MODE_RESULTS ? 0 : (nstage < SAVE_MAX_ACTORS ? nstage : SAVE_MAX_ACTORS); \
        for (int a_ = 0; a_ < sd_.nactors; a_++) { snprintf(sd_.actors[a_].obj, sizeof sd_.actors[a_].obj, "%s", chrs[stage[a_].chr].obj); \
            sd_.actors[a_].x = stage[a_].x; snprintf(sd_.actors[a_].face, sizeof sd_.actors[a_].face, "%s", stage[a_].face); } \
        if (save_write(SAVE_DIR, (slot_), &sd_) == 0) { audio_sfx("buttonclick"); snprintf(sv_msg, sizeof sv_msg, "%s", str_savedone); sv_refresh(sv_page); } \
        else { snprintf(sv_msg, sizeof sv_msg, "%s", T("Could not write the save. Is the SD card writable?")); } \
        sv_state = 3; } while (0)
    /* resume a shift from a slot */
    #define SV_LOAD(slot_) do { static SaveData sd_; \
        if (save_read(SAVE_DIR, (slot_), &sd_) == 0 && save_apply(&sd_, &bar, &story) == 0) { \
            nstage = 0; textlog_clear(&tlog); sheets_free("brk"); \
            for (int a_ = 0; a_ < sd_.nactors; a_++) { stage_show(sd_.actors[a_].obj, sd_.actors[a_].x); \
                if (nstage > 0 && !strcmp(chrs[stage[nstage - 1].chr].obj, sd_.actors[a_].obj)) { snprintf(stage[nstage - 1].face, sizeof stage[0].face, "%s", sd_.actors[a_].face); stage_resolve(&stage[nstage - 1]); stage[nstage - 1].fade = FADE_FULL; } } \
            mix_reset_all(); served_msg[0] = 0; \
            funds = sd_.funds; owned = sd_.owned; career = sd_.career; bills = sd_.bills; camo.wall = sd_.wall; camo.table = sd_.table; camo.owned = sd_.camo; sv_state = 0; JILL_MIND(bar.day); \
            if (bar.phase == BAR_DONE) { DAY_ENTER(bar.day); } \
            else { sheets_free("title"); sheets_free("phone"); sheets_free("hub"); mode = 3; BAR_ENTER(); juke_on = juke_was_set(&sc, seg_s, seg_e); } \
        } else { snprintf(sv_msg, sizeof sv_msg, "%s", T("Nothing to load in that slot.")); sv_state = 3; } } while (0)
    if (ok) LOAD_SCRIPT();
    /* launch: the two logos, the Glitch City cutscene, then "click to start" on the title */
    settings_apply();
    if (ok && r_logo.first >= 0) { title_prompt = 1; if (r_boot[0].first >= 0) { mode = MODE_BOOT; sheets_load("boot"); boot_art = 1; trans = MOSAIC_FRAMES / 2; } else mode = MODE_TITLE; }

    while (aptMainLoop()) {
        hidScanInput();
        tick++;
        u32 kd = hidKeysDown(); const u32 kd0 = kd;
        if (quit_app) break;
        /* may the place change now?  The first time this starts the mosaic and says no; when the screen is black the same press comes again and it says yes */
        #define MID (MOSAIC_FRAMES / 2)
        #define WIPE() (!(VA11_WIPES) || (trans >= MID && trans <= MID + 3) || (trans ? 0 : (hidTouchRead(&touch_was), wipe_kd = kd0, trans_to = -1, trans = 1, 0)))
        touch_again = 0;
        if (trans && trans_to < 0) {
            kd = 0;
            if (++trans == MID) { kd = wipe_kd; touch_again = 1; }
            if (trans >= MOSAIC_FRAMES) trans = trans_to = 0;
        }
        if ((kd & KEY_START) && mode != MODE_SHMUP) {                  /* START: back to the title screen; on the title it quits */
            if (mode == MODE_TITLE || !ok || r_logo.first < 0) break;
            if (mode != MODE_BOOT && mode != MODE_INTRO && !WIPE()) kd = 0; else {
            if (trans_to >= 0) trans = 0;
            ae_close(); mode = MODE_TITLE; title_prompt = 0; ngpop = 0; preview_stop(); sheets_free("mus"); juke_small = 0; jb_shift = 0; popup_open = 0; crt_ask = 0; if (crt_t) { crt_t = 0; shmup_close(); } sheets_free("sun"); sheets_free("chap"); sheets_free("end"); sheets_free("cred"); sheets_free("anna"); sheets_free("brk"); sheets_free("book"); sheets_free("phone"); sheets_free("hub"); TITLE_ART(); }
        }
        if (ok && (mode == 0 || mode == 3 || mode == MODE_ANNA)) {
            pics_tick();
            if (pic_hold > 0) { pic_hold--; kd = 0; }                  /* a picture plays: the buttons wait */
        }
        if (trans && trans_to >= 0) {                                  /* the mosaic: input waits, the screen changes half way */
            kd = 0;
            if (++trans == MOSAIC_FRAMES / 2) {
                if (mode == MODE_BOOT && trans_to == MODE_BOOT) boot_step = 1;      /* the first logo gives way to the second */
                mode = trans_to; boot_t = 0;
                if (mode == MODE_INTRO) { ipage = 0; intro_text = 0; intro_dark = 10; trans = 0; }      /* the city comes out of the dark by itself, as on the PC */
                /* the logo sheet stays loaded: it is small, and emulators can show its old picture in the next sheet */
            }
            if (trans >= MOSAIC_FRAMES) trans = 0;
        }
        #define MOSAIC_TO(m_) do { if (!trans) { trans = 1; trans_to = (m_); } } while (0)
        if (ok && !trans && mode == MODE_BOOT) {
            boot_t++;
            if (kd & (KEY_A | KEY_TOUCH)) { MOSAIC_TO(MODE_TITLE); kd = 0; }          /* a tap skips the whole opening */
            else if (boot_t >= 150) { if (boot_step == 0) MOSAIC_TO(MODE_BOOT); else MOSAIC_TO(intro_txt[1] ? MODE_INTRO : MODE_TITLE); }
        }
        if (shaking) shake_t++;
        fx_tick();
        {   /* sounds of screens that open and close */
            static int was = -1, was_mix, was_open;
            int mix_now = ok && mode == 3 && bar.phase == BAR_MIX, open_now = mode == MODE_HUB && phone_state == 1;
            if (mix_now && !was_mix) audio_sfx("boot_up");                                                /* the recipe book */
            if (mode == 4 && was != 4) sheets_load("mus");
            if (was == 4 && mode != 4) { preview_stop(); sheets_free("mus"); }
            if (mode == 4 && was != 4 && jb_shift) audio_sfx("boot_up");                                 /* the jukebox at work */
            if (open_now && !was_open && was == MODE_HUB) audio_sfx("boot_up");                          /* the phone comes on */
            if (mode == MODE_HUB && (was == MODE_NEWS || was == MODE_FEED || was == MODE_CAMO || was == MODE_MUSIC || was == MODE_SAVE)) audio_sfx("cancel_sound");
            if (mode == MODE_BREAK && was == MODE_SAVE) audio_sfx("buttonnoclick");
            was = mode; if (mode != MODE_SAVE) was_mix = mix_now; was_open = open_now;
        }

        /* the log of past lines: SELECT or Up opens it over a conversation; at the mixer only SELECT, as the pad turns the book's pages there */
        if (mode == MODE_TITLE) textlog_clear(&tlog);
        if (juke_small && (mode != 3 || !juke_ready())) small_open(0);
        if (ok && mode == 3 && juke_ready() && !trans && !tlog.open && !hack_t && !white_t && !shaking && drag < 0 && !dev_tools) {      /* the bar's small player */
            touchPosition tp; touch_read(&tp);
            if (juke_small) { small_input(kd, tp.px, tp.py); kd = 0; }
            else if ((kd & KEY_Y) || ((kd & KEY_TOUCH) && tp.px >= 298 && tp.py >= 60 && tp.py < 104)) { small_open(1); kd = 0; }
        }
        if (tlog.open) {
            static int held; u32 kh = hidKeysHeld();
            tlog.t++;
            held = kh & (KEY_DUP | KEY_CPAD_UP | KEY_DDOWN | KEY_CPAD_DOWN) ? held + 1 : 0;
            int go = held == 1 || (held > 20 && held % 5 == 0), shut = (kd & (KEY_A | KEY_B | KEY_SELECT | KEY_TOUCH)) != 0;
            if (go && (kh & (KEY_DUP | KEY_CPAD_UP))) textlog_up(&tlog);
            else if (go && !textlog_down(&tlog) && held == 1) shut = 1;             /* down from the newest lines leaves, as the mouse wheel does on PC */
            if (shut) { textlog_close(&tlog); audio_sfx("loghide"); held = 0; }
            kd = 0;
        } else if (ok && sc.count && !trans && !hack_t && !(mode == 3 && white_t) && !shaking && drag < 0) {
            int talk = (mode == 3 && bar.phase == BAR_SCENE) || (mode == MODE_ANNA && !an_asking) || (mode == MODE_SUNDAY && !sun_picking) || (mode == MODE_ENDING && !en_card);
            if ((talk && (kd & (KEY_DUP | KEY_SELECT))) || (mode == 3 && bar.phase == BAR_MIX && (kd & KEY_SELECT))) if (!dev_tools) { textlog_open(&tlog); audio_sfx("logshow"); kd = 0; }
        }

        #define LEAVING (ok && mode == 3 && (bar.phase == BAR_BREAK || bar.phase == BAR_DONE || (bar.phase == BAR_SCENE && sunday_is_call(bar.day, bar.client, bar.stage))))
        const int stay = LEAVING && !WIPE();                          /* the bar stays in view while the mosaic closes */
        if (stay) kd = 0;
        if (ok && !stay && mode == 3 && bar.phase == BAR_BREAK) {
            sheets_free("phone"); sheets_load("brk"); sheets_load("bump"); brk_sel = 0; brk_ng = 0; brk_in = 1; brk_skip = brk_out = 0; mode = MODE_BREAK; audio_sfx("calicomp_startup"); kd = 0;
        }
        if (mode == 3 && bar.phase == BAR_SCENE && (kd & (KEY_L | KEY_R))) tv_turn(&tv, (kd & KEY_R) ? 1 : -1);

        /* the shift is over: work out the pay as the game's results screen does */
        if (ok && !stay && mode == 3 && bar.phase == BAR_DONE && bar.fired) {            /* sent home for good */
            sheets_free("phone"); sheets_free("book"); sheets_free("scene"); sheets_load("end"); mode = MODE_GAMEOVER; over_t = 0; kd = 0;
        }
        if (ok && !stay && mode == 3 && bar.phase == BAR_DONE && bar.day == 19) {        /* the last day has no pay: the credits, then the endings */
            sheets_free("phone"); sheets_free("book"); sheets_free("brk"); sheets_free("scene"); sheets_load("cred");
            script_free(&sc); li = 0; nstage = 0; mode = MODE_CREDITS; cr_t = 0; cr_y = 0; cr_talk = -1; kd = 0;
            if (!game_done) { game_done = 1; settings_save(); }
        }
        if (ok && !stay && mode == 3 && bar.phase == BAR_DONE && bar.day == 0) { if (ng_plus()) trophy(TR_NGPLUS); script_free(&sc); li = 0; nstage = 0; chapter_card = 90; HUB_ENTER(1); kd = 0; }   /* Jill woke up: day one */
        if (ok && !stay && mode == 3 && bar.phase == BAR_DONE && bar.day < 0) {          /* a prologue chapter ends: on to the next, then the title */
            if (bar.day > -4) { hub_day = bar.day - 1; BAR_START(); }
            else { mode = MODE_TITLE; TITLE_ART(); }
        }
        if (ok && !stay && mode == 3 && bar.phase == BAR_DONE && (bar.day == 6 || bar.day == 13)) { SUN_START(bar.day); kd = 0; }   /* no shift on these days: the story goes on elsewhere */
        if (ok && !stay && mode == 3 && bar.phase == BAR_SCENE && sunday_is_call(bar.day, bar.client, bar.stage)) {      /* a call in the back room: BAR_ENTER has found its scene */
            nstage = 0; sheets_free("phone"); sheets_free("book"); sheets_free("brk"); sheets_free("scene"); sheets_load("sun");
            sunday_start_call(&sun, bar.day); sun_picking = 0; call_pic = call_out = 0; sun_fade = 24; served_msg[0] = 0;
            sun_s = seg_s; sun_e = seg_e; li = sun_s; reveal = 0; sunday_tags(&sc.lines[li], 0); mode = MODE_SUNDAY; kd = 0;
        }
        if (ok && !stay && mode == 3 && bar.phase == BAR_DONE) {
            static const int BONUS[20] = { 0, 500, 300, 300, 400, 300, 0, 500, 300, 300, 500, 300, 300, 0, 300, 300, 300, 300, 600, 0 };
            res_mistakes = bar.mistakes;
            if (bar.day > 0) {                                                     /* the chain of flawless days: sixteen in one game */
                int chain = ctx_get(&bar.ctx, "flawless_chain") ? atoi(ctx_get(&bar.ctx, "flawless_chain")) : 0;
                if (bar.day == 1) chain = 0;                                       /* the game starts counting in the first morning */
                if (!bar.mistakes) { trophy(TR_FLAWLESS_DAY); if (++chain >= 16) trophy(TR_FLAWLESS_GAME); }
                else if (bar.mistakes > 6) chain = 0;
                ctx_set_int(&bar.ctx, "flawless_chain", chain);
            }
            res_pct = bar.mistakes >= 6 ? 0 : (6 - bar.mistakes) * 5;
            res_pay = bar.earned * res_pct / 100;
            res_flawless = bar.mistakes == 0 ? 500 : 0;
            res_bonus = bar.day >= 0 && bar.day < 20 ? BONUS[bar.day] : 0;
            res_total = bar.tips + res_pay + res_flawless + res_bonus;
            funds += res_total; career += bar.earned + bar.tips;
            sheets_free("phone"); mode = MODE_RESULTS;
        }
        if (ok) {                                      /* music follows the screen */
            if (mode == MODE_TITLE || mode == MODE_TROPHIES) bgm("hopes_and_dreams_city_ed");
            else if (mode == MODE_BOOT) bgm(NULL);
            else if (mode == MODE_SETTINGS && set_return == MODE_HUB) bgm_home();
            else if (mode == MODE_INTRO) bgm("intro_edit");
            else if (mode == MODE_HUB || mode == MODE_NEWS || mode == MODE_FEED || mode == MODE_CAMO) bgm_home();
            else if (mode == MODE_SHMUP) bgm(shmup_music(&sm) ? "stage_theme" : NULL);
            else if (mode == MODE_SHOP) bgm("jc_eltons");
            else if (mode == MODE_ANNA) bgm(anna_music ? "truth" : NULL);
            else if (mode == MODE_SUNDAY) bgm(sun.place == SUN_BALCONY ? "youve_got_me" : sun.day == 8 || sun.day == 9 ? "where_do_i_go_from_here" : "friendly_conversation_loop");
            else if (mode == MODE_CHAPTER) bgm(chapter == 2 ? "transition_1" : "transition_2");
            else if (mode == MODE_CREDITS) bgm("believe_in_me_who_believes_in_you");
            else if (mode == MODE_GAMEOVER) bgm("better_luck_next_time");
            else if (mode == MODE_ENDING) {                               /* silence until the picture comes */
                int seen = 0; for (int k = en_s; !en_card && k <= li && k < en_e; k++) if (sc.lines[k].nshow) seen = 1;
                if (seen) bgm(en_pic == END_CONCERT ? "your_love_is_a_drug" : "until_we_meet_again"); else bgm(NULL);
            }
            else if (mode == MODE_RESULTS) bgm("another_satisfied_customer_loop");
            else if (mode == MODE_BREAK && brk_ng) bgm("another_satisfied_customer_loop");
            else if (mode == 3 && bar.day == 0 && ng_plus()) bgm(bar.stage == -2 ? NULL : "dusk");      /* the dream, then silence */
            else if (mode == 3 && bar.day == 19) last_day_music(&sc, li);
            else if (mode == 3) bar_music(bar.day);
            if (mode == 3) stream_music();
        }
        if (chapter_card > 0) chapter_card--;

        if (mode == MODE_TITLE) dev_tools = 0;
        rm_bottle = NULL;
        if (!(mode == 2 || (mode == 3 && bar.phase == BAR_MIX))) drag = -1;
        if (mode == 2 || (mode == 3 && bar.phase == BAR_MIX)) {      /* the book is on the top screen: the pad and L/R work it */
            sheets_load("book");
            bk_input(kd, !shaking && !mx_done);
            if (rm_bottle) kd &= ~KEY_A;
            kd &= ~(KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT | KEY_L | KEY_R | KEY_B);
        }
        if (ok && mode == MODE_TITLE && (kd & KEY_SELECT)) { mode = 0; dev_tools = 1; sheets_free("title"); sheets_load("scene"); }   /* developer screens */
        else if (ok && dev_tools && mode < MODE_TITLE && !jb_shift && (kd & KEY_SELECT)) {                 /* dialogue -> recipe book -> mixer -> bar shift -> jukebox */
            int prev = mode;
            do mode = (mode + 1) % 5; while (mode == 3 && !story.n);
            if (mode == 1) sheets_load("book");
            if (prev == 1) sheets_free("book");
            if (mode == 2) mix_reset_all();
            if (mode == 3) BAR_START();
            if (prev == 3 && mode == 0) LOAD_SCRIPT();
        }
        if (boot_art && mode != MODE_BOOT) { boot_art = 0; sheets_free("boot"); }      /* the launch logos are never shown again */
        slots_avail = mode == 2 ? 2 : (mode == 3 && bar.phase == BAR_MIX) ? bar_slots(&bar) : 1;
        int bar_scene = ok && mode == 3 && bar.phase == BAR_SCENE && sc.count > 0 && !LEAVING;
        int mixer_mode = ok && (mode == 2 || (mode == 3 && bar.phase == BAR_MIX));
        int scene_mode = ok && ((mode == 0 && sc.count) || bar_scene);

        if (ok && mode == MODE_TITLE) {
            touchPosition tp; touch_read(&tp);
            int pick = -1, opt = -1;
            if (ngpop) {                                                /* a word of welcome, then day one */
                if (ngpop < 60) ngpop++;
                if (ngpop > 24 && (kd & (KEY_A | KEY_TOUCH)) && WIPE()) { ngpop = 0; title_msg[0] = 0; funds = 0; owned = 0; career = 0; bills = 0; memset(&camo, 0, sizeof camo); ctx_clear(&bar.ctx); chapter_card = 90; audio_sfx("buttonclick"); HUB_ENTER(1); }
                kd = 0;
            }
            if (title_prompt) { if (kd & (KEY_A | KEY_TOUCH)) { title_prompt = 0; audio_sfx("click_to_start"); } kd = 0; }
            if (kd & KEY_X) plus_open ^= 1;
            if (plus_open) {                                            /* the two story sections */
                if (kd & (KEY_DDOWN | KEY_DRIGHT)) plus_sel = (plus_sel + 1) % 3;
                if (kd & (KEY_DUP | KEY_DLEFT)) plus_sel = (plus_sel + 2) % 3;
                if (kd & KEY_A) opt = plus_sel;
                if (kd & KEY_B) plus_open = 0;
                if (kd & KEY_TOUCH) {
                    if (tp.px < 40 && tp.py < 34) plus_open = 0;                                     /* the minus sign closes it */
                    else if (tp.py < 36 && tp.px >= 44 && (tp.px - 44) % 92 < 88) opt = plus_sel = (tp.px - 44) / 92 % 3;
                }
                kd &= ~(KEY_A | KEY_TOUCH | KEY_DLEFT | KEY_DRIGHT | KEY_DUP | KEY_DDOWN);   /* the main menu is not used while this is open */
                if (opt >= 0 && !WIPE()) opt = -1;
                if (opt == 0) {                                          /* the three prologue shifts, days -2..-4 to the game */
                    plus_open = 0; title_msg[0] = 0; funds = 0; owned = 0; career = 0; bills = 0; memset(&camo, 0, sizeof camo); ctx_clear(&bar.ctx); hub_day = -2;
                    sheets_free("title"); mode = 3; BAR_START();
                } else if (opt == 2) {                                   /* what comes before day one: New Game goes straight to that day */
                    plus_open = 0; title_msg[0] = 0; funds = 0; owned = 0; career = 0; bills = 0; memset(&camo, 0, sizeof camo); ctx_clear(&bar.ctx); hub_day = 0; nstage = 0; served_msg[0] = 0; mix_reset_all();
                    sheets_free("title"); bar_next_day(&bar, &story, 0, 1, 0); mode = 3; BAR_ENTER();
                } else if (opt == 1) {                                   /* Anna's chapter */
                    script_free(&sc);
                    if (script_load(&sc, lang ? "romfs:/scripts/rus/1.2/anna.txt" : "romfs:/scripts/eng/1.2/anna.txt") > 0) {
                        unsigned asked = 0; FILE *af = fopen(ANNA_FILE, "r");
                        if (af) { if (fscanf(af, "%u", &asked) != 1) asked = 0; fclose(af); }
                        plus_open = 0; sheets_free("title"); sheets_load("scene"); sheets_load("anna"); mode = MODE_ANNA; nstage = 0; anna_music = 0;
                        anna_start(&anna, asked); ANNA_GO();
                    }
                }
            } else if ((kd & KEY_TOUCH) && tp.px < 40 && tp.py < 34) { plus_open = 1; kd &= ~KEY_TOUCH; }
            /* the four big buttons, and above them 4 = the + and 5 = the trophies */
            if (kd & KEY_DRIGHT) tsel = tsel > 3 ? 9 - tsel : (tsel + 1) % 4;
            if (kd & KEY_DLEFT) tsel = tsel > 3 ? 9 - tsel : (tsel + 3) % 4;
            if (kd & KEY_DUP) tsel = (tsel + 4) % 6;                    /* two in a row, three rows */
            if (kd & KEY_DDOWN) tsel = (tsel + 2) % 6;
            if (kd & KEY_A) { if (tsel == 4) { plus_open = 1; audio_sfx("buttonclick"); } else pick = tsel; }
            if (kd & KEY_TOUCH) {                                       /* bottom screen: four big buttons, 2 x 2 */
                int col = tp.px >= 160, row = tp.py >= 120;
                if (tp.py >= 40 && tp.py < 220) { pick = row * 2 + col; tsel = pick; }
            }
            if (!plus_open && (pick == 5 || (kd & KEY_Y) || ((kd & KEY_TOUCH) && tp.px >= 280 && tp.py < 36))) { tro_sel = 0; mode = MODE_TROPHIES; audio_sfx("buttonclick"); }
            else if (pick == 0) { ngpop = 1; audio_sfx("buttonclick"); }                    /* New Game: straight to day one, at home */
            else if (pick == 1) { if (WIPE()) SV_OPEN(2, MODE_TITLE); }
            else if (pick == 2) { set_return = MODE_TITLE; set_row = 0; mode = MODE_SETTINGS; }
            else if (pick == 3) quit_app = 1;
        } else if (ok && mode == MODE_TROPHIES) {
            touchPosition tp; touch_read(&tp);
            if (trophies_input(kd, tp.px, tp.py)) { mode = MODE_TITLE; audio_sfx("buttonclick"); }
        } else if (ok && mode == MODE_SAVE) {
            touchPosition tp; touch_read(&tp);
            int slot = -1, back = (kd & KEY_B) != 0, home = 0;
            int touched = (kd & KEY_TOUCH) != 0;
            if (touched && tp.py >= (int)PH_NAV_Y) { if (tp.px >= 78 && tp.px < 133) back = 1; else if (tp.px >= 133 && tp.px < 187) home = 1; }   /* the phone's back / home buttons */
            if (sv_state == 0) {
                if ((kd & KEY_DUP) || (kd & KEY_DDOWN)) sv_sel ^= 1;
                int pick = -1;
                if (kd & KEY_A) pick = sv_sel;
                if (touched && tp.px >= 110 && tp.px < 210) { if (tp.py >= 86 && tp.py < 126) pick = 0; else if (tp.py >= 128 && tp.py < 168) pick = 1; }
                if (pick >= 0) { sv_state = pick == 0 ? 1 : 2; sv_sel = 0; sv_page = 0; sv_refresh(0); }
            } else if (sv_state == 1 || sv_state == 2) {
                if ((kd & KEY_DDOWN) && sv_sel + 1 < SAVE_PER_PAGE) sv_sel++;
                if ((kd & KEY_DUP) && sv_sel > 0) sv_sel--;
                if ((kd & (KEY_R | KEY_DRIGHT)) && sv_page + 1 < SAVE_PAGES) { sv_page++; sv_refresh(sv_page); }
                if ((kd & (KEY_L | KEY_DLEFT)) && sv_page > 0) { sv_page--; sv_refresh(sv_page); }
                if (kd & KEY_A) slot = sv_page * SAVE_PER_PAGE + sv_sel;
                if (touched && tp.py < (int)PH_NAV_Y) {
                    if (tp.py >= (int)PH_TAB_Y && tp.py < (int)PH_TAB_Y + PH_TAB_H + 4) {
                        int pg = (int)((tp.px - PH_TAB_X) / PH_TAB_W);
                        if (tp.px >= PH_TAB_X && pg >= 0 && pg < SAVE_PAGES) { sv_page = pg; sv_refresh(pg); }
                    } else if (tp.px >= (int)PH_ROW_X && tp.px < (int)PH_ROW_X + PH_ROW_W) {
                        for (int row = 0; row < SAVE_PER_PAGE; row++)
                            if (tp.py >= (int)(ph_row_cy(row) - 18) && tp.py < (int)(ph_row_cy(row) + 17)) { sv_sel = row; slot = sv_page * SAVE_PER_PAGE + row; }
                    }
                }
                if (slot >= 0) { if (sv_state == 1 && sv_return != MODE_TITLE) { SV_SAVE(slot); } else if (!sv_info[slot].valid || WIPE()) { SV_LOAD(slot); } }
            } else if (kd & (KEY_A | KEY_B | KEY_TOUCH)) {                       /* message: back to where we came from */
                home = 1; back = 0;
            }
            if (mode == MODE_SAVE && sv_state != 3 && back) { if (sv_state == 0 || sv_return == MODE_TITLE) home = 1; else sv_state = 0; }   /* back: one step up; from the first screen it closes the phone.  The title only loads: no game runs there to be saved */
            if (mode == MODE_SAVE && home && (sv_return != MODE_TITLE || WIPE())) { mode = sv_return; sv_state = 0; if (mode != MODE_HUB) sheets_free("phone"); if (mode != MODE_BREAK) sheets_free("brk"); if (mode == MODE_TITLE) TITLE_ART(); }
        } else if (ok && mode == MODE_ANNA && an_asking) {
            touchPosition tp; touch_read(&tp);
            int act = -1;
            if (kd & KEY_DUP) an_sel = (an_sel + an_n - 1) % an_n;
            if (kd & KEY_DDOWN) an_sel = (an_sel + 1) % an_n;
            if (kd & KEY_A) act = an_sel;
            if ((kd & KEY_TOUCH) && tp.px >= 10 && tp.px < 310 && tp.py >= 40 && (tp.py - 40) / 56 < an_n && (tp.py - 40) % 56 < 48) act = (tp.py - 40) / 56;
            if (act >= 0) {
                int p = anna_ask(&anna, an_q[act]);
                mkdir("sdmc:/3ds", 0777); mkdir("sdmc:/3ds/va11ds", 0777); mkdir(SAVE_DIR, 0777);
                FILE *af = fopen(ANNA_FILE, "w"); if (af) { fprintf(af, "%u\n", anna.asked); fclose(af); }
                audio_sfx("buttonclick"); ANNA_PLAY_SCENE(p);
            }
        } else if (ok && mode == MODE_ANNA) {
            const DLine *l = &sc.lines[li];
            touchPosition tp; touch_read(&tp);
            int an_leaves = 0;
            if (li + 1 >= an_e) {                                 /* was that her last scene? */
                Anna a_ = anna; int has = 0, step = 0, p_, q_[3], n_;
                for (int k = an_s; k < an_e; k++) if (sc.lines[k].has_step) { has = 1; step = sc.lines[k].next_step; }
                anna_scene_done(&a_, has, step); an_leaves = anna_next(&a_, &p_, q_, &n_) == ANNA_END;
            }
            if (kd & (KEY_A | KEY_TOUCH)) {
                if (utf8_prefix(l->text, (int)reveal) < strlen(l->text)) reveal = 1e9f;
                else if (an_leaves && !WIPE()) {}
                else if (LOG_LINE(l), li + 1 < an_e) { li++; reveal = 0; apply_line(&sc.lines[li]); }
                else {
                    int has = 0, step = 0;
                    for (int k = an_s; k < an_e; k++) if (sc.lines[k].has_step) { has = 1; step = sc.lines[k].next_step; }
                    anna_scene_done(&anna, has, step); ANNA_GO();
                }
            }
            if ((kd & KEY_B) && li > an_s) { li--; stage_back(&sc.lines[li]); textlog_undo(&tlog); reveal = 1e9f; }
            reveal += pic_hold ? 0 : 1.2f;
        } else if (ok && mode == MODE_GAMEOVER) {
            if (++over_t > 30 && (kd & (KEY_A | KEY_TOUCH)) && WIPE()) { bar.fired = 0; TO_TITLE(); }
        } else if (ok && mode == MODE_CREDITS) {
            int press = (kd & (KEY_A | KEY_TOUCH)) != 0;
            cr_t++;
            if (cr_talk < 0) {
                if (cr_t > CR_WAIT) cr_y += (hidKeysHeld() & (KEY_A | KEY_TOUCH)) ? 3.0f : 1 / 6.0f;
                if (cr_y >= CR_END) { cr_talk = 0; cr_t = 0; }
            } else if ((cr_t > (cr_talk < 5 ? CR_LINE : 240) || (press && cr_t > 15)) && (cr_talk < 5 || WIPE())) { if (++cr_talk > 5) END_START(); cr_t = 0; }
        } else if (ok && mode == MODE_ENDING && en_card) {
            en_card--;
            if (kd & (KEY_A | KEY_TOUCH)) en_card = 0;
        } else if (ok && mode == MODE_ENDING) {
            const DLine *l = &sc.lines[li];
            int en_leaves = 0;
            if (li + 1 >= en_e) {                                 /* does another ending, or the end, come next? */
                Endings e_ = en; int has = 0, step = 0, p_;
                for (int k = en_s; k < en_e; k++) if (sc.lines[k].has_step) { has = 1; step = sc.lines[k].next_step; }
                endings_scene_done(&e_, has, step); en_leaves = endings_next(&e_, &p_) != en_pic;
            }
            if (kd & (KEY_A | KEY_TOUCH)) {
                if (utf8_prefix(l->text, (int)reveal) < strlen(l->text)) reveal = 1e9f;
                else if (en_leaves && !WIPE()) {}
                else if (LOG_LINE(l), li + 1 < en_e) { li++; reveal = 0; }
                else {
                    int has = 0, step = 0;
                    for (int k = en_s; k < en_e; k++) if (sc.lines[k].has_step) { has = 1; step = sc.lines[k].next_step; }
                    endings_scene_done(&en, has, step); END_GO();
                }
            } else if ((kd & KEY_B) && li > en_s) { li--; stage_back(&sc.lines[li]); textlog_undo(&tlog); reveal = 1e9f; }
            reveal += 1.2f;
        } else if (ok && mode == MODE_CHAPTER) {
            int shown_at = chapter == 2 ? 91 : 241;                     /* when the title is on screen: a press before that brings it up, the next one goes on */
            int press = (kd & (KEY_A | KEY_TOUCH)) != 0, late = chapter_t >= shown_at;
            if ((++chapter_t > 480 || (press && late)) && WIPE()) { sheets_free("chap"); HUB_ENTER(sun.day + 1); }      /* the bar's art comes back with BAR_ENTER */
            else if (press && chapter_t > 15) chapter_t = shown_at;
        } else if (ok && mode == MODE_SUNDAY && sun_picking) {
            touchPosition tp; touch_read(&tp);
            int who = PICK_NONE, seat = 0;
            sunday_clock();
            for (int i = 0; i < 6; i++) {
                if ((int)SEAT[i].pick == sun_sel) seat = i;
                if ((kd & KEY_TOUCH) && abs(tp.px - SEAT_X(i)) <= 42 && abs(tp.py - SEAT_Y(i)) <= 42) who = SEAT[i].pick;
            }
            if (kd & (KEY_DUP | KEY_DDOWN)) seat = (seat + 3) % 6;
            if (kd & KEY_DRIGHT) seat = seat / 3 * 3 + (seat + 1) % 3;
            if (kd & KEY_DLEFT) seat = seat / 3 * 3 + (seat + 2) % 3;
            if (seat == 1) seat = (kd & (KEY_DUP | KEY_DDOWN)) ? 0 : (kd & KEY_DLEFT) ? 0 : 2;      /* Jill cannot pick herself */
            if (SEAT[seat].pick == PICK_DOG && sun.dog_done) seat = (kd & KEY_DLEFT) ? 4 : (kd & KEY_DRIGHT) ? 3 : 4;
            sun_sel = SEAT[seat].pick;
            if (kd & KEY_A) who = sun_sel;
            int p = who ? sunday_pick(&sun, (SunPick)who) : 0;
            if (p) { audio_sfx("buttonclick"); SUN_SCENE(p); }
        } else if (ok && mode == MODE_SUNDAY) {
            const DLine *l = &sc.lines[li];
            touchPosition tp; touch_read(&tp);
            int on_btn = sun.place == SUN_BALCONY && (kd & KEY_TOUCH) && tp.px >= DRINK_X && tp.px < DRINK_X + 141 && tp.py >= DRINK_Y && tp.py < DRINK_Y + 63;
            sunday_clock();
            if (sun.place == SUN_BALCONY && (on_btn || (kd & KEY_Y)) && !jill_sip) {
                int d = sunday_drink(&sun);
                if (d) { audio_sfx(d == 2 ? "opencan" : "sipcan"); jill_sip = 1; }
            }
            size_t total = strlen(l->text);
            int sun_leaves = 0;
            if (li + 1 >= sun_e) {                                /* does the story go on elsewhere after this line? */
                Sunday s_ = sun; int has = 0, step = 0, p_;
                for (int k = sun_s; k < sun_e; k++) if (sc.lines[k].has_step) { has = 1; step = sc.lines[k].next_step; }
                if (sun.day != 6 && sun.day != 13) sun_leaves = 1;
                else { sunday_scene_done(&s_, has, step); SunStep k_ = sunday_next(&s_, &p_); sun_leaves = (k_ != SUN_PLAY && k_ != SUN_PICK) || s_.place != sun.place; }
            }
            if ((kd & KEY_A) || ((kd & KEY_TOUCH) && !on_btn)) {
                if (utf8_prefix(l->text, (int)reveal) < total) reveal = 1e9f;
                else if (sun_leaves && !WIPE()) {}
                else {
                    sunday_tags(l, 1); LOG_LINE(l);
                    if (li + 1 < sun_e) { li++; reveal = 0; apply_line(&sc.lines[li]); sunday_tags(&sc.lines[li], 0); }
                    else if (sun.day != 6 && sun.day != 13) {                /* the call is over: back to the bar */
                        call_pic = call_out = 0; sheets_free("sun"); mode = 3; nstage = 0;
                        bar_scene_done(&bar, sc.lines[seg_e - 1].mix == 1); BAR_ENTER();
                    } else {
                        int has = 0, step = 0;
                        for (int k = sun_s; k < sun_e; k++) if (sc.lines[k].has_step) { has = 1; step = sc.lines[k].next_step; }
                        sunday_scene_done(&sun, has, step); SUN_GO();
                    }
                }
            } else if ((l->late & 3) && utf8_prefix(l->text, (int)reveal) >= total) sunday_tags(l, 1);      /* a picture that comes when the line is out */
            if ((kd & KEY_B) && li > sun_s && mode == MODE_SUNDAY) { li--; stage_back(&sc.lines[li]); textlog_undo(&tlog); reveal = 1e9f; }
            reveal += 1.2f;
        } else if (ok && mode == MODE_HUB && popup_open) {
            if (kd & (KEY_A | KEY_B | KEY_TOUCH)) { popup_open = 0; audio_sfx("buttonclick"); }
        } else if (ok && mode == MODE_BREAK) {
            touchPosition tp; touch_read(&tp);
            int act = -1;
            if (brk_in) {                                             /* the title is written letter by letter; a tap goes past it */
                brk_in++; if (brk_skip) brk_skip++;
                if (!brk_skip && (kd & (KEY_A | KEY_B | KEY_TOUCH | KEY_START))) brk_skip = 1;
                if (brk_skip > 48 || brk_in > 556) brk_in = 0;
                kd = 0;
            } else if (brk_out) {                                     /* "safe to keep playing" */
                if ((++brk_out > 780 || (brk_out > 12 && (kd & (KEY_A | KEY_B | KEY_TOUCH | KEY_START)))) && WIPE()) {
                    brk_out = 0; sheets_free("bump"); sheets_free("brk"); nstage = 0; mode = 3; mix_reset_all(); served_msg[0] = 0;
                    if (bar.day == 6) BAR_START(); else { juke_on = 0; bar_break_done(&bar); BAR_ENTER(); }
                }
                kd = 0;
            }
            if (kd & KEY_DUP) brk_sel = (brk_sel + 2) % 3;
            if (kd & KEY_DDOWN) brk_sel = (brk_sel + 1) % 3;
            if (kd & KEY_A) act = brk_sel;
            if (kd & KEY_X) act = 1;
            if ((kd & KEY_TOUCH) && tp.px >= 60 && tp.px < 260 && tp.py >= 110 && tp.py < 230 && (tp.py - 110) % 40 < 34) act = (tp.py - 110) / 40;
            if ((act == 2 || (act == 0 && brk_ng)) && !WIPE()) act = -1;
            if (act == 0 && brk_ng) { audio_sfx("buttonclick"); NG_GO(); }
            else if (act == 0) { sheets_load("bump"); brk_out = 1; audio_sfx("calicomp_shutdown"); }
            else if (act == 1) SV_OPEN(0, MODE_BREAK);
            else if (act == 2) { sheets_free("bump"); sheets_free("brk"); mode = MODE_TITLE; TITLE_ART(); }
        } else if (ok && mode == MODE_HUB && crt_t) {             /* the curtain on the way to the console's game and back */
            crt_t++;
            if (!crt_t) shmup_close();
            else if (crt_t > 18) { crt_t = 0; shmup_begin(&sm); sm_pause = 0; mode = MODE_SHMUP; }
        } else if (ok && mode == MODE_HUB && crt_ask) {
            touchPosition tp; touch_read(&tp);
            int touched = (kd & KEY_TOUCH) != 0;
            if ((kd & KEY_A) || (touched && in_frect(&CRT_YES, tp.px, tp.py))) { crt_ask = 0; crt_t = 1; shmup_open(); audio_sfx("buttonclick"); }
            else if ((kd & KEY_B) || (touched && in_frect(&CRT_NO, tp.px, tp.py))) { crt_ask = 0; audio_sfx("buttonclick"); }
        } else if (ok && mode == MODE_SHMUP) {
            u32 kh = hidKeysHeld() | kd; unsigned k = 0;
            if (kh & (KEY_DUP | KEY_CPAD_UP)) k |= SHK_UP;
            if (kh & (KEY_DDOWN | KEY_CPAD_DOWN)) k |= SHK_DOWN;
            if (kh & (KEY_DLEFT | KEY_CPAD_LEFT)) k |= SHK_LEFT;
            if (kh & (KEY_DRIGHT | KEY_CPAD_RIGHT)) k |= SHK_RIGHT;
            if (kh & (KEY_A | KEY_X)) k |= SHK_FIRE;
            if (kh & (KEY_L | KEY_R)) k |= SHK_SLOW;
            if (kd & (KEY_A | KEY_START)) k |= SHK_YES;
            if (kd & KEY_B) k |= SHK_NO;
            if (sm.state == SHMUP_PLAY && (kd & KEY_START)) { sm_pause = !sm_pause; audio_sfx("buttonclick"); }
            else if (sm_pause) { if (kd & KEY_B) sm.state = SHMUP_LEAVE; }
            else {
                unsigned snd = shmup_step(&sm, k);
                for (int i = 0; i < 7; i++) if (snd & (1u << i)) audio_sfx(SM_SFX[i]);
            }
            if (sm.done) ctx_set(&bar.ctx, "shooterdone", "1");
            if (sm.state == SHMUP_LEAVE) { mode = MODE_HUB; sm_pause = 0; crt_t = -18; }
        } else if (ok && mode == MODE_HUB) {
            touchPosition tp; touch_read(&tp);
            int touched = (kd & KEY_TOUCH) != 0, act = -1;
            if (touched && tp.px >= 246) { if (in_frect(&HB_WORK, tp.px, tp.py)) act = 0; else if (in_frect(&HB_SHOP, tp.px, tp.py)) act = 1; else if (in_frect(&HB_SET, tp.px, tp.py)) act = 2; else if (in_frect(&HB_EXIT, tp.px, tp.py)) act = 3; }
            if (kd & KEY_Y) act = 0;
            if (crt_ready() && ((kd & KEY_SELECT) || (touched && in_frect(&HB_CRT, tp.px, tp.py)))) { crt_ask = 1; kd = 0; touched = 0; audio_sfx("buttonclick"); }
            if (kd & KEY_X) SV_OPEN(0, MODE_HUB);
            if (mode == MODE_HUB) {
                if (phone_state == 0) {                                                  /* locked: the padlock opens it */
                    int dx = tp.px - 157, dy = tp.py - 166;
                    if ((kd & KEY_A) || (touched && dx * dx + dy * dy < 30 * 30)) { phone_state = 1; hub_msg[0] = 0; }
                } else {                                                                 /* home screen: the app tiles */
                    int app = kd & KEY_A ? ph_sel : -1; unsigned open = apps_open_on(hub_day);
                    ph_move(kd);
                    if (touched && tp.py < (int)PH_NAV_Y) for (int i = 0; i < 6; i++) if (in_frect(HT_ALL[i], tp.px, tp.py)) app = i;
                    if (app == 3) SV_OPEN(0, MODE_HUB);
                    else if (app == 2) { music_open_app(); mode = MODE_MUSIC; audio_sfx("buttonclick"); }
                    else if (app == 1) { app_news &= ~APP_NEWS; ae_open(hub_day); mode = MODE_NEWS; audio_sfx("buttonclick"); }
                    else if (app == 0 && (open & APP_FORUM)) { app_news &= ~APP_FORUM; feed_open(0); mode = MODE_FEED; audio_sfx("buttonclick"); }
                    else if (app == 5 && (open & APP_BLOG)) { app_news &= ~APP_BLOG; feed_open(1); mode = MODE_FEED; audio_sfx("buttonclick"); }
                    else if (app == 4 && (open & APP_CAMO)) { nc_goto(0); mode = MODE_CAMO; audio_sfx("buttonclick"); }
                    else if (kd & KEY_B) { phone_state = 0; hub_msg[0] = 0; }
                }
                if (mode == MODE_HUB && touched && tp.py >= (int)PH_NAV_Y && tp.px >= 78 && tp.px < 133 && phone_state == 1) { phone_state = 0; hub_msg[0] = 0; }   /* the back arrow locks it again */
                if ((act == 0 || (act == 1 && hub_day >= 2 && shop_ok) || act == 3) && !WIPE()) act = -1;
                if (act == 0) { sheets_free("hub"); sheets_free("phone");
                    mode = 3; BAR_START(); }                                              /* Go to work */
                else if (act == 1 && hub_day >= 2) { if (shop_ok) { mode = MODE_SHOP; shop_page = 0; shop_sel = -1; shop_ask = 0; shop_msg[0] = 0; } else snprintf(hub_msg, sizeof hub_msg, "%s", T("No shop data.")); }
                else if (act == 2) { set_return = MODE_HUB; set_row = 0; mode = MODE_SETTINGS; }
                else if (act == 3) { mode = MODE_TITLE; sheets_free("hub"); sheets_free("phone"); TITLE_ART(); }
            }
        } else if (ok && mode == MODE_NEWS) {
            touchPosition tp; touch_read(&tp);
            if (ae_input(hub_day, kd, hidKeysHeld(), tp.px, tp.py)) { ae_close(); mode = MODE_HUB; }
        } else if (ok && mode == MODE_FEED) {
            touchPosition tp; touch_read(&tp);
            if (feed_input(hub_day, kd, hidKeysHeld(), tp.px, tp.py)) { ae_close(); mode = MODE_HUB; }
        } else if (ok && mode == MODE_MUSIC) {
            touchPosition tp; touch_read(&tp);
            if (music_input(kd, tp.px, tp.py)) { music_close_app(); mode = MODE_HUB; }
        } else if (ok && mode == MODE_CAMO) {
            touchPosition tp; touch_read(&tp);
            if (nc_input(kd, tp.px, tp.py)) { ae_close(); mode = MODE_HUB; }
        } else if (ok && mode == MODE_SHOP) {
            touchPosition tp; touch_read(&tp);
            int old_page = shop_page, old_sel = shop_sel, leave = (kd & KEY_B) != 0, buy = (kd & KEY_A) != 0;
            #define SHOP_ROW(c_) ((c_) == 10 || shop_on_sale(&shop, shop_page * 10 + (c_), hub_day))
            if (kd & KEY_DDOWN) { int c = shop_sel + 1; while (c < 10 && !SHOP_ROW(c)) c++; if (c <= 10) shop_sel = c; }      /* below the last line: Return */
            if (kd & KEY_DUP) { int c = shop_sel - 1; while (c > 0 && !SHOP_ROW(c)) c--; shop_sel = c < 0 ? 0 : c; }
            if (kd & (KEY_R | KEY_DRIGHT)) shop_turn(1);
            if (kd & (KEY_L | KEY_DLEFT)) shop_turn(-1);
            if (buy && shop_sel == 10) { leave = 1; buy = 0; }
            if (kd & KEY_TOUCH) {
                if (tp.px >= 252 && tp.py >= 206) leave = 1;
                else if (tp.px >= SHW_X && tp.px < SHW_X + 176 && tp.py >= 209) {
                    if (tp.px < SHW_X + 40) shop_turn(-1);
                    else if (tp.px >= SHW_X + 136) shop_turn(1);
                } else if (tp.px >= SHW_X && tp.px < SHW_X + 176 && tp.py >= 9 && tp.py < 209) {
                    int row = (tp.py - 9) / 20;
                    if (row == shop_sel) buy = 1;                                  /* a second tap on the same line asks, a third buys */
                    else if (SHOP_ROW(row)) shop_sel = row;
                }
            }
            if (shop_sel != old_sel || shop_page != old_page) { shop_msg[0] = 0; shop_ask = 0; shop_bar = 0; if (shop_sel >= 0) audio_sfx("mouse_hover"); }
            if (buy) shop_try_buy();
            if (leave && WIPE()) { mode = MODE_HUB; shop_msg[0] = 0; audio_sfx("buttonclick"); }
        } else if (ok && mode == MODE_INTRO) {                 /* the cutscene plays by itself; a tap skips to the title */
            if (kd & (KEY_A | KEY_TOUCH)) MOSAIC_TO(MODE_TITLE);
            else if (!trans) { boot_t++; intro_text = intro_at(boot_t, &ipage, &intro_dark); if (intro_text < 0) MOSAIC_TO(MODE_TITLE); }
        } else if (ok && mode == MODE_SETTINGS) {
            touchPosition tp; touch_read(&tp);
            int step = 0, done = (kd & KEY_B) != 0, to = lang, rows = have_ru ? 3 : 2;
            if (kd & KEY_DDOWN) set_row = (set_row + 1) % rows;
            if (kd & KEY_DUP) set_row = (set_row + rows - 1) % rows;
            if (kd & KEY_DLEFT) step = -1;
            if (kd & (KEY_DRIGHT | KEY_A)) step = 1;
            if (kd & KEY_TOUCH) {
                for (int i = 0; i < 2; i++) if (tp.py >= SET_Y(i) && tp.py < SET_Y(i) + 48) { set_row = i; if (tp.px < 60) step = -1; else if (tp.px >= 260) step = 1; else { set_vol[i] = (tp.px - 60 + 10) / 20; settings_apply(); settings_save(); audio_sfx(i ? "bleep_config" : "buttonclick"); } }
                if (have_ru && tp.py >= SET_Y(2) && tp.py < SET_Y(2) + 48) { set_row = 2; to = tp.px >= 160; }
                if (tp.py >= 192) done = 1;
            }
            if (step && set_row == 2) to = !lang;
            if (to != lang) { lang = to; settings_save(); audio_sfx("buttonclick"); load_language(); title_msg[0] = 0; textlog_clear(&tlog); LOAD_SCRIPT(); }
            else if (step) { int v = set_vol[set_row] + step; if (v >= 0 && v <= 10) { set_vol[set_row] = v; settings_apply(); settings_save(); audio_sfx(set_row ? "bleep_config" : "buttonclick"); } }
            if (done) { audio_sfx("buttonclick"); mode = set_return; }
        } else if (scene_mode) {
            const DLine *l = &sc.lines[li];
            size_t total = strlen(l->text);
            if (white_t >= 960) kd |= KEY_A;
            if (mode == 3 && (kd & KEY_TOUCH)) { touchPosition tp; touch_read(&tp); if (tp.py < 58 && tp.px >= 76) { const char *fb = ctx_get(&bar.ctx, "framebar"); ctx_set(&bar.ctx, "framebar", fb && !strcmp(fb, "1") ? "0" : "1"); } }      /* the title plate */
            if (mode == 3 && (kd & KEY_TOUCH) && ctx_on("shooterdone")) { touchPosition tp; touch_read(&tp); if (tp.py < 58 && tp.px < 76) { ctx_set(&bar.ctx, "wallpaperbar", book_pink() ? "0" : "1"); kd &= ~KEY_TOUCH; } }      /* the CALiCOMP badge */
            if (mode == 3 && !dev_tools && (kd & KEY_X) && nfly < 26) {                /* the audience can be made to react at any time (I, K, L, O and P on PC) */
                static const char *const REACT[5] = { "yeah", "pachi", "w", "boo", "aw" };
                sheets_load("chat"); chat_add(REACT[fly_rnd(5)]); trophy(TR_DENKO);
            }
            if (kd & KEY_A) {
                if (utf8_prefix(l->text, (int)reveal) < total) reveal = 1e9f;       /* finish typing */
                else if (li + 1 < (mode == 3 ? seg_e : sc.count)) { LOG_LINE(l); li++; reveal = 0; apply_line(&sc.lines[li]); }
                else if (mode == 3 && white_t && (white_t < 120 || !box_gone) && white_t < 960) box_gone = 1;      /* the box goes; the picture turns white before the credits */
                else if (mode == 3) {                                                /* scene finished */
                    LOG_LINE(l);
                    if (bar.juke && jb_n > 0 && !dev_tools) { jb_shift = 2; mode = 4; bgm(NULL); }   /* [XS:juke,1]: pick the music, then go on */
                    else {
                        bar_scene_done(&bar, sc.lines[seg_e - 1].mix == 1);          /* [XS:mix,1] opens the mixer */
                        BAR_ENTER();
                    }
                }
            }
            if ((kd & KEY_B) && li > (mode == 3 ? seg_s : 0)) { box_gone = 0; li--; stage_back(&sc.lines[li]); textlog_undo(&tlog); reveal = 1e9f; }
            if (mode == 0) {
                if (kd & KEY_R) { cur = (cur + 1) % NSCRIPTS; LOAD_SCRIPT(); }
                if (kd & KEY_L) { cur = (cur + NSCRIPTS - 1) % NSCRIPTS; LOAD_SCRIPT(); }
                if (kd & KEY_DRIGHT) { li = (li + 20 < sc.count) ? li + 20 : sc.count - 1; reveal = 0; apply_line(&sc.lines[li]); }
                if (kd & KEY_DLEFT)  { li = (li >= 20) ? li - 20 : 0; reveal = 0; }
            }
            reveal += pic_hold ? 0 : 1.2f;
        } else if (ok && mode == MODE_RESULTS) {
            touchPosition tp; touch_read(&tp);
            if ((kd & KEY_X) || ((kd & KEY_TOUCH) && tp.px >= 60 && tp.px < 260 && tp.py >= 60 && tp.py < 104)) SV_OPEN(0, MODE_RESULTS);   /* a finished shift can be saved */
            else if ((kd & (KEY_A | KEY_TOUCH)) && WIPE()) { int nd = bar.day + 1; DAY_ENTER(nd > 19 ? 19 : nd); }   /* home for the next day */
        } else if (mixer_mode) {
            touchPosition tp; touch_read(&tp);
            int key_serve = (kd & KEY_A) && mx_done && !shaking;
            if (key_serve && !mx_result) { key_serve = 0; audio_sfx("buttonnoclick"); }
            if ((kd & KEY_TOUCH) && !rm_bottle) drag_start(tp.px, tp.py);
            hold_x = (hidKeysHeld() & KEY_TOUCH) && !rm_bottle && (tp.px || tp.py) ? tp.px : -1; hold_y = tp.py;
            if (drag >= 0) {
                if (hidKeysHeld() & KEY_TOUCH) { if (tp.px || tp.py) { drag_x = tp.px; drag_y = tp.py; } }
                else drag_drop();
            }
            if ((kd & KEY_TOUCH) || rm_bottle || key_serve) {
                int finished = 0;
                if (rm_bottle) { mix_reset(&mx); mx_result = rm_bottle; mx_done = 1; shaking = 0; fx_flash(PULSE_WHITE); }   /* a bottle goes straight into the slot, ready to serve */
                else finished = key_serve ? 1 : panel_touch(tp.px, tp.py);
                if (finished && mode == 2) { mix_reset(&mx); mx_done = 0; mx_result = NULL; }
                if (finished && mode == 3) {                         /* a drink was finished in the bar shift */
                    int need = bar_slots(&bar);
                    if (need == 2 && !mx_fin[mx_slot ^ 1]) { audio_sfx("buttonclick"); mx_slot ^= 1; }   /* one drink done: now the other slot, in any order */
                    else if (need == 2 && !mx_res[mx_slot ^ 1]) { audio_sfx("buttonnoclick"); mx_slot ^= 1; }      /* the other one went wrong */
                    else {
                        audio_sfx("glassserve");
                        const MixRule *ra = mx_res[0], *rb = need == 2 ? mx_res[1] : NULL;
                        snprintf(served_msg, sizeof served_msg, "Served: %s%s%s", ra ? ra->name : "", need == 2 ? " + " : "", rb ? rb->name : "");
                        if ((ra && !strcmp(ra->id, "cspike")) || (rb && !strcmp(rb->id, "cspike"))) trophy(TR_CREVICE);
                        int had = bar.earned + bar.tips; bar.unpaid = 0;
                        bar_serve2(&bar, ra, &mxs[0], rb, need == 2 ? &mxs[1] : NULL);
                        fx_pay = bar.day < 0 ? -1 : bar.earned + bar.tips - had; fx_pay_t = 40;
                        if (bar.unpaid) trophy(TR_RIGHT_WRONG);
                        BAR_ENTER();
                    }
                }
            }
        } else if (ok && mode == 4 && jb_n > 0) {                                      /* jukebox playlist editor */
            touchPosition tp; touch_read(&tp);
            int pages = (jb_n + 4) / 5;
            int on_page = jb_n - jb_page * 5 < 5 ? jb_n - jb_page * 5 : 5;
            if ((kd & KEY_DDOWN) && jb_sel + 1 < on_page) jb_sel++;
            if ((kd & KEY_DUP) && jb_sel > 0) jb_sel--;
            if ((kd & KEY_R) && jb_page + 1 < pages) { jb_page++; jb_sel = 0; }
            if ((kd & KEY_L) && jb_page > 0) { jb_page--; jb_sel = 0; }
            int add = (kd & KEY_A) ? jb_sel : -1, ready = (kd & KEY_Y) != 0;
            if (kd & KEY_TOUCH) {
                if (tp.px >= 4 && tp.px < 156 && tp.py >= 6 && tp.py < 196) { int r = (tp.py - 6) / 38; if (r < on_page) { jb_sel = r; add = r; } }
                else if (tp.px >= 4 && tp.px < 156 && tp.py >= 198 && tp.py < 226) { if (tp.px < 80) { if (jb_page > 0) { jb_page--; jb_sel = 0; } } else if (jb_page + 1 < pages) { jb_page++; jb_sel = 0; } }
                else if (tp.px >= 160 && tp.px < 316 && tp.py >= 6 && tp.py < 206) {
                    int col = (tp.px - 160) / 78, row = (tp.py - 6) / 34;
                    if (col < 2 && row < 6) { if (pl_tap(&plist, col * 6 + row) == PL_REMOVED) audio_sfx("buttonnoclick"); pl_save(&plist, PL_FILE); }
                } else if (tp.px >= 160 && tp.px < 316 && tp.py >= 208 && tp.py < 238) ready = 1;
            }
            if (add >= 0 && jb_page * 5 + add < jb_n && !song_ok(tracks[jb_idx[jb_page * 5 + add]].name)) { audio_sfx("buttonnoclick"); add = -1; }   /* not bought yet */
            if (add >= 0 && jb_page * 5 + add < jb_n) {
                if (pl_add(&plist, tracks[jb_idx[jb_page * 5 + add]].name) >= 0) audio_sfx("addingredient");
                pl_save(&plist, PL_FILE);
            }
            preview_run(ready ? -1 : (kd & KEY_TOUCH) ? (tp.px < 156 && tp.py >= 6 && tp.py < 196 ? 1 : -1) : (kd & (KEY_A | KEY_DUP | KEY_DDOWN | KEY_L | KEY_R)) ? 1 : 0);
            if (ready) {
                int same = 0; while (same < PL_SLOTS && plist.slot[same][0] && !strcmp(plist.slot[same], plist.slot[0])) same++;
                if (same == PL_SLOTS) trophy(TR_PLAYLIST);
                audio_sfx("mixdone"); bgm_now = NULL; juke_on = 1; jb_play();
                if (jb_shift == 1) { jb_shift = 0; mode = 3; BAR_START(); }
                else if (jb_shift == 2) { jb_shift = 0; mode = 3; bar_scene_done(&bar, sc.lines[seg_e - 1].mix == 1); BAR_ENTER(); } }
            if (audio_on) {
                AudioCore *ac = audio_core();
                if (kd & KEY_B) ac_set_paused(ac, ac->cur ? !ac->paused : 0);
                if (kd & KEY_X) ac_stop(ac);
                if ((kd & KEY_DRIGHT) && set_vol[0] < 10) { set_vol[0]++; settings_apply(); settings_save(); }
                if ((kd & KEY_DLEFT) && set_vol[0] > 0) { set_vol[0]--; settings_apply(); settings_save(); }
            }
        } else if (ok && mode == 1 && r_book.count > 0) {
            touchPosition tp; touch_read(&tp);
            if ((kd & (KEY_DRIGHT | KEY_R)) || ((kd & KEY_TOUCH) && tp.px >= 160)) page = (page + 1) % r_book.count;
            if ((kd & (KEY_DLEFT | KEY_L)) || ((kd & KEY_TOUCH) && tp.px < 160)) page = (page + r_book.count - 1) % r_book.count;
        }

        /* ---------------- top screen */
        if (mode == 3) {                                                 /* the TV starts anew each time the bar is entered */
            if (!in_bar || tv.day != bar.day) { in_bar = 1; tv_start(&tv, bar.day, bar.stage, (unsigned)time(NULL)); }
            tv_tick(&tv);
        } else if (mode != 4 && mode != MODE_SAVE) in_bar = 0;
        {   /* the blip while a line types itself */
            int talking = sc.count && !LEAVING && ((ok && (mode == 0 || (mode == 3 && bar.phase == BAR_SCENE))) || (mode == MODE_ANNA && !an_asking) || (mode == MODE_SUNDAY && !sun_picking) || (mode == MODE_ENDING && !en_card));
            if (talking && tick % 7 == 0 && sc.lines[li].speaker[0] && utf8_prefix(sc.lines[li].text, (int)reveal) < strlen(sc.lines[li].text))
                audio_sfx(voice_of(sc.lines[li].speaker));
            if (talking && li < sc.count && cue_run(&sc.lines[li], reveal)) reveal = 0;
        }
        if (ok && (mode == 2 || (mode == 3 && bar.phase == BAR_MIX))) sheets_load("book");      /* a drink may have been asked for just now */
        if (mode == MODE_HUB || mode == MODE_NEWS || mode == MODE_FEED || mode == MODE_CAMO || mode == MODE_MUSIC) wall_sync(camo.wall);
        else if (mode == 3 || mode == MODE_TITLE) wall_sync(-1);
        if (ok) {                                                        /* trophies for being somewhere */
            if (mode == MODE_TITLE) trophy(TR_GAME_START);
            else if (mode == MODE_HUB || mode == MODE_SHOP || mode == MODE_CAMO) trophies_home();
            else if (mode == MODE_BREAK && brk_ng) trophy(TR_END_GAME);
            else if (mode == MODE_SUNDAY && sun.day == 8) trophy(TR_SEI);
            else if (mode == MODE_SUNDAY && sun.day == 12) trophy(TR_DORO);
            else if (mode == MODE_SHMUP) { trophy(TR_SHOOTER_FIND); if (sm.done) trophy(TR_SHOOTER_WIN); }
            else if (mode == MODE_ENDING && en_pic != END_NONE) {
                static const int E[] = { 0, TR_BAD_END, TR_CURRY_ENDING, TR_CONCERT_ENDING, TR_ALMA_ENDING, TR_DOROTHY_ENDING, TR_GOOD_END };
                trophy(E[en_pic]);
            } else if (mode == 3 && bar.phase == BAR_SCENE && sc.count) {
                if (sc.lines[li].gift) trophy(TR_RUM_GET);
                for (int i = 0; i < nstage; i++) {
                    const char *o = chrs[stage[i].chr].obj;
                    if (!strcmp(o, "sprite_lexi")) trophy(TR_LEXI);
                    else if (!strcmp(o, "sprite_jess")) trophy(TR_JESS);
                    else if (!strcmp(o, "sprite_tomcat")) trophy(TR_TOMCAT);
                    else if (!strcmp(o, "sprite_anna") && bar.day >= 14) trophy(TR_ANNA);
                }
            }
        }
        /* what was just pressed may have opened the bar or a scene in it: the picture goes by how things are now.  The first one
           stays up while the music loads, and it used to show the reminder of an order nobody had made yet */
        scene_mode = ok && sc.count && (mode == 0 || (mode == 3 && bar.phase == BAR_SCENE && !LEAVING));
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TargetClear(top, BG);
        C2D_SceneBegin(top);
        C3D_Mtx still; C2D_ViewSave(&still);
        if (shake_left > 0) { unsigned h = tick * 2654435761u; shake_left--; C2D_ViewTranslate((float)((int)((h >> 8) % 5) - 2), (float)((int)((h >> 20) % 5) - 2)); }
        if (!ok) {
            draw_text(tb, "No game data in romfs.\nRun tools/pack.py and rebuild.", 20, 90, 0.6f, WHITE, 360);
        } else if (mode == MODE_SAVE) {
            const char *say = sv_state == 3 ? sv_msg : T(sv_state == 0 ? "Save or load your game. Tap the phone, or use the D-pad and A.\nB / back arrow: go back.   Home: close." : "Choose a slot. L/R or the number tabs change the page.");
            const u32 say_col = sv_state == 3 ? C2D_Color32(255, 185, 49, 255) : WHITE;
            if (sv_return == MODE_HUB) draw_hub_top(tb, say, WHITE, DIM);          /* as on the PC: the phone is used in Jill's room ... */
            else {                                                                 /* ... and everywhere else on the screen of the bar's break */
                draw_ref(r_break, 0, 0, 0, 0.2f);
                draw_text(tb, "LIFE BACKUP", 146, 34, 0.45f, C2D_Color32(150, 215, 255, 255), 0);
                draw_text(tb, say, 146, 56, 0.36f, say_col, 112);
            }
        } else if (mode == MODE_RESULTS) {
            const u32 CYAN = C2D_Color32(40, 190, 200, 255), RED = C2D_Color32(230, 60, 60, 255);
            C2D_DrawRectSolid(40, 34, 0.2f, 320, 182, CYAN); C2D_DrawRectSolid(42, 36, 0.22f, 316, 178, C2D_Color32(12, 8, 24, 255));
            C2D_DrawRectSolid(42, 190, 0.24f, 316, 2, CYAN);
            draw_text(tb, T("RESULTS"), 172, 10, 0.7f, CYAN, 0);
            char v[9][48];
            snprintf(v[0], 24, "$%d", career); snprintf(v[1], 24, "$%d", bar.earned); snprintf(v[2], 24, "%d", res_mistakes); snprintf(v[3], 24, "%d%%", res_pct);
            snprintf(v[4], 24, "$%d", res_pay); snprintf(v[5], 24, "$%d", bar.tips);
            if (res_flawless) snprintf(v[6], 24, "$%d", res_flawless); else snprintf(v[6], sizeof v[6], "%s", T("Not granted"));
            snprintf(v[7], 24, "$%d", res_bonus); snprintf(v[8], 24, "$%d", res_total);
            static const char *const LAB[9] = { "Total earnings", "Drinks' total", "Mistakes", "Commission", "Today's payment", "Tips", "Flawless service bonus!", "Extra", "Today's total transfer" };
            for (int i = 0; i < 9; i++) {
                float y = 42 + i * 16;
                if (i == 7 && !res_bonus) continue;
                draw_text(tb, T(LAB[i]), 52, y, 0.42f, i == 7 ? RED : WHITE, 0);
                draw_text(tb, v[i], 348 - (nglyphs ? text_width(v[i]) : 7.0f * (float)strlen(v[i])), y, 0.42f, WHITE, 0);
            }
            char tf[80]; snprintf(tf, sizeof tf, T("Total funds: $%d"), funds);
            draw_text(tb, tf, 52, 197, 0.42f, WHITE, 0);
            draw_mid_word(tb, "Please click to continue", 116, 222, 0.4f, DIM);
        } else if (mode == MODE_SHMUP) {
            draw_shmup_top(tb, WHITE);
        } else if (mode == MODE_CAMO) {
            draw_hub_top(tb, nc_msg, WHITE, DIM);      /* the room changes as soon as something is bought */
        } else if (mode == MODE_MUSIC) {
            draw_hub_top(tb, "", WHITE, DIM);
        } else if (mode == MODE_NEWS || mode == MODE_FEED) {
            draw_hub_top(tb, ae_say, WHITE, DIM);      /* Jill's thought on the article that is open */
        } else if (mode == MODE_CREDITS) {
            draw_credits(tb, cr_y, cr_talk, cr_t);
        } else if (mode == MODE_GAMEOVER) {
            C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, C2D_Color32(0, 0, 0, 255));
            draw_ref_a(r_over, (int)(over_t / 10) % 3, 0, 24, 0.1f, over_t < 30 ? over_t / 30.0f : 1.0f);
        } else if (mode == MODE_ENDING) {
            C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, C2D_Color32(0, 0, 0, 255));
            if (en_card) draw_centered(tb, str_enddate[en_pic == END_BAD ? 0 : en_pic == END_GOOD ? 5 : (int)en_pic - 1], 104, 0.5f, WHITE);
            else {
                const DLine *l = &sc.lines[li];
                int seen = 0; for (int k = en_s; k <= li; k++) if (sc.lines[k].nshow) seen = 1;
                if (seen) draw_ref(r_end[en_pic], 0, 0, 0, 0.1f);
                char shown[1400]; size_t n = utf8_prefix(l->text, (int)reveal);
                if (n > sizeof shown - 1) n = sizeof shown - 1;
                memcpy(shown, l->text, n); shown[n] = 0;
                draw_dialogue(tb, l->speaker, shown, l->speaker_col >= 0 && l->speaker_col < 64 && name_col_ok[l->speaker_col] ? name_cols[l->speaker_col] : GOLD, WHITE);
            }
        } else if (mode == MODE_CHAPTER) {
            draw_chapter(tb, chapter, chapter_t, WHITE);
        } else if (mode == MODE_SUNDAY) {
            const DLine *l = sun_picking || !sc.count ? NULL : &sc.lines[li];
            draw_sunday_top(tb, l, reveal, l && l->speaker_col >= 0 && l->speaker_col < 64 && name_col_ok[l->speaker_col] ? name_cols[l->speaker_col] : GOLD, WHITE);
        } else if (mode == MODE_ANNA) {
            if (truth < 2) draw_ref(r_annaroom, 0, 0, 0, 0.2f);
            else {                                                      /* the end of her chapter: only her picture and her words */
                C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, C2D_Color32(0, 0, 0, 255));
                float w = truth_t / 2 * 0.1f, a = truth_t / 2 * 0.15f; if (w > 1) w = 1; if (a > 1) a = 1;
                draw_ref_s(r_crutch, 0, 330 - 54 * w, 0, 0.2f, a, w, 1);
                if (truth_t > 20) {                                     /* a square closes in on her face, then blinks */
                    int p = (truth_t - 20) / 2; float sc_ = p < 14 ? 2 - p * 0.075f : 1, pa = p < 14 ? p * 0.075f : (p / 10) % 2 ? 1 - p % 10 * 0.1f : p % 10 * 0.1f;
                    draw_ref_s(r_pulse, 0, 327 - 30.5f * sc_, 52 - 30.5f * sc_, 0.25f, pa, sc_, sc_);
                }
            }
            if (truth && !an_asking && sc.count) {
                const DLine *l = &sc.lines[li];
                char shown[1400]; size_t n = utf8_prefix(l->text, (int)reveal);
                if (n > sizeof shown - 1) n = sizeof shown - 1;
                memcpy(shown, l->text, n); shown[n] = 0;
                C2D_DrawRectSolid(10, 36, 0.5f, 256, 64, WHITE); C2D_DrawRectSolid(11, 37, 0.51f, 254, 62, C2D_Color32(0, 0, 0, 255));
                if (nglyphs) { VA11_TEXT_TRACE(shown, 20, 44, 0.4f, WHITE, 236); draw_glyphs(shown, 20, 44, 1, WHITE, 236, 0); } else draw_text(tb, shown, 20, 44, 0.4f, WHITE, 236);
            } else if (!an_asking && sc.count) {
                const DLine *l = &sc.lines[li];
                char shown[1400];
                size_t n = utf8_prefix(l->text, (int)reveal);
                if (n > sizeof shown - 1) n = sizeof shown - 1;
                memcpy(shown, l->text, n); shown[n] = 0;
                u32 ncol = (l->speaker_col >= 0 && l->speaker_col < 64 && name_col_ok[l->speaker_col]) ? name_cols[l->speaker_col] : GOLD;
                draw_dialogue(tb, l->speaker, shown, ncol, WHITE);
            }
        } else if (mode == MODE_BREAK) {
            draw_ref(r_break, 0, 0, 0, 0.2f);
            if (brk_ng) draw_text(tb, str_ngthanks, 146, 40, 0.45f, C2D_Color32(150, 215, 255, 255), 120);
            else draw_text(tb, T("BREAK"), lang ? 200 - text_width(T("BREAK")) : 178, 40, 0.65f, C2D_Color32(150, 215, 255, 255), 0);
            draw_text(tb, str_ngsave, 146, 84, 0.45f, WHITE, 120);
            if (brk_in) {
                int k = brk_in > 180 ? (brk_in - 180) / 12 : 0; float a = 1; if (k > 18) k = 18;
                if (brk_skip) { k = 18; a = 1.0f - 0.25f * (brk_skip / 12); } else if (brk_in > 436) a = 1.0f - 0.1f * ((brk_in - 436) / 12);
                draw_ref_a(r_bump[0], 0, 0, 0, 0.96f, a); if (k) draw_ref_a(r_bump[0], k, 0, 0, 0.965f, a);
            }
            if (brk_out) draw_ref_a(r_bump[1], 0, 0, 0, 0.96f, brk_out >= 60 ? 1.0f : 0.1f * (brk_out / 6));
        } else if (mode == MODE_SHOP) {
            draw_shop_top(tb, WHITE);
        } else if (mode == MODE_HUB) {
            draw_hub_top(tb, popup_open ? "" : home_txt[home_line_for_day(hub_day, shop_owns(&shop, owned, "shop_shoulder"), bills)], WHITE, DIM);   /* what Jill and Fore say today */
            if (popup_open) {
                C2D_DrawRectSolid(24, 18, 0.85f, 352, 204, WHITE); C2D_DrawRectSolid(26, 20, 0.86f, 348, 200, C2D_Color32(0, 0, 0, 255));
                draw_text(tb, popup_bill, 38, 34, 0.45f, C2D_Color32(255, 110, 200, 255), 324);
                draw_text(tb, popup_mind, 38, 122, 0.45f, WHITE, 324);
            }
            if (chapter_card > 0) { C2D_DrawRectSolid(0, 0, 0.97f, 400, 240, C2D_Color32(0, 0, 0, 255)); VA11_TEXT_TRACE("Chapter 1: Primera", 140, 112, 0.5f, WHITE, 0);
                if (nglyphs) { C2D_ImageTint ct; C2D_PlainImageTint(&ct, DIM, 1.0f); const char *s = "Chapter 1: Primera"; float cx = 140;
                    while (*s) { const Glyph *g = glyph_of(*s++); if (!g) continue; if (g->idx >= 0) C2D_DrawImageAt(C2D_SpriteSheetGetImage(font_sheet, (size_t)g->idx), cx + g->off, 112, 0.99f, &ct, 1, 1); cx += g->shift; } } }
        } else if (mode == MODE_BOOT) {
            C2D_DrawRectSolid(0, 0, 0.05f, 400, 240, C2D_Color32(0, 0, 0, 255));
            draw_ref_a(r_boot[boot_step], 0, 0, 7, 0.2f, 1.0f);
        } else if (mode == MODE_SETTINGS) {
            if (set_return == MODE_HUB) draw_hub_top(tb, "", WHITE, DIM);            /* at home the title's pictures are not there */
            else draw_title_top(tb, 2, GOLD, WHITE, 0, 0, 0);
        } else if (mode == MODE_TROPHIES) {
            draw_trophies(tb, 0, GOLD, WHITE, DIM);
        } else if (mode == MODE_TITLE) {
            draw_title_top(tb, tsel, GOLD, WHITE, plus_open, plus_sel, title_prompt);
            if (ngpop) {                                                /* the game's 350x210 card, opening from its middle */
                float k = ngpop < 20 ? (float)(ngpop / 2) / 10.0f : 1.0f, h = 210 * k;
                if (h > 8) {
                    C2D_DrawRectSolid(25, 120 - h / 2, 0.91f, 350, h, WHITE); C2D_DrawRectSolid(26, 121 - h / 2, 0.92f, 348, h - 2, C2D_Color32(0, 0, 0, 255));
                    C2D_DrawRectSolid(28, 123 - h / 2, 0.93f, 344, h - 6, WHITE); C2D_DrawRectSolid(29, 124 - h / 2, 0.94f, 342, h - 8, C2D_Color32(0, 0, 0, 255));
                }
                static const float Y[4] = { 45, 90, 155, 205 };
                const u32 C[4] = { C2D_Color32(252, 23, 131, 255), WHITE, C2D_Color32(60, 132, 207, 255), C2D_Color32(128, 128, 128, 255) };
                text_z = 0.96f;
                if (ngpop > 20) for (int i = 0; i < 4; i++) draw_mid(tb, str_ngpop[i], Y[i], 330, C[i]);
                text_z = 0.9f;
            }
        } else if (mode == MODE_INTRO) {
            draw_intro_top(tb, ipage, intro_text > 0, intro_dark, boot_t, WHITE);
        } else if (scene_mode) {
            const DLine *l = &sc.lines[li];
            if (mode == 3 && bar.day == 0 && bar.stage == -2) C2D_DrawRectSolid(0, 0, 0.1f, 400, 240, C2D_Color32(0, 0, 0, 255));      /* waking up */
            else { draw_window(utf8_prefix(l->text, (int)reveal) < strlen(l->text), BG); draw_pics(); }
            char shown[1400];
            size_t n = utf8_prefix(l->text, (int)reveal);
            if (n > sizeof shown - 1) n = sizeof shown - 1;
            memcpy(shown, l->text, n); shown[n] = 0;
            u32 ncol = (l->speaker_col >= 0 && l->speaker_col < 64 && name_col_ok[l->speaker_col]) ? name_cols[l->speaker_col] : GOLD;
            int hush = glitch_t || hack_t || box_gone;                                 /* these have words of their own where the box is */
            if (!hush) draw_dialogue(tb, l->speaker, shown, ncol, WHITE);
            if (!hush && n == strlen(l->text) && (tick / 30) % 2 == 0) draw_ref(r_more, 0, 385, 230, 0.95f);      /* the "more" marker */
        } else {
            if ((mode == 2 || (mode == 3 && bar.phase == BAR_MIX)) && r_book.count > BOOK_PAGES) { draw_book_top(tb, WHITE, DIM); C2D_DrawRectSolid(0, DLG_Y, 0.46f, 400, 240 - DLG_Y, C2D_Color32(6, 8, 30, 255)); }      /* no page behind Jill's words */
            else draw_window(0, BG);
            const char *hint = "";
            char buf[600];
            if (mode == 3) snprintf(buf, sizeof buf, "%s", bar.phase == BAR_MIX ? order_hint(bar.orders) : "");
            else if (mode == 4) {
                if (!audio_on) snprintf(buf, sizeof buf, "%s", T("Audio is unavailable: the DSP firmware (sdmc:/3ds/dspfirm.cdc) was not found."));
                else {
                    AudioCore *ac = audio_core();
                    if (ac->index >= 0 && ac->index < ac->nlist && ac->cur) snprintf(buf, sizeof buf, T("%s%s\n%d:%02d / %d:%02d   volume %d%%   playlist: %d songs"), ac->paused ? T("(paused) ") : "", track_title(ac->list[ac->index]),
                        (int)ac_seconds(ac) / 60, (int)ac_seconds(ac) % 60, (int)ac_total_seconds(ac) / 60, (int)ac_total_seconds(ac) % 60, ac->volume * 100 / 256, pl_count(&plist));
                    else snprintf(buf, sizeof buf, "%s", T("Add songs by tapping titles on the left. Tap two slots to swap them; tap one twice to remove it."));
                }
            }
            else if (mode == 2) snprintf(buf, sizeof buf, "Mixer: pour with the cans, press Go to start the shaker and Stop to finish. Stop before 5 seconds for a Mix, after for a Blend.");
            else snprintf(buf, sizeof buf, "Recipe book, page %d/%d. L/R or tap left/right to turn pages.", page + 1, r_book.count > 0 ? r_book.count : 1);
            hint = buf;
            draw_dialogue(tb, mode == 3 ? T("Jill") : mode == 4 ? T("Jukebox") : "", hint, GOLD, WHITE);
        }

        C2D_ViewRestore(&still);
        if (tlog.open) draw_log_top(tb, WHITE);
        if (ok && (!trans || trans_to < 0)) draw_toast(tb, WHITE);

        /* ---------------- bottom screen */
        C2D_TargetClear(bot, BG);
        C2D_SceneBegin(bot);
        if (ok && mode == MODE_NEWS) {
            ae_draw_bottom(tb, WHITE, DIM);
        } else if (ok && mode == MODE_MUSIC) {
            draw_music_bottom(tb, WHITE, DIM);
        } else if (ok && mode == MODE_FEED) {
            feed_draw_bottom(tb, hub_day, WHITE, DIM);
        } else if (ok && mode == MODE_SHMUP) {
            draw_shmup_bottom(tb, WHITE, DIM);
        } else if (ok && mode == MODE_CAMO) {
            nc_draw_bottom(tb, DIM);
        } else if (ok && mode == MODE_SHOP) {
            draw_shop_bottom(tb, WHITE);
        } else if (ok && mode == MODE_RESULTS) {
            C2D_DrawRectSolid(60, 60, 0.2f, 200, 44, C2D_Color32(40, 28, 70, 255));
            draw_mid_word(tb, "Save  (X)", 126, 75, 0.5f, WHITE);
            C2D_DrawRectSolid(60, 130, 0.2f, 200, 44, C2D_Color32(120, 70, 20, 255));
            draw_mid_word(tb, "Continue  (A)", 112, 145, 0.5f, GOLD);
        } else if (ok && (mode == MODE_CREDITS || mode == MODE_ENDING || mode == MODE_GAMEOVER)) {
            C2D_DrawRectSolid(0, 0, 0.05f, 320, 240, C2D_Color32(0, 0, 0, 255));
            draw_text(tb, T(mode == MODE_GAMEOVER ? "A / tap: back to the title" : mode == MODE_ENDING ? "A / tap: next     B: back" : cr_talk < 0 ? "Hold A or the screen: faster" : "A / tap: next"), 70, 112, 0.42f, DIM, 0);
            if (mode == MODE_ENDING) draw_text(tb, T("SELECT: past lines"), 70, 132, 0.42f, DIM, 0);
        } else if (ok && mode == MODE_CHAPTER) {
            C2D_DrawRectSolid(0, 0, 0.05f, 320, 240, C2D_Color32(0, 0, 0, 255));
        } else if (ok && mode == MODE_SUNDAY) {
            draw_sunday_bottom(tb, GOLD, WHITE, DIM);
        } else if (ok && mode == MODE_ANNA) {
            if (an_asking) {
                draw_text(tb, T("Ask Anna:"), 12, 16, 0.5f, WHITE, 0);
                for (int i = 0; i < an_n; i++) {
                    C2D_DrawRectSolid(10, 40 + i * 56, 0.2f, 300, 48, i == an_sel ? C2D_Color32(120, 70, 20, 255) : C2D_Color32(40, 28, 70, 255));
                    draw_text(tb, T(anna_question(an_q[i])), 18, 52 + i * 56, 0.45f, i == an_sel ? GOLD : WHITE, 286);
                }
            } else { draw_mid_word(tb, "A / tap: next    B: back", 78, 112, 0.45f, DIM); draw_mid_word(tb, "SELECT: past lines", 97, 132, 0.45f, DIM); }
        } else if (ok && mode == MODE_BREAK) {
            if (brk_in || brk_out) draw_mid_word(tb, "A / tap: next", 115, 112, 0.42f, DIM); else {
            const char *const B[3] = { brk_ng ? "New Game Plus" : "Return to the bar", "Save", "Back to title" };
            if (brk_ng) draw_text(tb, str_nginfo, 20, 20, 0.42f, WHITE, 284);
            else draw_text(tb, T("Make sure to save your data\nusing the Life Backup App."), 56, 40, 0.5f, WHITE, 220);
            for (int i = 0; i < 3; i++) {
                C2D_DrawRectSolid(60, 110 + i * 40, 0.2f, 200, 34, i == brk_sel ? C2D_Color32(120, 70, 20, 255) : C2D_Color32(40, 28, 70, 255));
                draw_text(tb, T(B[i]), 76, 119 + i * 40, 0.5f, i == brk_sel ? GOLD : WHITE, 0);
            }
            }
        } else if (ok && mode == MODE_HUB && popup_open) {
            draw_mid_word(tb, "Tap to close", 118, 112, 0.5f, WHITE);
        } else if (ok && mode == MODE_HUB) {
            draw_hub_bottom(tb, hub_day, WHITE, DIM);
        } else if (ok && mode == MODE_SAVE) {
            draw_save_screen(tb, sv_state, sv_page, sv_sel, sv_msg, GOLD, WHITE);
        } else if (ok && mode == MODE_BOOT) {
            C2D_DrawRectSolid(0, 0, 0.05f, 320, 240, C2D_Color32(0, 0, 0, 255));
        } else if (ok && mode == MODE_TITLE && title_prompt) {
            draw_text(tb, str_clicktostart, lang ? 160 - text_width(str_clicktostart) / 2 : 110, 112, 0.55f, WHITE, 0);
        } else if (ok && mode == MODE_TROPHIES) {
            draw_trophies(tb, 1, GOLD, WHITE, DIM);
        } else if (ok && mode == MODE_SETTINGS) {
            static const char *const N[2] = { "Music (BGM)", "Sounds (SFX)" };
            draw_text(tb, str_titlesettings, 12, 10, 0.55f, GOLD, 0);
            for (int i = 0; i < 2; i++) {
                float y = SET_Y(i);
                draw_text(tb, T(N[i]), 60, y, 0.45f, i == set_row ? GOLD : WHITE, 0);
                C2D_DrawRectSolid(16, y + 18, 0.2f, 34, 28, C2D_Color32(40, 28, 70, 255)); draw_text(tb, "-", 29, y + 24, 0.55f, WHITE, 0);
                C2D_DrawRectSolid(270, y + 18, 0.2f, 34, 28, C2D_Color32(40, 28, 70, 255)); draw_text(tb, "+", 283, y + 24, 0.55f, WHITE, 0);
                for (int k = 0; k < 10; k++) C2D_DrawRectSolid(61 + k * 20, y + 20, 0.2f, 18, 24, k < set_vol[i] ? (i == set_row ? C2D_Color32(230, 160, 50, 255) : C2D_Color32(200, 30, 90, 255)) : C2D_Color32(40, 28, 70, 255));
            }
            if (have_ru) {
                static const char *const LANG[2] = { "English", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9" };      /* each language by its own name */
                draw_text(tb, "Language / \xD0\xAF\xD0\xB7\xD1\x8B\xD0\xBA", 60, SET_Y(2), 0.45f, set_row == 2 ? GOLD : WHITE, 0);
                for (int i = 0; i < 2; i++) {
                    C2D_DrawRectSolid(61 + i * 100, SET_Y(2) + 18, 0.2f, 98, 28, i != lang ? C2D_Color32(40, 28, 70, 255) : set_row == 2 ? C2D_Color32(150, 100, 25, 255) : C2D_Color32(150, 20, 65, 255));
                    draw_text(tb, LANG[i], 110 + i * 100 - text_width(LANG[i]) / 2, SET_Y(2) + 26, 0.45f, i == lang ? WHITE : DIM, 0);
                }
            }
            C2D_DrawRectSolid(90, 196, 0.2f, 140, 34, C2D_Color32(40, 28, 70, 255));
            draw_mid_word(tb, "Back  (B)", 126, 206, 0.5f, WHITE);
        } else if (ok && mode == MODE_TITLE) {
            const char *label[4] = { str_titlenew, str_titleload, str_titlesettings, str_titleexit };
            for (int i = 0; i < 4; i++) {
                float bx = 10 + (i % 2) * 155, by = 40 + (i / 2) * 90;
                C2D_DrawRectSolid(bx, by, 0.2f, 145, 80, i == tsel ? C2D_Color32(120, 70, 20, 255) : C2D_Color32(40, 28, 70, 255));
                draw_text(tb, label[i], bx + 12, by + 30, 0.55f, i == tsel ? GOLD : WHITE, 0);
            }
            if (!plus_open) draw_text(tb, title_msg[0] ? title_msg : T("D-pad + A, or tap.  SELECT: tools  START: quit"), 46, 12, 0.36f, DIM, 226);
            if (!plus_open) { C2D_DrawRectSolid(284, 6, 0.6f, 28, 24, CUP_GOLD); C2D_DrawRectSolid(286, 8, 0.62f, 24, 20, tsel == 5 ? C2D_Color32(120, 70, 20, 255) : C2D_Color32(0, 0, 0, 255)); draw_cup(292, 13, 0.64f, 1, CUP_GOLD); }      /* the trophies (Y) */
            {   /* the + / - button and the Prologue / Anna options */
                const u32 BLUEB = C2D_Color32(40, 100, 210, 255), BLK = C2D_Color32(0, 0, 0, 255);
                C2D_DrawRectSolid(8, 6, 0.6f, 28, 24, tsel == 4 ? GOLD : BLUEB); C2D_DrawRectSolid(10, 8, 0.62f, 24, 20, tsel == 4 ? C2D_Color32(120, 70, 20, 255) : BLK);
                draw_text(tb, plus_open ? "-" : "+", 17, 8, 0.7f, WHITE, 0);
                if (plus_open) {
                    const char *opts[3] = { "Prologue", "Anna", "Opening" };
                    for (int i = 0; i < 3; i++) {
                        float x = 44 + i * 92;
                        C2D_DrawRectSolid(x, 6, 0.6f, 88, 24, i == plus_sel ? GOLD : BLUEB); C2D_DrawRectSolid(x + 2, 8, 0.62f, 84, 20, BLK);
                        draw_text(tb, T(opts[i]), x + 8, 10, 0.5f, i == plus_sel ? GOLD : WHITE, 0);
                    }
                }
            }
        } else if (ok && mode == MODE_INTRO) {
            draw_text(tb, T("Tap or A: skip"), 8, 10, 0.4f, DIM, 304);
        } else if (ok && mode == 4) {
            const u32 BLUEB = C2D_Color32(40, 100, 210, 255), MAG = C2D_Color32(200, 30, 90, 255), BLK = C2D_Color32(0, 0, 0, 255);
            int pages = (jb_n + 4) / 5;
            for (int i = 0; i < 5 && jb_page * 5 + i < jb_n; i++) {                                    /* song titles */
                float y = 6 + i * 38;
                C2D_DrawRectSolid(4, y, 0.2f, 152, 34, i == jb_sel ? GOLD : BLUEB);
                C2D_DrawRectSolid(6, y + 2, 0.22f, 148, 30, BLK);
                char t[48]; jb_trim(!song_ok(tracks[jb_idx[jb_page * 5 + i]].name) ? "???" : tracks[jb_idx[jb_page * 5 + i]].title, t, sizeof t, 24);
                draw_text(tb, t, 10, y + 9, 0.38f, WHITE, 0);
            }
            char pg[24]; snprintf(pg, sizeof pg, "<   %d/%d   >", jb_page + 1, pages);
            draw_text(tb, pg, 40, 204, 0.5f, DIM, 0);
            for (int sl = 0; sl < PL_SLOTS; sl++) {                                                    /* playlist slots 1-6 | 7-12 */
                float x = 160 + (sl / 6) * 78, y = 6 + (sl % 6) * 34;
                C2D_DrawRectSolid(x, y, 0.2f, 76, 30, plist.sel == sl ? GOLD : MAG);
                C2D_DrawRectSolid(x + 2, y + 2, 0.22f, 72, 26, BLK);
                char nm[12]; snprintf(nm, sizeof nm, "%d", sl + 1);
                draw_text(tb, nm, x + 4, y + 2, 0.34f, MAG, 0);
                if (plist.slot[sl][0]) { char t[48]; jb_trim(track_title(plist.slot[sl]), t, sizeof t, 11); draw_text(tb, t, x + 4, y + 14, 0.3f, WHITE, 0); }
            }
            C2D_DrawRectSolid(160, 208, 0.2f, 156, 28, C2D_Color32(80, 200, 90, 255));
            draw_mid_word(tb, "Ready!  (Y)", 205, 214, 0.5f, BLK);
            draw_text(tb, T("L/R: page   A: add"), 4, 226, 0.3f, DIM, 152);
            if (prev_row >= 0 && !prev_on) draw_ref(r_mload, (int)(tick / 8), 32, 100, 0.8f);                 /* "Loading preview..." */
        } else if (ok && mode == 1) {
            draw_ref(r_book, page, 2, 13, 0.3f);
        } else if (ok) {
            int money = mode == 3 ? bar.tips : 0;
            if (hack_t) { C2D_DrawRectSolid(0, 0, 0.05f, 320, 240, C2D_Color32(0, 0, 0, 255)); draw_ref(r_hackbot, hack_frame(), PX(353), 0, 0.1f); }
            else draw_panel(tb, mixer_mode, money, WHITE);
            draw_drag();
            if (mode == 3 && juke_ready() && !hack_t && !dev_tools) draw_small_player(tb, WHITE);
            if (mode == 3) {                                  /* not drawn, only for the host tests */
                char pos[64]; snprintf(pos, sizeof pos, "day %d  client %d  stage %d", bar.day, bar.client, bar.stage);
                VA11_TEXT_TRACE(pos, 6, 6, 0.4f, DIM, 0);
                if (served_msg[0]) VA11_TEXT_TRACE(served_msg, 6, 6, 0.4f, DIM, 0);
                (void)pos;
            } else if (mode == 0) {
                char info[200]; snprintf(info, sizeof info, "%s  %d/%d", SCRIPTS[cur], li + 1, sc.count);
                draw_text(tb, info, 6, 6, 0.4f, DIM, 308);
            }
            if (mixer_mode && mx_done && mode == 2) {
                char r[120];
                if (mx_result) snprintf(r, sizeof r, "%s  (%s, %s, %s)  score %d", mx_result->name, mx_result->flavor, mx_result->kind, mx_result->size, mx_result->score);
                else snprintf(r, sizeof r, "Failed drink...");
                draw_text(tb, r, 6, 202, 0.4f, mx_result ? GOLD : DIM, 308);
            }
        }
        if (tlog.open) draw_log_bottom(tb, WHITE);
        if (mode == 3 && white_t) {                                    /* a twentieth whiter every 21 steps of 1/30 s */
            int w = white_t / 42 > 20 ? 20 : white_t / 42; const u32 c = C2D_Color32(255, 255, 255, w * 255 / 20);
            C2D_SceneBegin(top); C2D_DrawRectSolid(0, 0, 0.97f, 400, 240, c); C2D_SceneBegin(bot); C2D_DrawRectSolid(0, 0, 0.97f, 320, 240, c);
        }
        if (trans) { C2D_SceneBegin(top); draw_mosaic(trans, 400); C2D_SceneBegin(bot); draw_mosaic(trans, 320); }
        C3D_FrameEnd(0);
    }
    audio_exit();
    script_free(&sc);
    story_free(&story);
    for (int i = 0; i < nsheets; i++) if (sheets[i].h) C2D_SpriteSheetFree(sheets[i].h);
    C2D_TextBufDelete(tb);
    C2D_Fini(); C3D_Fini();
    if (R_SUCCEEDED(rc)) romfsExit();
    gfxExit();
    return 0;
}
