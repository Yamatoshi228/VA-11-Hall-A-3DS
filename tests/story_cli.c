/* stdin: "kind day client stage [key=val ...]" -> stdout: "script pointer" of the first matching row, or "none" */
#include "../source/story.h"
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    StoryTable t;
    if (story_load(&t, argc > 1 ? argv[1] : "build_data/romfs/story.tsv") < 0) return 2;
    char line[1024];
    while (fgets(line, sizeof line, stdin)) {
        StoryCtx c; ctx_clear(&c);
        char word[16], kind; int day, client, stage, off = 0;
        if (sscanf(line, "%15s %d %d %d %n", word, &day, &client, &stage, &off) < 4) continue;
        kind = word[0] == 'd' ? 'd' : 'm';
        char *tok = strtok(line + off, " \n");
        while (tok) { char *eq = strchr(tok, '='); if (eq) { *eq = 0; ctx_set(&c, tok, eq + 1); } tok = strtok(NULL, " \n"); }
        const StoryRow *r = story_match(&t, kind, day, client, stage, &c);
        if (r) printf("%s %d\n", r->script, r->pointer); else puts("none");
    }
    story_free(&t);
    return 0;
}
