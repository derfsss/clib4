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
 * pending by raise(), as one raised by the program itself. Returns
 * __THREAD_SIGNALS_NONE if no such signal was pending,
 * __THREAD_SIGNALS_HANDLED if a handler of the program ran, and
 * __THREAD_SIGNALS_IGNORED otherwise (the signals were ignored, blocked or
 * had their default action). */
int
__run_thread_signals(struct _clib4 *__clib4) {
    uint32_t pending;
    BOOL handled = FALSE;
    BOOL ran;
    int sig;

    if (__clib4->__thread_signals_sent == 0 || __clib4->__thread_take_signals_hook == NULL)
        return __THREAD_SIGNALS_NONE;

    /* The wake first, then the set: a signal sent in between sets the wake
     * again, so none is lost. On the main task the wake may also be one
     * raise() left for a blocking socket call (__signal_wake_pending);
     * that one stays. */
    if ((struct Task *) __clib4->self != FindTask(NULL) || !__clib4->__signal_wake_pending)
        SetSignal(0, __SIGNAL_WAKE);

    pending = __clib4->__thread_take_signals_hook();
    if (pending == 0)
        return __THREAD_SIGNALS_NONE;

    /* The caller waits no more while a handler runs, and says so again before
     * it goes on waiting */
    __thread_wait_f(__clib4, THREAD_WAITED);

    for (sig = 1; pending != 0 && sig < NSIG; sig++) {
        if ((pending & (1U << sig)) != 0) {
            pending &= ~(1U << sig);
            __raise_r(__clib4, sig, FALSE, &ran);
            if (ran)
                handled = TRUE;
        }
    }

    return handled ? __THREAD_SIGNALS_HANDLED : __THREAD_SIGNALS_IGNORED;
}

/* TRUE if a handler ran for a signal pthread_kill() sent the calling thread. */
BOOL
__deliver_thread_signals(struct _clib4 *__clib4) {
    return __run_thread_signals(__clib4) == __THREAD_SIGNALS_HANDLED;
}

/* Called when a wait in the socket library failed with EINTR. TRUE if a
 * caught signal's wake (__SIGNAL_WAKE) ended it: one raise() sent the main
 * task, or one pthread_kill() sent this thread, whose signals run here.
 * The wait then fails with EINTR; otherwise its EINTR was a break (^C). */
BOOL
__interrupted_by_signal(struct _clib4 *__clib4) {
    if (__take_signal_wake_f(__clib4) || __run_thread_signals(__clib4) != __THREAD_SIGNALS_NONE) {
        __set_errno(EINTR);
        return TRUE;
    }
    return FALSE;
}

/* Called after a blocking socket call, with its result. The thread's wake
 * (__SIGNAL_WAKE) is in the socket library's break mask, so a signal sent
 * with pthread_kill() ends the call with EINTR; its handler runs here.
 * Returns TRUE if the call failed only because of such signals and none of
 * them ran a handler: the caller then makes the call again, as POSIX does
 * not let an ignored signal interrupt a call. */
BOOL
__restart_after_thread_signals(struct _clib4 *__clib4, int result) {
    int saved_errno = __get_errno();
    int ran = __run_thread_signals(__clib4);

    __set_errno(saved_errno);

    return result < 0 && saved_errno == EINTR && ran == __THREAD_SIGNALS_IGNORED;
}
