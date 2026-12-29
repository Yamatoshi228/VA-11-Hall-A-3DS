/* The recipe book (pure C): the four tabs, their lists, and the pages they lead to, as in the game's textx / bb / bc / ba objects.
 * Pages are numbered 1..24, the frames of the game's "recipes" sprite. */
#ifndef VA11_BOOK_H
#define VA11_BOOK_H

#define BOOK_PAGES 24
#define BOOK_LIST 6                         /* the most drinks one list holds */

typedef enum { BOOK_HOME, BOOK_INDEX, BOOK_PAGE } BookView;
typedef enum { TAB_NAME, TAB_FLAVOR, TAB_TYPE, TAB_BOTTLES } BookTab;
typedef enum { BK_ABS = 0, BK_RUM = 1, BK_FED = 2, BK_TEA = 3 } BookBottle;      /* also the place on the shelf: 2 x 2 */
enum { BKEY_UP = 1, BKEY_DOWN = 2, BKEY_LEFT = 4, BKEY_RIGHT = 8, BKEY_A = 16, BKEY_B = 32, BKEY_PREV = 64, BKEY_NEXT = 128 };
typedef enum { BOOK_NOTHING, BOOK_TAB, BOOK_PICK, BOOK_OPEN, BOOK_TAKE } BookEvent;

typedef struct {
    BookView view; BookTab tab;
    int group[3];                           /* the open letter / flavor / type of each tab */
    int in_drinks, drink;                   /* the cursor is on the drinks, and on which one */
    int page;                               /* 1..24 */
    int bottle;                             /* cursor on the shelf: index into the available bottles */
} Book;

void book_language(int russian);                                  /* its pages and lists follow the Russian alphabet */
void book_reset(Book *b);                   /* the welcome page, as each time a drink is started */
int book_groups(BookTab tab);               /* 8 letters, 5 flavors, 5 types */
const char *book_group_name(BookTab tab, int group);
const char *book_drink_name(int page);
int book_list(BookTab tab, int group, int out[BOOK_LIST]);          /* the pages in that list, in the game's order */
/* What is on the shelf: Plumfume always; from day 5 absinthe, or rum if both of Stella's day 3 orders were right; tea once bought. */
int book_bottles(int day, int stella_ok, int have_tea, BookBottle out[3]);
const char *book_bottle_id(BookBottle b);   /* the drink's id in drinks.tsv */
/* One press.  BOOK_TAKE: the bottle under the cursor was chosen. */
BookEvent book_input(Book *b, int keys, const BookBottle *shelf, int nshelf);

#endif
