/*
 * $Id: sysv_msgrcv.c,v 1.2 2023-07-08 19:35:07 clib4devs Exp $
*/

#ifndef _SHM_HEADERS_H
#include "shm_headers.h"
#endif /* _SHM_HEADERS_H */

#ifndef _IPC_HEADERS_H
#include "ipc_headers.h"
#endif /* _IPC_HEADERS_H */

ssize_t
_msgrcv(int qid, void *msg, size_t mlen, long mtype, int flags) {
    ENTER();
    int ret = -1;

    SHOWVALUE(qid);
    SHOWPOINTER(msg);
    SHOWVALUE(mlen);
    SHOWVALUE(mtype);
    SHOWVALUE(flags);

    struct Clib4Resource *res = (APTR) OpenResource(RESOURCE_NAME);
    struct Msg *m, *prev;
    int nbytes;
    struct msqid_ds *qi;
    struct WProc *wp;
    BOOL waited = FALSE;

    if (!msg) {
        __set_errno(EFAULT);
        RETURN(ret);
        return ret;
    }

    __testcancel_f(__CLIB4);

    redo: /* Retry after waiting for queue to be non-empty */

    wp = 0;

    IPCLock(&res->msgcx.keymap);
    qi = GetIPCById(&res->msgcx.keymap, qid);
    if (qi) {
        ObtainSemaphore(qi->Lock);
    }
    IPCUnlock(&res->msgcx.keymap);
    if (qi) {
        /* msgtyp 0: the first message. > 0: the first of that type. < 0: the
         * first of the lowest type that is not above -msgtyp. */
        struct Msg *p;

        for (p = 0, m = qi->msg_first; m != NULL; p = m, m = m->Next) {
            if (mtype == 0 || m->Type == mtype)
                break;
        }
        if (mtype < 0) {
            struct Msg *best = NULL, *best_prev = NULL;

            for (p = 0, m = qi->msg_first; m != NULL; p = m, m = m->Next) {
                if (m->Type <= -mtype && (best == NULL || m->Type < best->Type)) {
                    best = m;
                    best_prev = p;
                }
            }
            m = best;
            p = best_prev;
        }
        prev = p;
        if (m && m->Size > mlen && !(flags & MSG_NOERROR)) {
            /* Too long: the message stays where it is */
            __set_errno(E2BIG);
        } else if (m) {
            if (prev) { /* Remove message from queue. */
                prev->Next = m->Next;
            } else {
                qi->msg_first = m->Next;
            }
            if (qi->msg_last == m) {
                qi->msg_last = prev;
            }
            nbytes = (m->Size <= mlen) ? m->Size : mlen;
            /* The type, then the text (cut to mlen with MSG_NOERROR) */
            CopyMem(&m->Type, msg, sizeof(int32) + nbytes);
            qi->msg_cbytes -= m->Size;
            qi->msg_qnum--;
            qi->msg_lrpid = SELFPID;
            qi->msg_rtime = time(NULL);
            FreeVec(m);
            ret = nbytes;
            /* Message read, now wake all processes waiting to write. */
            WakeList(qi->WList);
            qi->msg_perm.mode &= ~MSG_SENDWAIT;
        } else if (!(flags & IPC_NOWAIT)) {
            /* Schedule wait for messages. */
            wp = RequestWakeup(qi->RList);
            if (wp != NULL)
                qi->msg_perm.mode |= MSG_RECVWAIT;
            else
                __set_errno(ENOMEM);
        } else {
            __set_errno(ENOMSG);
        }
        ReleaseSemaphore(qi->Lock);
    } else {
        /* Removed while this call waited on it, or never a valid id */
        __set_errno(waited ? EIDRM : EINVAL);
    }

    if (wp) {
        int why = WaitList(wp);

        waited = TRUE;
        if (why == IPC_WAIT_CANCEL)
            __testcancel_f(__CLIB4);
        if (why != IPC_WAIT_WOKEN && IPCWaitInterrupted(why)) {
            RETURN(-1);
            return -1;
        }
        goto redo;
    }

    RETURN(ret);
    return ret;
}
