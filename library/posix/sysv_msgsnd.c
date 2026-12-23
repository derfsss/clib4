/*
 * $Id: sysv_msgsnd.c,v 1.2 2023-07-08 18:25:10 clib4devs Exp $
*/

#ifndef _SHM_HEADERS_H
#include "shm_headers.h"
#endif /* _SHM_HEADERS_H */

#ifndef _IPC_HEADERS_H
#include "ipc_headers.h"
#endif /* _IPC_HEADERS_H */

int
_msgsnd(int qid, const void *msg, size_t mlen, int flags) {
    ENTER();
    struct msqid_ds *qi;
    int ret = -1;
    size_t bleft;
    struct Msg *m, *lm;
    struct WProc *wp;
    BOOL waited = FALSE;

    SHOWVALUE(qid);
    SHOWPOINTER(msg);
    SHOWVALUE(mlen);
    SHOWVALUE(flags);

    if (!msg) {
        __set_errno(EFAULT);
        RETURN(ret);
        return ret;
    }
    /* POSIX: the message type must be greater than zero */
    if (*(const int32 *) msg < 1) {
        __set_errno(EINVAL);
        RETURN(ret);
        return ret;
    }

    struct Clib4Resource *res = (APTR) OpenResource(RESOURCE_NAME);

    __testcancel_f(__CLIB4);

redo: /* Retry after waiting for queue to not be full. */

    wp = 0;

    IPCLock(&res->msgcx.keymap);
    qi = GetIPCById(&res->msgcx.keymap, qid);
    if (qi) {
        ObtainSemaphore(qi->Lock);
    }
    IPCUnlock(&res->msgcx.keymap);

    if (qi) {
        bleft = qi->msg_qbytes - qi->msg_cbytes;
        if (bleft >= mlen) {
            m = AllocVecTags(mlen + sizeof(struct Msg),
                             AVT_Type, MEMF_SHARED,
                             TAG_DONE);
            if (m) {
                m->Next = 0;
                m->Size = mlen;
                CopyMem(msg, &m->Type, mlen + sizeof(int32));
                /* Add message */
                lm = qi->msg_last;
                if (lm) { /* Queue was not empty */
                    lm->Next = m;
                } else { /* Queue was empty */
                    qi->msg_first = m;
                }
                qi->msg_last = m;
                /* Update counters */
                qi->msg_qnum++;
                qi->msg_cbytes += mlen;
                qi->msg_stime = time(NULL);

                /* Signal waiting tasks. */
                WakeList(qi->RList);
                qi->msg_perm.mode &= ~MSG_RECVWAIT;

                ret = 0;
            } else {
                __set_errno(ENOMEM);
            }
        } else if (mlen > qi->msg_qbytes) {
            /* It can never fit: no flag makes such a send succeed (MSG_NOERROR is
             * for msgrcv()), and saying it did would lose the message. */
            __set_errno(EINVAL);
        } else if (!(flags & IPC_NOWAIT)) {
            /* Suspend until space available. */
            wp = RequestWakeup(qi->WList);
            if (wp != NULL)
                qi->msg_perm.mode |= MSG_SENDWAIT;
            else
                __set_errno(ENOMEM);
        } else {
            __set_errno(EAGAIN);
        }
        if (!wp) {
            qi->msg_lspid = SELFPID;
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
