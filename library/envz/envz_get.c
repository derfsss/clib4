/*
 * $Id: envz_envz_get.c,v 1.0 2023-04-16 12:04:22 clib4devs Exp $
*/

#ifndef _STDLIB_HEADERS_H
#include "stdlib_headers.h"
#endif /* _STDLIB_HEADERS_H */

#ifndef _STRING_HEADERS_H
#include "string_headers.h"
#endif /* _STRING_HEADERS_H */

#include <argz.h>
#include <envz.h>

#include "buf_findstr.h"

char *
envz_get(const char *envz, size_t envz_len, const char *name) {
    char *buf_ptr = (char *) envz;
    size_t buf_len = envz_len;
    size_t name_len = strlen(name);

    while (buf_len) {
        if (_buf_findstr(name, &buf_ptr, &buf_len)) {
            const char *start = buf_ptr - name_len;

            /* The name is the name of an entry only where an entry starts:
               "FOO" is not the entry "AFOO=1". */
            if (start != envz && start[-1] != '\0')
                continue;

            if (*buf_ptr == '=') {
                buf_ptr++;
                return (char *) buf_ptr;
            } else {
                if (*buf_ptr == '\0')
                    /* NULL entry. */
                    return NULL;
            }
        }
    }
    /* No matching entries found. */
    return NULL;
}
