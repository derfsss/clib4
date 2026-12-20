/*
 * $Id: posix_thread_signals.c,v 1.0 2026-12-20 12:00:00 clib4devs Exp $
*/

#ifndef _SIGNAL_HEADERS_H
#include "signal_headers.h"
#endif /* _SIGNAL_HEADERS_H */

#ifndef _STDLIB_HEADERS_H
#include "stdlib_headers.h"
#endif /* _STDLIB_HEADERS_H */

/* Runs, on the calling thread, the signals that pthread_kill() has sent to
 * it (see __thread_take_signals_hook in dos.h). A blocked signal is left
 * pending by raise(), as one raised by the program itself. Returns TRUE if a
 * handler of the program ran, so that the caller's wait ends with EINTR. */
BOOL
__deliver_thread_signals(struct _clib4 *__clib4) {
    uint32_t pending;
    BOOL handled = FALSE;
    BOOL ran;
    int sig;

    if (__clib4->__thread_signals_sent == 0 || __clib4->__thread_take_signals_hook == NULL)
        return FALSE;

    /* The wake first, then the set: a signal sent in between sets the wake
     * again, so none is lost. On the main task the wake may also be one
     * raise() left for a blocking socket call (__signal_wake_pending);
     * that one stays. */
    if ((struct Task *) __clib4->self != FindTask(NULL) || !__clib4->__signal_wake_pending)
        SetSignal(0, __SIGNAL_WAKE);

    pending = __clib4->__thread_take_signals_hook();

    for (sig = 1; pending != 0 && sig < NSIG; sig++) {
        if ((pending & (1U << sig)) != 0) {
            pending &= ~(1U << sig);
            __raise_r(__clib4, sig, FALSE, &ran);
            if (ran)
                handled = TRUE;
        }
    }

    return handled;
}
