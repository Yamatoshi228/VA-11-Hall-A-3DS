#include <stdio.h>
#include <string.h>
#include "trophy.h"
/* the ids are the game's own; names and words as on Steam, except the face of DENKO (the font has no such letters) and the last one */
const Trophy TROPHY[TROPHIES] = {
    [TR_GAME_START] = { "GAME_START", "Welcome to Valhalla!", "What can I get you?" },
    [TR_CHAPTER_1] = { "CHAPTER_1", "G'evening", "The chapter's name means \"First\"" },
    [TR_CHAPTER_2] = { "CHAPTER_2", "Coming right up", "This chapter's name means \"Bitter\"" },
    [TR_CHAPTER_3] = { "CHAPTER_3", "Time to mix drinks and change lives", "And this one means \"Sweet\". Ain't that sweet?" },
    [TR_END_GAME] = { "END_GAME", "Please come again", "And thank you for playing" },
    [TR_NGPLUS] = { "NGPLUS", "Welcome back!", "Here for another round?" },
    [TR_RUM_GET] = { "RUM_GET", "Caci... que?", "It's not everyday a client gives you a gift" },
    [TR_SEI] = { "SEI", "Deep breaths", "Chat behind the bar with a bandaged girl" },
    [TR_DORO] = { "DORO", "Don't call me Becky!", "Chat with Becky behind the bar" },
    [TR_DEADLINE] = { "DEADLINE", "I feel like an adult", "Make sure Jill pays all of her bills" },
    [TR_DISTRACTION] = { "DISTRACTION", "Focus!", "Make sure Jill doesn't get distracted even once" },
    [TR_BAD_END] = { "BAD_END", "Cozy hell", "Get the \"Bad\" ending" },
    [TR_DOROTHY_ENDING] = { "DOROTHY_ENDING", "Dorothinquisition!", "Get Dorothy's ending" },
    [TR_CURRY_ENDING] = { "CURRY_ENDING", "Tim's Curry", "Help a guy open his curry stand" },
    [TR_CONCERT_ENDING] = { "CONCERT_ENDING", "Listen to my song!", "Attend a concert" },
    [TR_ALMA_ENDING] = { "ALMA_ENDING", "Sisterly bonding", "Get Alma's ending" },
    [TR_GOOD_END] = { "GOOD_END", "And now, for something completely different...", "Get to the good ending" },
    [TR_CYBERFUNK] = { "CYBERFUNK", "Cyberfunk", "Decorate Jill's room in the most flamboyant way possible" },
    [TR_CREVICE] = { "CREVICE", "Underappreciated drink", "There's a drink nobody asks for..." },
    [TR_RIGHT_WRONG] = { "RIGHT_WRONG", "I know what I said", "Sometimes a wrong drink can be the right thing" },
    [TR_FLAWLESS_DAY] = { "FLAWLESS_DAY", "Flawless Service", "Get a flawless service bonus" },
    [TR_FLAWLESS_GAME] = { "FLAWLESS_GAME", "Employee of the month", "Get ALL the flawless service bonuses" },
    [TR_ANNA] = { "ANNA", "Did you miss me?", "Somebody is back" },
    [TR_DENKO] = { "DENKO", "(' w ')", "You don't need to be in a stream to see the audience react" },
    [TR_PLAYLIST] = { "PLAYLIST", "I like it, okay?", "Fill your playlist (ALL of it) with a song you like" },
    [TR_ROOM_BUY] = { "ROOM_BUY", "So unnecessary", "Fill the room with all the clutter" },
    [TR_NANOCAMO] = { "NANOCAMO", "Living with style", "Unlock all the decoration options" },
    [TR_JUKEBOX] = { "JUKEBOX", "Hit the jukebox", "Unlock all the songs" },
    [TR_SHOOTER_FIND] = { "SHOOTER_FIND", "Hey Jules", "Play a video game" },
    [TR_SHOOTER_WIN] = { "SHOOTER_WIN", "In the name of beauty!", "Win a video game" },
    [TR_LEXI] = { "LEXI", "An old friend", "A certain drink might bring Dana's old friend to the bar." },
    [TR_JESS] = { "JESS", "On a hacking pilgrimage", "Serving a certain drink to a hacker will bring another hacker to the bar" },
    [TR_TOMCAT] = { "TOMCAT", "A different breed of cat", "Serving certain drink to one cat might bring another cat to the bar" },
    [TR_PLATINUM] = { "PLATINUM", "Every last one", "Get all the other trophies (the three guests do not count)" } };

int trophy_earn(Trophies *t, int id) {
    if (id < 0 || id >= TROPHIES || t->got[id]) return 0;
    t->got[id] = 1; t->queue[t->nqueue++] = id;
    if (id != TR_PLATINUM) {                            /* the game asks for all but Lexi, Jess and Tomcat */
        for (int i = 0; i < TR_LEXI; i++) if (!t->got[i]) return 1;
        trophy_earn(t, TR_PLATINUM);
    }
    return 1;
}
int trophy_count(const Trophies *t) { int n = 0; for (int i = 0; i < TROPHIES; i++) n += t->got[i]; return n; }
int trophy_next(Trophies *t) {
    if (!t->nqueue) return -1;
    int id = t->queue[0];
    memmove(t->queue, t->queue + 1, sizeof t->queue[0] * (size_t)--t->nqueue);
    return id;
}
int trophy_save(const Trophies *t, const char *path) {
    char tmp[300]; snprintf(tmp, sizeof tmp, "%s.new", path);      /* written beside the old one first, so that a full card loses nothing */
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    for (int i = 0; i < TROPHIES; i++) if (t->got[i]) fprintf(f, "%s\n", TROPHY[i].id);
    int bad = ferror(f); if (fclose(f) || bad) { remove(tmp); return -1; }
    remove(path);
    return rename(tmp, path) ? -1 : 0;
}
static int read_list(Trophies *t, const char *path) {
    FILE *f = fopen(path, "r"); char l[80];
    if (!f) return 0;
    while (fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; for (int i = 0; i < TROPHIES; i++) if (!strcmp(TROPHY[i].id, l)) t->got[i] = 1; }
    fclose(f); return 1;
}
void trophy_load(Trophies *t, const char *path) {
    memset(t, 0, sizeof *t);
    char tmp[300]; snprintf(tmp, sizeof tmp, "%s.new", path);
    if (!read_list(t, path)) read_list(t, tmp);         /* switched off between the two steps of a save */
}
