/*
 * $Id: stat_umask.c,v 1.8 2026-12-20 12:00:00 clib4devs Exp $
*/

#ifndef _STAT_HEADERS_H
#include "stat_headers.h"
#endif /* _STAT_HEADERS_H */

#ifndef _USERGROUP_HEADERS_H
#include "usergroup_headers.h"
#endif /* _USERGROUP_HEADERS_H */

/* The file mode creation mask is this process' own (struct _clib4's
 * __file_mode_mask), which open() and mkdir() apply. When usergroup.library
 * is available the new mask is passed on to it as well, for the programs
 * that ask it. */
mode_t
umask(mode_t new_mask) {
    struct _clib4 *__clib4 = __CLIB4;
    mode_t result;

    ENTER();

    SHOWVALUE(new_mask);

    result = __clib4->__file_mode_mask;
    __clib4->__file_mode_mask = new_mask & (S_IRWXU | S_IRWXG | S_IRWXO);

    if (__ensure_usergroup_library(__clib4))
        __umask(__clib4->__file_mode_mask);

    RETURN(result);
    return (result);
}
