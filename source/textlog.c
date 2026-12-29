#include <stdio.h>
#include <string.h>
#include "textlog.h"
void textlog_clear(TextLog *l) { l->first = l->n = l->open = l->top = l->t = 0; }
void textlog_add(TextLog *l, const char *speaker, const char *text) {
    if (!text[0]) return;
    l->first = (l->first + TEXTLOG_MAX - 1) % TEXTLOG_MAX;
    char *d = l->line[l->first];
    int n = snprintf(d, TEXTLOG_LEN, "%s%s%s", speaker, speaker[0] ? ": " : "", text);
    if (n >= TEXTLOG_LEN) {                                             /* cut between two letters, not inside one */
        n = TEXTLOG_LEN - 1;
        while (n > 0 && ((unsigned char)d[n - 1] & 0xC0) == 0x80) n--;
        if (n > 0 && (unsigned char)d[n - 1] >= 0xC0) n--;
        d[n] = 0;
    }
    if (l->n < TEXTLOG_MAX) l->n++;
}
void textlog_undo(TextLog *l) { if (l->n) { l->first = (l->first + 1) % TEXTLOG_MAX; l->n--; } }
const char *textlog_get(const TextLog *l, int i) { return i < 0 || i >= l->n ? NULL : l->line[(l->first + i) % TEXTLOG_MAX]; }
void textlog_open(TextLog *l) { l->open = 1; l->top = 0; l->t = 0; }
void textlog_close(TextLog *l) { l->open = 0; }
int textlog_up(TextLog *l) { if (l->n - 3 <= l->top) return 0; l->top++; return 1; }
int textlog_down(TextLog *l) { if (l->top <= 0) return 0; l->top--; return 1; }
float textlog_bar(const TextLog *l) { return l->n > 3 ? (float)l->top / (float)(l->n - 3) : 0; }
