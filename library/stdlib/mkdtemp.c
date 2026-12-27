/*
 * $Id: stdlib_mkdtemp.c,v 1.5 2006-01-08 12:04:26 clib4devs Exp $
*/

#ifndef _STDLIB_HEADERS_H
#include "stdlib_headers.h"
#endif /* _STDLIB_HEADERS_H */

#include <sys/stat.h>

char *
mkdtemp(char *name_template) {
    char *result = NULL;
    size_t len;
    int retries = 100;

    ENTER();

    SHOWSTRING(name_template);

    assert(name_template != NULL);

    if (name_template == NULL) {
        SHOWMSG("invalid name template");

        __set_errno(EFAULT);
        goto out;
    }

    /* The template has to end in six 'X' (POSIX). */
    len = strlen(name_template);
    if (len < 6 || memcmp(name_template + len - 6, "XXXXXX", 6) != 0) {
        SHOWMSG("the template does not end in XXXXXX");
        __set_errno(EINVAL);
        goto out;
    }

    /* mkdir() tells whether the name was free, so that no other program
       can take it between a test and the creation. A name that exists
       calls for another try. */
    do {
        __randname(name_template + len - 6);

        if (mkdir(name_template, 0700) == 0) {
            result = name_template;
            goto out;
        }
    } while (--retries > 0 && __get_errno() == EEXIST);

    SHOWMSG("could not create directory");

    memcpy(name_template + len - 6, "XXXXXX", 6);

out:

    RETURN(result);
    return (result);
}
