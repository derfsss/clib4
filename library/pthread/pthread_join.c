/*
  $Id: pthread_join.c,v 1.00 2022-07-18 12:09:49 clib4devs Exp $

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

/* The joined thread, or another one, called exit(): the main thread leaves
 * through its own exit path instead of returning into the program, also when
 * the thread had ended before the join began to wait and so could not wake
 * it. Not from the joins that the exit itself makes. */
static void
leave_if_requested(const ThreadInfo *me) {
    struct _clib4 *__clib4 = __CLIB4;

    if (me == &threads[0] && __clib4->__exit_requested && !__pthread_exit_runs) {
        __clib4->__exit_requested = FALSE;
        _exit(__clib4->__exit_value);
    }
}

int
pthread_join(pthread_t thread, void **value_ptr) {
    ThreadInfo *inf = GetThreadInfo(thread);

    if (inf == NULL)
        return ESRCH;

    if (inf->parent == NULL)
        return ESRCH;

    ThreadInfo *me = GetCurrentThreadInfo();
    struct Task *task = FindTask(NULL);

    if (inf->detached)
        return EINVAL;

    if ((struct Task *) inf->task == task)
        return EDEADLK;

    D(("pthread_join[%ld]: About to acquire thread_sem (first time)\n", thread));
    MutexObtain(thread_sem);
    D(("pthread_join[%ld]: Acquired thread_sem, status=%d\n", thread, inf->status));

    /* Check if thread already terminated */
    if (inf->status == THREAD_STATE_DESTRUCT || inf->status == THREAD_STATE_TERMINATED) {
        D(("pthread_join[%ld]: Thread already terminated, cleaning up\n", thread));
        if (value_ptr)
            *value_ptr = inf->ret;

        _pthread_clear_threadinfo(inf);
        MutexRelease(thread_sem);
        leave_if_requested(me);
        return 0;
    }

    /* Thread still running - register as joiner */
    /* Only if we are a pthread thread (me != NULL) */
    int status = (me != NULL) ? me->status : THREAD_STATE_IDLE;
    if (me) {
        /* Add self to joiners list */
        me->status = THREAD_STATE_JOINING;
        me->join_thread_id = thread; /* I am waiting for 'thread' */
        me->join_result = NULL;
        AddHead((struct List *)&join_list, (struct Node *)&me->join_node);
        D(("pthread_join[%ld]: Added self (id=%d) to join_list\n", thread, me->thread_id));
    }

    D(("pthread_join[%ld]: Releasing thread_sem, waiting for signal\n", thread));
    MutexRelease(thread_sem);

    /* Wait for thread to finish */
    if (me) {
        /* The main thread also wakes for a break, which _exit() on another
         * thread sends (dos.h, __exit_requested). */
        uint32_t break_mask = (me == &threads[0]) ? SIGBREAKF_CTRL_C : 0;
        BOOL break_held = FALSE;

        for (;;) {
            /* Check status under lock BEFORE calling Wait().
             * This closes the race window where the target finishes and signals
             * us between the MutexRelease above (or a loop iteration) and Wait().
             * Without this check, the signal could be lost, leaving us stuck
             * in Wait() forever.
             *
             * NOTE: We do NOT call SetSignal(0, join_signal_mask) here.
             * Doing so would destroy signals sent by other threads that already
             * finished (e.g. threads 1..4 all signaling while we are joining
             * thread 0), causing the subsequent joins to block forever waiting
             * for a signal that was already consumed and then wiped out. The
             * check-before-wait pattern below is sufficient to avoid spurious
             * blocks without discarding valid pending signals. */
            MutexObtain(thread_sem);
            D(("pthread_join[%ld]: checking status=%d\n", thread, inf->status));

            if (inf->status == THREAD_STATE_DESTRUCT || inf->status == THREAD_STATE_TERMINATED) {
                break; /* Target confirmed done, we hold thread_sem for cleanup */
            }

            /* Cancelled: off the list first, as this thread's slot, and the
             * node in it, are cleared and used again once it has ended. The
             * target stays joinable (POSIX). */
            if (me->canceled && me->cancelstate == PTHREAD_CANCEL_ENABLE &&
                status != THREAD_STATE_TERMINATING) {
                Remove((struct Node *)&me->join_node);
                me->status = status;
                MutexRelease(thread_sem);
                pthread_exit(PTHREAD_CANCELED);
            }
            MutexRelease(thread_sem);

            /* Target still running - block until signaled */
            D(("pthread_join[%ld]: Going to Wait() for signal mask=0x%lx\n", thread, (unsigned long)me->join_signal_mask));
            __pthread_wait_begin(me);
            uint32_t sigs = Wait(me->join_signal_mask | me->cancel_signal_mask | break_mask);
            if (__pthread_wait_end(me)) {
                MutexObtain(thread_sem);
                Remove((struct Node *)&me->join_node);
                MutexRelease(thread_sem);
                __pthread_end_now(me);
            }
            D(("pthread_join[%ld]: Wait() returned, sigs=0x%lx\n", thread, (unsigned long)sigs));

            if (sigs & break_mask) {
                struct _clib4 *__clib4 = __CLIB4;

                /* Another thread ended the process (_exit() on a pthread,
                 * dos.h): the main thread stops waiting and leaves through
                 * its own exit path. */
                if (__clib4->__exit_requested) {
                    /* Taken once: the exit path joins every thread. */
                    __clib4->__exit_requested = FALSE;
                    MutexObtain(thread_sem);
                    Remove((struct Node *)&me->join_node);
                    me->status = status;
                    MutexRelease(thread_sem);
                    _exit(__clib4->__exit_value);
                }
                /* A break for the program: no longer waited for here, and
                 * posted again once the join is done, for its own check. */
                break_mask = 0;
                break_held = TRUE;
            }
        }

        /* We hold thread_sem and target is confirmed DESTRUCT/TERMINATED */
        Remove((struct Node *)&me->join_node);
        me->status = status;

        if (value_ptr)
            *value_ptr = inf->ret;

        _pthread_clear_threadinfo(inf);

        MutexRelease(thread_sem);
        leave_if_requested(me);
        if (break_held)
            SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);
        return 0;

    } else {
        /* GetCurrentThreadInfo() returned NULL - caller is not a recognized
         * pthread thread (main thread is threads[0] and always valid).
         * Cannot join without a valid caller context. */
        return ESRCH;
    }
}
