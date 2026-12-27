/*
 * $Id: stdio_fseeko.c,v 1.2 2006-01-08 12:04:24 clib4devs Exp $
*/

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

/* fseeko() is fseek() with an offset of the type "off_t", which has 64
   bits here while "long int" has 32. */
int
fseeko(FILE *stream, off_t offset, int wherefrom) {
	int result;

    ENTER();

    result = (fseeko64(stream, offset, wherefrom) == 0) ? 0 : -1;

    RETURN(result);
	return(result);
}
