/*
 * $Id: stdlib_aligned_alloc.c,v 1.0 2021-02-22 19:26:25 clib4devs Exp $
*/

#ifndef _STDLIB_HEADERS_H
#include "stdlib_headers.h"
#endif /* _STDLIB_HEADERS_H */

#include <malloc.h>
#include <stdint.h>

void *
aligned_alloc(size_t align, size_t size) {
    ENTER();

    /* The alignment must be a power of two; 0 is not an alignment (C17 7.22.3.1). */
    if (align == 0 || (align & -align) != align) {
        __set_errno(EINVAL);
        RETURN(NULL);
        return NULL;
    }

    if (size > SIZE_MAX - align) {
        __set_errno(ENOMEM);
        RETURN(NULL);
        return NULL;
    }

    if (align <= SIZE_ALIGN) {
        LEAVE();
        return malloc(size);
    }

    LEAVE();

    return memalign(align, size);
}
