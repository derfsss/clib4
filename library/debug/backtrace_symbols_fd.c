/*
* $Id: backtrace_symbols.c,v 1.0 2025-03-02 12:06:14 clib4devs Exp $
*/

#ifndef _STDLIB_HEADERS_H
#include "stdlib_headers.h"
#endif /* _STDLIB_HEADERS_H */

#include <execinfo.h>

void
backtrace_symbols_fd(void *const *buffer, int size, int fd) {
    char line[256];

    if (buffer == NULL || size <= 0)
        return;

    /* One line for each address, each with its line feed. */
    for (int i = 0; i < size; i++) {
        int len = __backtrace_line(buffer[i], line, sizeof(line) - 1);

        if (len < 0)
            len = 0;
        else if ((size_t) len > sizeof(line) - 2)
            len = (int) sizeof(line) - 2;

        line[len++] = '\n';
        write(fd, line, len);
    }
}
