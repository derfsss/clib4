/*
 * $Id: stdlib_strtold_l.c,v 1.0 2026-12-20 12:00:00 clib4devs Exp $
*/

#include <stdlib.h>
#include <locale.h>

/*
 * long double has the same format as double, as for strtold().
 */
long double
strtold_l(const char *__restrict str, char **__restrict ptr, locale_t loc) {
    return strtod_l(str, ptr, loc);
}
