/*
* $Id: backtrace_symbols.c,v 1.0 2025-03-02 12:06:14 clib4devs Exp $
*/

#ifndef _STDLIB_HEADERS_H
#include "stdlib_headers.h"
#endif /* _STDLIB_HEADERS_H */

#include <libraries/elf.h>
#include <proto/elf.h>

#include <execinfo.h>

/* The longest line for one address, with its end. */
#define BACKTRACE_LINE_SIZE 256

/* Writes the line for one address of a backtrace, without a line feed, and
 * returns what snprintf() returns. The line is
 * "<address> <module>+<offset> [<kind of module, or source file>]", or the
 * address alone when nothing is known about it. */
int
__backtrace_line(void *address, char *line, size_t size) {
    struct _clib4 *__clib4 = __CLIB4;
    struct DebugSymbol *symbol;
    const char *name;
    int len;

    DECLARE_DEBUGBASE_R(__clib4);

    symbol = ObtainDebugSymbol(address, NULL);
    if (symbol == NULL)
        return snprintf(line, size, "%p", address);

    /* The name of the module may be NULL. */
    name = symbol->Name ? (const char *) symbol->Name : "???";

    switch (symbol->Type) {
        case DEBUG_SYMBOL_68K_MODULE:
            len = snprintf(line, size, "%p %s+0x%lx [68k module]", address, name, (unsigned long) symbol->Offset);
            break;
        case DEBUG_SYMBOL_NATIVE_MODULE:
            len = snprintf(line, size, "%p %s+0x%lx [native module]", address, name, (unsigned long) symbol->Offset);
            break;
        case DEBUG_SYMBOL_KERNEL_MODULE:
            len = snprintf(line, size, "%p %s+0x%lx [kernel module]", address, name, (unsigned long) symbol->Offset);
            break;
        case DEBUG_SYMBOL_MODULE:
        case DEBUG_SYMBOL_MODULE_STABS:
            /* The function's name when it is known, with the module's name
               behind it; else the module's name and the source file. */
            if (symbol->SourceFunctionName != NULL)
                len = snprintf(line, size, "%p %s+0x%lx [%s]", address, (const char *) symbol->SourceFunctionName,
                               (unsigned long) symbol->Offset,
                               symbol->Name ? (const char *) symbol->Name
                                            : symbol->SourceFileName ? (const char *) symbol->SourceFileName : "");
            else
                len = snprintf(line, size, "%p %s+0x%lx [%s]", address, name, (unsigned long) symbol->Offset,
                               symbol->SourceFileName ? (const char *) symbol->SourceFileName : "");
            break;
        default:
            /* Fallback to address */
            len = snprintf(line, size, "%p", address);
            break;
    }

    ReleaseDebugSymbol(symbol);

    return len;
}

/* The length of the line in a buffer of the given size, for the result of snprintf(). */
static size_t
line_length(int len, size_t size) {
    if (len < 0)
        return 0;
    return ((size_t) len < size) ? (size_t) len : size - 1;
}

char **
backtrace_symbols(void *const *buffer, int size) {
    struct _clib4 *__clib4 = __CLIB4;
    char line[BACKTRACE_LINE_SIZE];
    char **symbols;
    char *text;
    size_t total = 0, room;
    int i;

    if (buffer == NULL || size <= 0)
        return NULL;

    /* The caller releases the result with one free() of the array, so the
     * strings lie in the block of the array, after it. First their sizes. */
    for (i = 0; i < size; i++)
        total += line_length(__backtrace_line(buffer[i], line, sizeof(line)), sizeof(line)) + 1;

    /* One more byte: an empty string, for a line that finds no room below. */
    symbols = __malloc_r(__clib4, (size_t) size * sizeof(char *) + total + 1);
    if (!symbols)
        return NULL;

    text = (char *) &symbols[size];
    room = total;
    text[total] = '\0';

    for (i = 0; i < size; i++) {
        size_t len = line_length(__backtrace_line(buffer[i], line, sizeof(line)), sizeof(line));

        /* What is known about an address can have changed since the sizes
         * were added up: a line that became longer is cut to the room left. */
        if (room == 0) {
            symbols[i] = (char *) &symbols[size] + total;
            continue;
        }
        if (len + 1 > room)
            len = room - 1;

        memcpy(text, line, len);
        text[len] = '\0';
        symbols[i] = text;

        text += len + 1;
        room -= len + 1;
    }

    return symbols;
}
