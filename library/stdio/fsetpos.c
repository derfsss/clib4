/*
 * $Id: stdio_fsetpos.c,v 1.9 2024-07-20 12:04:24 clib4devs Exp $
*/

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

int
fsetpos(FILE *stream, fpos_t *pos) {
    int result = EOF;
    struct _clib4 *__clib4 = __CLIB4;

    ENTER();

    SHOWPOINTER(stream);
    SHOWPOINTER(pos);

    assert(stream != NULL && pos != NULL);

    if (stream == NULL || pos == NULL) {
        SHOWMSG("invalid parameters");

        __set_errno_r(__clib4, EFAULT);
        RETURN(result);
        return result;
    }

    /* fseek() returns 0 when it succeeds. Its result decides, not errno,
       which may hold the error of an earlier call. */
    if (fseek(stream, (long int) (*pos), SEEK_SET) != OK) {
        SHOWMSG("fseek failed");
        goto out;
    }

    result = OK;

out:

    RETURN(result);
    return (result);
}
