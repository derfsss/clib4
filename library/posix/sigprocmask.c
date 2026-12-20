/*
 * $Id: signal_sigprocmask.c,v 1.6 2006-01-08 12:04:24 clib4devs Exp $
*/

#ifndef _SIGNAL_HEADERS_H
#include "signal_headers.h"
#endif /* _SIGNAL_HEADERS_H */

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
    }

    result = OK;

out:

    RETURN(result);
    return (result);
}
