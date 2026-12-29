/* Force-included (-include) when the PC tests are built on Windows. */
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#define mkdir(p, m) _mkdir(p)
static inline char *win_mkdtemp(char *t) { return _mktemp(t) && _mkdir(t) == 0 ? t : NULL; }
#define mkdtemp win_mkdtemp
#endif
