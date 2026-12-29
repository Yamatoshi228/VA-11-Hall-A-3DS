/* Anna's chapter: the game's interrogation (script 1.2/anna.txt, steps from its annacontrol script).
 * Jill picks questions; which ones are offered next depends on the last pick. */
#ifndef VA11_ANNA_H
#define VA11_ANNA_H
#define ANNA_QUESTIONS 9
typedef enum { ANNA_PLAY, ANNA_ASK, ANNA_END } AnnaStep;
typedef struct {
    int step;                    /* the game's cur_stage */
    char pick;                   /* 'a', 'b', 'c': the branch the last question opened */
    unsigned asked;              /* bit i = question i+1 has been asked, in this or an earlier visit */
} Anna;
void anna_start(Anna *a, unsigned asked);
/* what happens now: ANNA_PLAY sets *pointer; ANNA_ASK fills q[0..*n-1] with question numbers 1..9 */
AnnaStep anna_next(Anna *a, int *pointer, int q[3], int *n);
int anna_ask(Anna *a, int question);          /* returns the script pointer of the answer */
void anna_scene_done(Anna *a, int has_step, int step);
const char *anna_question(int question);
#endif
