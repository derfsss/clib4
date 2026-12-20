/*
 * $Id: pthread_sigmask.c,v 1.0 2026-12-20 12:00:00 clib4devs Exp $
*/

#ifndef _SIGNAL_HEADERS_H
#include "signal_headers.h"
#endif /* _SIGNAL_HEADERS_H */

#include "common.h"
#include "pthread.h"

/* Examines and changes the calling thread's signal mask. sigprocmask()
 * does the work, as it acts on the calling thread's own mask (see
 * __thread_sigmask_hook in dos.h); unlike it, pthread_sigmask() returns
 * the error number instead of setting errno (POSIX). */
int
pthread_sigmask(int how, const sigset_t *set, sigset_t *oset) {
    int saved_errno = errno;
    int error = 0;

    if (sigprocmask(how, set, oset) != 0)
        error = errno;

    errno = saved_errno;
    return error;
}
