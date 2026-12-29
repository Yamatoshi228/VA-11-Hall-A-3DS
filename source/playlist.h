/* Jukebox playlist (pure C): 12 numbered slots like the game's playlist editor.
 * Tap a song to put it in the first free slot; tap a slot to select it, tap another slot to swap,
 * tap the selected slot again to remove it. */
#ifndef VA11_PLAYLIST_H
#define VA11_PLAYLIST_H

#define PL_SLOTS 12
#define PL_NAME 40

typedef struct {
    char slot[PL_SLOTS][PL_NAME];      /* sound names; "" = empty */
    int sel;                           /* slot picked for a swap, -1 if none */
} Playlist;

enum { PL_NOTHING, PL_SELECTED, PL_SWAPPED, PL_REMOVED };

void pl_init(Playlist *p);
int  pl_add(Playlist *p, const char *name);            /* slot used, or -1 if full / invalid name */
int  pl_tap(Playlist *p, int slot);                    /* the editing rule above; returns one of PL_* */
int  pl_count(const Playlist *p);
int  pl_names(const Playlist *p, char out[][PL_NAME], int max);    /* non-empty slots in order (compacted) */
int  pl_save(const Playlist *p, const char *path);                 /* 0 on success */
int  pl_load(Playlist *p, const char *path);                       /* 0 on success; rejects damaged files */

#endif
