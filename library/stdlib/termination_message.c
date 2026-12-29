/*
 * $Id: stdlib_termination_message.c,v 1.6 2006-01-08 12:04:26 clib4devs Exp $
*/

#ifndef _STDLIB_HEADERS_H
#include "stdlib_headers.h"
#endif /* _STDLIB_HEADERS_H */

#ifndef _SIGNAL_HEADERS_H
#include "signal_headers.h"
#endif /* _SIGNAL_HEADERS_H */

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

void
__print_termination_message(const char *termination_message) {
    struct _clib4 *__clib4 = __CLIB4;

    /* No "printed already" flag here: a static one belongs to the library,
       so only the first program after the library was loaded had its
       message. Each caller prints once on its way to _exit(). */
    if (NOT __clib4->__no_standard_io && __clib4->__stdio_initialized) {
        fputs((termination_message != NULL) ? termination_message : "Abnormal program termination", stderr);
        fputc('\n', stderr);
    }
}
