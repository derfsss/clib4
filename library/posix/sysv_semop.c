/*
 * $Id: sysv_semop.c,v 1.1 2023-07-08 17:36:42 clib4devs Exp $
*/

#ifndef _SHM_HEADERS_H
#include "shm_headers.h"
#endif /* _SHM_HEADERS_H */

#include <time.h>

/* semop(), and semtimedop() when timeout is not NULL: an operation that has
 * to wait then waits until the time is up, and the call fails with EAGAIN.
 * A waiter with a time limit cannot be suspended as the others are (nothing
 * would wake it when the time is up), so it looks again every tick. */
int
__semop_timed(int semid, const struct sembuf *ops, int nops, const struct timespec *timeout) {
    ENTER();
    struct semid_ds *si;
    int ret = -1;
    struct WProc *wp;
    int i, n = 0, t;
    int zW = 0, nW = 0;
    struct sem *sa;
    struct UndoInfo *ui = 0;
    uint32 mypid;
    struct timespec deadline = {0, 0};
    BOOL poll_again, timed_out = FALSE;
    BOOL waited = FALSE;
    int why = IPC_WAIT_WOKEN; /* what ended the last wait */

    SHOWVALUE(semid);
    SHOWPOINTER(ops);
    SHOWVALUE(nops);

    if (!ops) {
        __set_errno(EFAULT);
        goto out;
    }
    struct Clib4Resource *res = (APTR) OpenResource(RESOURCE_NAME);

    if (timeout != NULL) {
        clock_gettime(CLOCK_MONOTONIC, &deadline);
        deadline.tv_sec += timeout->tv_sec;
        deadline.tv_nsec += timeout->tv_nsec;
        if (deadline.tv_nsec >= 1000000000L) {
            deadline.tv_sec++;
            deadline.tv_nsec -= 1000000000L;
        }
        /* A zero time limit: done at once or not at all */
        timed_out = (BOOL) (timeout->tv_sec == 0 && timeout->tv_nsec == 0);
    }

redo:

    wp = 0;
    poll_again = FALSE;

    /* Lock */
    IPCLock(&res->semcx.keymap);
    si = GetIPCById(&res->semcx.keymap, semid);
    if (si) {
        ObtainSemaphore(si->Lock);
    }
    IPCUnlock(&res->semcx.keymap);

    if (si) {
        sa = si->sem_base;
        if (zW) {
            sa[n].semzcnt--;
        }
        if (nW) {
            sa[n].semncnt--;
        }
        zW = nW = 0;
        /* The wait was interrupted: no longer waiting, the signal is
         * delivered with the set's lock let go */
        if (why != IPC_WAIT_WOKEN) {
            ReleaseSemaphore(si->Lock);
            goto interrupted;
        }
        /* The operations are done in order, as one: each is tested against
         * the values the ones before it leave. So each is made as soon as
         * it passes, and if a later one cannot be done, the ones made are
         * taken back before returning or waiting. */
        for (i = 0; i < nops; i++) {
            n = ops[i].sem_num;
            if (n < 0 || n >= si->sem_nsems) {
                __set_errno(EFBIG);
                break;
            }
            if ((ops[i].sem_flg & SEM_UNDO) && !ui) {
                ui = GetUndo(res, semid, 1);
                /* No record to undo it by: nothing is done. */
                if (!ui) {
                    __set_errno(ENOMEM);
                    break;
                }
            }
            if (ops[i].sem_op > 0) { ; /* Nothing to do here, incrementing a semaphore always succeeds. */
            } else if (ops[i].sem_op < 0) {
                if (sa[n].semval < -ops[i].sem_op) {
                    if ((ops[i].sem_flg & IPC_NOWAIT) || timed_out) {
                        __set_errno(EAGAIN);
                    } else {
                        sa[n].semncnt++;
                        nW = 1;
                        if (timeout != NULL)
                            poll_again = TRUE;
                        else if ((wp = RequestWakeup(sa[n].nList)) == NULL) {
                            sa[n].semncnt--;
                            nW = 0;
                            __set_errno(ENOMEM);
                        }
                    }
                    break;
                }
            } else { /* ==0 */
                if (sa[n].semval > 0) {
                    if ((ops[i].sem_flg & IPC_NOWAIT) || timed_out) {
                        __set_errno(EAGAIN);
                    } else {
                        sa[n].semzcnt++;
                        zW = 1;
                        if (timeout != NULL)
                            poll_again = TRUE;
                        else if ((wp = RequestWakeup(sa[n].zList)) == NULL) {
                            sa[n].semzcnt--;
                            zW = 0;
                            __set_errno(ENOMEM);
                        }
                    }
                    break;
                }
            }
            sa[n].semval += ops[i].sem_op;
        }
        if (i < nops) { /* Not done: take back the operations made */
            int k;

            for (k = i - 1; k >= 0; k--)
                sa[ops[k].sem_num].semval -= ops[k].sem_op;
        } else { /* All operations done: record them and wake whoever waits */
            mypid = SELFPID;
            for (i = 0; i < nops; i++) {
                n = ops[i].sem_num;
                t = ops[i].sem_op;
                sa[n].sempid = mypid;
                if (ops[i].sem_flg & SEM_UNDO) {
                    ui->Adj[n] -= t;
                }
                if (sa[n].semval == 0) {
                    WakeList(sa[n].zList);
                } else if (t > 0) {
                    WakeList(sa[n].nList);
                }
            }
            si->sem_otime = time(NULL);
            ret = 0;
        }
        ReleaseSemaphore(si->Lock);
    } else {
        /* Removed while this call waited on it, or never a valid id */
        if (why != IPC_WAIT_WOKEN)
            goto interrupted;
        __set_errno(waited ? EIDRM : EINVAL);
    }

    if (wp) {
        why = WaitList(wp);
        waited = TRUE;
        goto redo;
    }

    if (poll_again) {
        struct timespec now;

        why = IPCPollInterrupt();
        if (why != IPC_WAIT_WOKEN) {
            waited = TRUE;
            goto redo;
        }
        /* The break of an exit that ends this thread is seen by the next look */
        __thread_wait_f(__CLIB4, THREAD_WAITS);
        Delay(1);
        __thread_wait_f(__CLIB4, THREAD_WAITED);
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (now.tv_sec > deadline.tv_sec ||
            (now.tv_sec == deadline.tv_sec && now.tv_nsec >= deadline.tv_nsec))
            timed_out = TRUE;   /* one last look, then EAGAIN */
        waited = TRUE;
        goto redo;
    }
    goto out;

interrupted:
    /* EINTR if a handler ran; otherwise look again (or EIDRM if the set
     * has gone meanwhile) */
    if (!IPCWaitInterrupted(why)) {
        why = IPC_WAIT_WOKEN;
        goto redo;
    }

out:

    RETURN(ret);
    return ret;
}

int
_semop(int semid, const struct sembuf *ops, int nops) {
    return __semop_timed(semid, ops, nops, NULL);
}
