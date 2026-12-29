#include "shop.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *field(char **p) {                       /* next tab-separated field (may be empty) */
    if (!*p) return NULL;
    char *f = *p, *t = strchr(f, '\t');
    if (t) { *t = 0; *p = t + 1; } else *p = NULL;
    return f;
}

const char *focus_need(int day) {
    static const char *const need[20] = { [2] = "shop_plant", [3] = "mikisong", [4] = "porndl", [5] = "shop_fan", [7] = "shop_daruma", [8] = "shop_shoulder",
        [9] = "shop_beerlot", [10] = "shop_poster", [11] = "shop_christmas", [12] = "lightdl", [14] = "shop_y2k", [15] = "shop_snatcher", [16] = "shop_maneki",
        [17] = "shop_miki", [18] = "housedl" };
    return day < 0 || day > 19 ? NULL : need[day];
}

int home_line_for_day(int day, int owns_massager, unsigned bills) {
    static const int line[20] = { 0, 1, 2, 3, 6, 4, 7, 8, 9, 11, 12, 13, 14, 16, 17, 18, 19, 20, 21, 23 };
    if (day < 1 || day > 19) return 0;
    if (day == 8 && owns_massager) return 10;
    if (day == 4 && (bills & 1)) return 5;
    if (day == 12 && (bills & 2)) return 15;
    if (day == 18 && (bills & 4)) return 22;
    return line[day];
}

int shop_load(Shop *s, const char *path) {
    memset(s, 0, sizeof *s);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    char line[1200];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *p = line, *kind = field(&p);
        if (!kind) continue;
        if (!strcmp(kind, "item") && s->nitems < SHOP_MAX) {
            char *n = field(&p), *price = field(&p), *flag = field(&p), *name = field(&p), *desc = field(&p);
            if (!n || !price || !flag || !name) continue;
            ShopItem *it = &s->item[s->nitems++];
            it->price = atoi(price);
            snprintf(it->flag, sizeof it->flag, "%s", flag);
            snprintf(it->name, sizeof it->name, "%s", name);
            snprintf(it->desc, sizeof it->desc, "%s", desc ? desc : "");
        } else if (!strcmp(kind, "layer") && s->nlayers < SHOP_LAYERS) {
            char *flag = field(&p), *spr = field(&p);
            if (!flag || !spr) continue;
            snprintf(s->layer[s->nlayers].flag, sizeof s->layer[0].flag, "%s", flag);
            snprintf(s->layer[s->nlayers].sprite, sizeof s->layer[0].sprite, "%s", spr);
            s->nlayers++;
        } else if (!strcmp(kind, "song") && s->nsongs < SHOP_SONGS) {
            char *song = field(&p), *flag = field(&p);
            if (!song || !flag) continue;
            snprintf(s->song[s->nsongs].song, sizeof s->song[0].song, "%s", song);
            snprintf(s->song[s->nsongs].flag, sizeof s->song[0].flag, "%s", flag);
            s->nsongs++;
        }
    }
    fclose(f);
    return s->nitems ? 0 : -1;
}

int shop_owns(const Shop *s, unsigned owned, const char *flag) {
    for (int i = 0; i < s->nitems; i++) if ((owned >> i & 1u) && !strcmp(s->item[i].flag, flag)) return 1;
    return 0;
}

int shop_pages(int ngplus) { return ngplus ? 3 : 2; }

int shop_on_sale(const Shop *s, int i, int day) { return i >= 0 && i < s->nitems && (day > 2 || strcmp(s->item[i].flag, "shop_beerlot")); }

int shop_can_buy(const Shop *s, unsigned owned, int funds, int i) {
    return i >= 0 && i < s->nitems && !(owned >> i & 1u) && funds >= s->item[i].price;
}

int shop_buy(const Shop *s, unsigned *owned, int *funds, int i) {
    if (!shop_can_buy(s, *owned, *funds, i)) return -1;
    *funds -= s->item[i].price;
    *owned |= 1u << i;
    return 0;
}

int shop_song_unlocked(const Shop *s, unsigned owned, const char *song) {
    for (int i = 0; i < s->nsongs; i++)
        if (!strcmp(s->song[i].song, song)) return !strcmp(s->song[i].flag, "-") || shop_owns(s, owned, s->song[i].flag);
    return 1;
}
