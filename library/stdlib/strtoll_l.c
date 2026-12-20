/*
 * $Id: stdlib_strtoll_l.c,v 1.0 2026-12-20 12:00:00 clib4devs Exp $
*/

#include <stdlib.h>
#include <locale.h>

/*
 * There are no locale objects to select from, so, like strtod_l(), this
 * converts in the program's current locale.
 */
long long
strtoll_l(const char *__restrict str, char **__restrict ptr, int base, locale_t loc) {
    (void) loc;

    return strtoll(str, ptr, base);
}
