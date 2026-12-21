/*
 * $Id: sysv_msgctl.c,v 1.2 2023-07-08 13:59:43 clib4devs Exp $
*/

#ifndef _SHM_HEADERS_H
#include "shm_headers.h"
#endif /* _SHM_HEADERS_H */

#ifndef _IPC_HEADERS_H
#include "ipc_headers.h"
#endif /* _IPC_HEADERS_H */

static void msg_destroy(struct msqid_ds *qi) {
    struct Msg *m, *rm;
    if(qi) {
        m=qi->msg_first;
        while(m) {
            rm=m;
            m=m->Next;
            FreeVec(rm);
        }
        FreeSysObject(ASOT_SEMAPHORE,qi->Lock);
        FreeSysObject(ASOT_LIST,qi->WList);
        FreeSysObject(ASOT_LIST,qi->RList);
        FreeVec(qi);
    }
}

int
_msgctl(int qid, int cmd, struct msqid_ds *buf) {
    ENTER();

    SHOWVALUE(qid);
    SHOWVALUE(cmd);
    SHOWPOINTER(buf);

    struct Clib4Resource *res = (APTR) OpenResource(RESOURCE_NAME);
    int ret = -1;
    struct msqid_ds *qi;
    IPCLock(&res->msgcx.keymap);
    qi = GetIPCById(&res->msgcx.keymap, qid);
    if (qi) {
        ObtainSemaphore(qi->Lock);
        switch (cmd) {
            case IPC_STAT:
                if (buf) {
                    CopyMem(qi, buf, sizeof(struct msqid_ds));
                    ret = 0;
                } else
                    __set_errno(EFAULT);
                break;
            case IPC_SET:
                if (buf != NULL && buf->msg_qbytes > 0) {
                    /* TODO: Check permissions. */
                    qi->msg_qbytes = buf->msg_qbytes;
                    IPCSetPerm(&qi->msg_perm, &buf->msg_perm);
                    qi->msg_ctime = time(NULL);
                    ret = 0;
                } else
                    __set_errno(buf ? EINVAL : EFAULT);
                break;
            case IPC_RMID:
                /* Schedule all tasks waiting on this queue so they can fail. */
                WakeList(qi->WList);
                WakeList(qi->RList);
                /* The queue lock is only ever obtained with the map lock held, which we keep
                 * until the queue is gone, so nobody can take it between here and its free. */
                ReleaseSemaphore(qi->Lock);
                /* And remove the queue. */
                IPCRmId(&res->msgcx.keymap, qid, (void (*)(struct IPCGeneric *)) msg_destroy);
                qi = NULL;
                ret = 0;
                break;
            default:
                __set_errno(EINVAL);
        }
        if (qi)
            ReleaseSemaphore(qi->Lock);
    } else {
        __set_errno(EINVAL);   /* not a valid id */
    }
    IPCUnlock(&res->msgcx.keymap);

    RETURN(ret);
    return ret;
}
