/* The log of past lines (the game's log_obj, textlog_obj and log_text): the last thirty, three at a time, the newest at the bottom. */
#ifndef TEXTLOG_H
#define TEXTLOG_H
#define TEXTLOG_MAX 30
#define TEXTLOG_LEN 900
typedef struct { char line[TEXTLOG_MAX][TEXTLOG_LEN]; int first, n;      /* a ring: `first` is the newest */
    int open, top, t; } TextLog;                                       /* top = how many lines it is scrolled up; t = frames since it opened */
void textlog_clear(TextLog *l);
void textlog_add(TextLog *l, const char *speaker, const char *text);   /* a line the player has read and left */
void textlog_undo(TextLog *l);                                         /* the player went back to it */
const char *textlog_get(const TextLog *l, int i);                      /* 0 = the newest; NULL if there is none */
void textlog_open(TextLog *l);
void textlog_close(TextLog *l);
int textlog_up(TextLog *l);                                            /* 1 = it moved */
int textlog_down(TextLog *l);                                          /* 1 = it moved */
float textlog_bar(const TextLog *l);                                   /* the bar at the side: 0 = the newest lines, 1 = the oldest */
#endif
