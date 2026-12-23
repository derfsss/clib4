/*
 * $Id: signal_sigprocmask.c,v 1.6 2006-01-08 12:04:24 clib4devs Exp $
*/

#ifndef _SIGNAL_HEADERS_H
#include "signal_headers.h"
#endif /* _SIGNAL_HEADERS_H */

/* POSIX: "If there are any pending unblocked signals after the call to
   sigprocmask(), at least one of those signals shall be delivered before
   sigprocmask() returns." A raise() of a blocked signal is pending in
   local_raised_signals_blocked (raise.c), a kill() from another task in
   __kill_pending (kill.c, for the main process). Each one taken is raised
   once; one still blocked by a handler that is running stays pending. */
static void
deliver_unblocked(struct _clib4 *__clib4, sigset_t mask) {
    int sig;

    for (sig = SIGHUP; sig < NSIG && sig < 32; sig++) {
        uint32 bit = 1U << sig;

        if ((__clib4->local_raised_signals_blocked & bit) == 0 || (mask & bit) != 0 ||
            (__clib4->local_signals_blocked & bit) != 0)
            continue;
        if ((__atomic_fetch_and(&__clib4->local_raised_signals_blocked, ~bit, __ATOMIC_SEQ_CST) & bit) != 0)
            raise(sig);
    }

    __kill_deliver(__clib4, 0, TRUE);
}

int
sigprocmask(int how, const sigset_t *set, sigset_t *oset) {
    int result = ERROR;
    struct _clib4 *__clib4 = __CLIB4;

    ENTER();

    SHOWVALUE(how);
    SHOWPOINTER(set);
    SHOWPOINTER(oset);

    /* The mask of the calling thread (see __current_sigmask_f()). */
    sigset_t *mask = __current_sigmask_f(__clib4);

    /* how is only looked at when there is a set to apply. */
    if (set != NULL && (how < SIG_BLOCK || how > SIG_SETMASK)) {
        SHOWMSG("invalid operating mode");

        __set_errno_r(__clib4, EINVAL);
        goto out;
    }

    if (oset != NULL)
        (*oset) = (*mask);

    if (set != NULL) {
        SHOWVALUE(*set);

        switch (how) {
            case SIG_BLOCK:

                SHOWMSG("SIG_BLOCK");

                (*mask) |= (*set);
                break;

            case SIG_UNBLOCK:

                SHOWMSG("SIG_UNBLOCK");

                (*mask) &= ~(*set);
                break;

            case SIG_SETMASK:

                SHOWMSG("SIG_SETMASK");

                (*mask) = (*set);
                break;
        }

        deliver_unblocked(__clib4, *mask);
    }

    result = OK;

out:

    RETURN(result);
    return (result);
}
