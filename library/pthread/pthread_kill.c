/*
  $Id: pthread_kill.c,v 1.00 2022-07-18 12:09:49 clib4devs Exp $

  Copyright (C) 2014 Szilard Biro
  Copyright (C) 2018 Harry Sintonen
  Copyright (C) 2019 Stefan "Bebbo" Franke - AmigaOS 3 port

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any damages
  arising from the use of this software.

  Permission is granted to anyone to use this software for any purpose,
  including commercial applications, and to alter it and redistribute it
  freely, subject to the following restrictions:

  1. The origin of this software must not be misrepresented; you must not
     claim that you wrote the original software. If you use this software
     in a product, an acknowledgment in the product documentation would be
     appreciated but is not required.
  2. Altered source versions must be plainly marked as such, and must not be
     misrepresented as being the original software.
  3. This notice may not be removed or altered from any source distribution.
*/

#ifndef _TIME_HEADERS_H
#include "time_headers.h"
#endif /* _TIME_HEADERS_H */

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

#include "common.h"
#include "pthread.h"

int
pthread_kill(pthread_t thread, int sig) {
    ThreadInfo *inf = GetThreadInfo(thread);

    /* Validate thread exists and is active */
    if (inf == NULL || inf->task == NULL)
        return ESRCH;

    if (inf->status == THREAD_STATE_IDLE ||
        inf->status == THREAD_STATE_DESTRUCT ||
        inf->status == THREAD_STATE_TERMINATED)
        return ESRCH;

    /* Validate signal number */
    if (sig < 0 || sig >= NSIG)
        return EINVAL;

    /* sig == 0: just check if thread exists (POSIX) */
    if (sig == 0)
        return 0;

    /* An ignored signal is discarded when it is sent (POSIX): it must not
     * wake the thread, which would end a call it is blocked in. That is
     * SIG_IGN, and SIG_DFL for a signal whose default action raise() does
     * not carry out (all but SIGINT, SIGTERM, SIGKILL and SIGALRM). */
    {
        struct _clib4 *__clib4 = __CLIB4;
        signal_handler_t handler = __clib4->__signal_handler_table[sig - SIGHUP];

        if (handler == SIG_IGN ||
            (handler == SIG_DFL && sig != SIGINT && sig != SIGTERM && sig != SIGKILL && sig != SIGALRM))
            return 0;
    }

    /* To the calling thread: the handler runs before pthread_kill() returns. */
    if ((struct Task *) inf->task == FindTask(NULL)) {
        raise(sig);
        return 0;
    }

    /* To another thread: mark the signal pending in its set and wake it.
     * The library runs it on that thread where it waits (see
     * __thread_take_signals_hook in dos.h). thread_sem keeps the thread
     * from ending between the check and the Signal(), as in
     * pthread_cancel(). */
    MutexObtain(thread_sem);

    if (inf->task == NULL || inf->status == THREAD_STATE_IDLE ||
        inf->status == THREAD_STATE_DESTRUCT ||
        inf->status == THREAD_STATE_TERMINATED) {
        MutexRelease(thread_sem);
        return ESRCH;
    }

    __atomic_fetch_or(&inf->pending_signals, 1U << sig, __ATOMIC_ACQ_REL);
    __CLIB4->__thread_signals_sent = 1;
    Signal((struct Task *) inf->task, __SIGNAL_WAKE);

    MutexRelease(thread_sem);

    return 0;
}