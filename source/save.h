/* Save games (pure C): a small text file per slot, written atomically, parsed defensively.
 * 6 pages x 4 slots like the game's "Life Backup" app. */
#ifndef VA11_SAVE_H
#define VA11_SAVE_H
#include <stddef.h>
#include "bar.h"

#define SAVE_VERSION 1
#define SAVE_PAGES 6
#define SAVE_PER_PAGE 4
#define SAVE_SLOTS (SAVE_PAGES * SAVE_PER_PAGE)
#define SAVE_MAX_ACTORS 4

typedef struct { char obj[40]; int x; char face[24]; } SaveActor;     /* a portrait that is on stage */

typedef struct {
    int day, client, stage, phase;       /* phase: BarPhase */
    char script[24]; int pointer;        /* the scene to replay when phase == BAR_SCENE */
    char orders[16];
    int drunk, tips, earned, served, stage_set;
    int mistakes, career, fails;
    int funds;                           /* Jill's wallet (the hub's Funds) */
    unsigned owned;                      /* shop items bought (bit per item) */
    unsigned bills;                      /* bills that were paid: 1 subscription, 2 electricity, 4 rent */
    int wall, table; unsigned camo;      /* Nanocamo: the wallpaper and the table cover in use, and those bought */
    StoryCtx ctx;                        /* story flags + the last served drink */
    int nactors; SaveActor actors[SAVE_MAX_ACTORS];
    int volume;                          /* music volume 0..256 */
    long long when;                      /* unix time of the save */
} SaveData;

typedef struct { int valid; int day, phase; long long when; } SaveInfo;

int  save_mkdirs(const char *dir);                                      /* 0 on success */
int  save_write(const char *dir, int slot, const SaveData *d);          /* slot 0..SAVE_SLOTS-1; 0 on success */
int  save_read(const char *dir, int slot, SaveData *d);                 /* 0 on success; rejects damaged or out-of-range files */
void save_info(const char *dir, int slot, SaveInfo *i);
int  save_delete(const char *dir, int slot);

void save_capture(SaveData *d, const Bar *b, int volume, long long now);   /* actors are filled in by the caller */
int  save_apply(const SaveData *d, Bar *b, const StoryTable *story);       /* 0 on success */
/* "Day 5- Bar" and "11/12/2024 21:55:57" */
void save_title(const SaveInfo *i, char *out, size_t n);
void save_stamp(long long when, char *out, size_t n);

#endif
