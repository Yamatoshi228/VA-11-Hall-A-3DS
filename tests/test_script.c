#include "../source/script.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    DLine l;
    const char *s1 = "[SHOW:185,sprite_gil][XS:jilltalk,1][C:13]Jill:[C:C] Oh Bo-... eh?[STOPLIP:]";
    int ok = script_parse_line(s1, strlen(s1), &l);
    assert(ok && !strcmp(l.speaker, "Jill") && !strcmp(l.text, "Oh Bo-... eh?"));
    assert(l.nshow == 1 && l.show[0].x == 185 && !strcmp(l.show[0].obj, "sprite_gil"));
    free(l.text);
    ok = script_parse_line("[C:13]Jill:[C:C] hi", 19, &l);
    assert(ok && l.speaker_col == 13 && !strcmp(l.speaker, "Jill"));
    free(l.text);
    ok = script_parse_line("plain line", 10, &l);
    assert(ok && l.speaker_col == -1);
    free(l.text);
    const char *s2 = "[XS:dantalk,1][C:15]Dana:[C:C] Left it where I was #last standing.[XS:danhide,1][E:7][STOPLIP:]";
    ok = script_parse_line(s2, strlen(s2), &l);
    assert(ok && !strcmp(l.text, "Left it where I was last standing.") && l.pointer == 7);
    assert(l.nhide == 0 && l.ncue == 1 && l.cue[0].kind == CUE_LEAVE && !strcmp(l.cue[0].name, "dan") && l.cue[0].at == (int)strlen(l.text));      /* the goodbye is said before the guest goes */
    free(l.text);
    const char *s3 = "[XS:gilface,fucked][XS:giltalk,1][C:19]Gil:[C:C] Hm.[XS:giltalk,0][STOPLIP:]";
    ok = script_parse_line(s3, strlen(s3), &l);
    assert(ok && l.nface == 1 && !strcmp(l.face[0].prefix, "gil") && !strcmp(l.face[0].face, "fucked"));
    assert(!strcmp(l.talker, "gil") && !strcmp(l.text, "Hm."));
    free(l.text);
    const char *s4 = "[XS:jilltalk,1][C:13]Jill:[C:C] Oh.[XS:ph,1}[E:7][STOPLIP:]";   /* typo present in the game's script11 */
    ok = script_parse_line(s4, strlen(s4), &l);
    assert(ok && l.pointer == 7 && !strcmp(l.text, "Oh."));
    free(l.text);
    /* sounds: where in the text they come, and commands on a line of their own go to the next text */
    const char *s5 = "[XS:jilltalk,1][C:13]Jill:[C:C] Hey! Wait! I'm coming ov [SHAKE:]- OUCH.[BANG:][STOPLIP:]";
    ok = script_parse_line(s5, strlen(s5), &l);
    assert(ok && l.ncue == 2 && l.cue[0].kind == CUE_SHAKE && !strcmp(l.text + l.cue[0].at, "- OUCH.") && l.cue[1].kind == CUE_BANG && l.cue[1].at == (int)strlen(l.text));
    free(l.text);
    const char *s6 = "[SOUND:pageturn]First[SHOW:0,wdigfh_play][SHOW:185,sprite_gil]";
    ok = script_parse_line(s6, strlen(s6), &l);
    assert(ok && l.ncue == 2 && l.cue[0].kind == CUE_SOUND && l.cue[0].at == 0 && !strcmp(l.cue[0].name, "pageturn") && l.cue[1].kind == CUE_WDIGFH);
    free(l.text);
    /* pictures over the scene */
    const char *s7 = "[SHOW:0,minicg_alma][XS:almatalk,1][C:27]Alma:[C:C] AH![XS:minicg,1][FRAME:][SHOW:185,hack_obj]";
    ok = script_parse_line(s7, strlen(s7), &l);
    assert(ok && l.ncue == 4 && l.cue[0].kind == CUE_CARD && !strcmp(l.cue[0].name, "alma") && l.cue[0].at == 0 && l.cue[1].kind == CUE_CG_OFF && l.cue[2].kind == CUE_FRAME && l.cue[3].kind == CUE_HACK && l.cue[3].at == 3);
    free(l.text);
    long cues[CUE_KINDS] = { 0 };
    const char *s8 = "[CHANNEL:6][XS:click,0][P:30][XS:anface,sad]Hey[XS:daki,1][CHAT:pachi][STOPLIP:]";
    ok = script_parse_line(s8, strlen(s8), &l);
    assert(ok && l.ncue == 4 && l.cue[0].kind == CUE_CHANNEL && !strcmp(l.cue[0].name, "6") && l.cue[1].kind == CUE_PAUSE && l.cue[1].at == 0 && !strcmp(l.cue[1].name, "30") && l.cue[2].kind == CUE_DAKI && l.cue[3].kind == CUE_CHAT && l.cue[3].at == 3 && !strcmp(l.cue[3].name, "pachi"));
    free(l.text);
    long total = 0, files = 0, bad = 0;
    for (int i = 1; i < argc; i++) {
        Script s;
        int n = script_load(&s, argv[i]);
        if (n < 0) { printf("FAIL load %s\n", argv[i]); bad++; continue; }
        for (int k = 0; k < s.count; k++)
            if (!s.lines[k].text[0] || strchr(s.lines[k].text, '[') ) { bad++; if (bad < 6) printf("odd line %s:%d: %s\n", argv[i], k, s.lines[k].text); }
        for (int k = 0; k < s.count; k++) for (int c = 0; c < s.lines[k].ncue; c++) cues[s.lines[k].cue[c].kind]++;
        total += n; files++;
        script_free(&s);
    }
    printf("extras: %ld chats, %ld pauses, %ld channels, %ld releases, %ld Annas on TV, %ld fades\n", cues[CUE_CHAT], cues[CUE_PAUSE], cues[CUE_CHANNEL], cues[CUE_CHANGE], cues[CUE_ANNATV], cues[CUE_FADE]);
    if (files > 15) assert(cues[CUE_CHAT] == 87 && cues[CUE_PAUSE] == 19 && cues[CUE_CHANNEL] == 10 && cues[CUE_CHANGE] == 10 && cues[CUE_ANNATV] == 5 && cues[CUE_FADE] == 1 && cues[CUE_DAKI] == 1 && cues[CUE_TIPSY] == 1 && cues[CUE_GOGO] == 1);
    printf("sounds: %ld shakes, %ld crashes, %ld shots, %ld bangs, %ld named\n", cues[CUE_SHAKE], cues[CUE_CRASH], cues[CUE_BOOM], cues[CUE_BANG], cues[CUE_SOUND]);
    if (files > 15) assert(cues[CUE_SHAKE] == 14 && cues[CUE_CRASH] == 5 && cues[CUE_BOOM] == 8 && cues[CUE_BANG] == 4 && cues[CUE_SOUND] == 2 && cues[CUE_SILENCE] == 1 && cues[CUE_WDIGFH] == 1 && cues[CUE_ENDSONGS] == 1);
    printf("pictures: %ld cards, %ld glitches, %ld hacks, %ld ID cards, %ld panel changes\n", cues[CUE_CARD], cues[CUE_GLITCH], cues[CUE_HACK], cues[CUE_ID], cues[CUE_FRAME]);
    if (files > 15) assert(cues[CUE_CARD] == 3 && cues[CUE_GLITCH] == 3 && cues[CUE_HACK] == 1 && cues[CUE_ID] == 1 && cues[CUE_ID_OFF] == 1 && cues[CUE_FRAME] == 2);
    printf("OK: %ld files, %ld dialogue lines, %ld suspicious\n", files, total, bad);
    return bad != 0;
}
