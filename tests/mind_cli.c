/* prints, for days 1 to 19, what Jill needs to focus ("-" = nothing) */
#include "../source/shop.h"
#include <stdio.h>
int main(void) { for (int d = 1; d <= 19; d++) { const char *n = focus_need(d); printf("%d %s\n", d, n ? n : "-"); } return 0; }
