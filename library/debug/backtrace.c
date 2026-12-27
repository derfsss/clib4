/*
* $Id: backtrace.c,v 1.0 2025-03-02 12:06:14 clib4devs Exp $
*/

#ifndef _STDLIB_HEADERS_H
#include "stdlib_headers.h"
#endif /* _STDLIB_HEADERS_H */

#include <execinfo.h>

/* The start of a stack frame (PowerPC SysV ABI): the address of the frame
 * before it, and the place where the functions that this frame's function
 * calls save their own return address. */
typedef struct StackFrame {
    struct StackFrame *prev;
    void *return_address;
} StackFrame;

__attribute__((noinline)) int
backtrace(void **buffer, int max_frames) {
    StackFrame *frame;
    int count = 0;

    if (buffer == NULL || max_frames <= 0)
        return 0;

    /* The first entry is the address this function returns to, in the function
     * that called it. It is in the link register: it is on the stack only if
     * this function saves it there, so the compiler is asked for it. */
    buffer[count++] = __builtin_return_address(0);

    /* A function saves its return address in the frame of its caller. From
     * the caller's frame on, the return address of the function a frame
     * belongs to is therefore read from the frame before it. */
    frame = (StackFrame *) __builtin_frame_address(0);
    if (frame != NULL)
        frame = frame->prev;

    while (count < max_frames && frame != NULL) {
        StackFrame *prev = frame->prev;

        /* The end of the chain, a chain that does not lead up the stack, or
         * a frame with no return address: there is nothing more to follow.
         * Every entry counted is one that was written. */
        if (prev == NULL || prev <= frame || prev->return_address == NULL)
            break;

        buffer[count++] = prev->return_address;
        frame = prev;
    }

    return count;
}
