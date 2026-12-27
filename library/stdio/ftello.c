/*
 * $Id: stdio_ftello.c,v 1.2 2006-01-08 12:04:24 clib4devs Exp $
*/

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

/* ftello() is ftell() with a result of the type "off_t", which has 64
   bits here while "long int" has 32. */
off_t
ftello(FILE *stream) {
	off_t result;

    ENTER();

    result = ftello64(stream);

    LEAVE();

	return(result);
}
