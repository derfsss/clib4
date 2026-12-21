/*
 * $Id: sysv_shmdt.c,v 1.2 2023-07-08 13:30:03 clib4devs Exp $
*/

#ifndef _SHM_HEADERS_H
#include "shm_headers.h"
#endif /* _SHM_HEADERS_H */

static void
shm_destroy(struct shmid_ds *si) {
    if (si) {
        if (si->shm_amp) {
            FreeVec(si->shm_amp);
        }
        FreeVec(si);
    }
}

static int
addrcmp(struct shmid_ds *si, void *addr) {
    return (si->shm_amp == addr);
}

int
_shmdt(const void *shmaddr) {
    ENTER();
    int id;
    int ret = -1;
    struct shmid_ds *si;
    struct _clib4 *__clib4 = __CLIB4;

    SHOWPOINTER(shmaddr);

    struct Clib4Resource *res = (APTR) OpenResource(RESOURCE_NAME);
    IPCLock(&res->shmcx.keymap);
    si = GetIPCByP(&res->shmcx.keymap, (int (*)(void *, void *)) addrcmp, shmaddr, &id);

    /* This process' attachment at that address, from its tracking table. An
     * attachment made while the table was full is not in it: then the
     * segment's count is all there is to go by. */
    int slot = -1;
    if (si) {
        for (int s = 0; s < __SHM_TRACKING_MAX; s++) {
            if (__clib4->__shm_tracking[s].addr == shmaddr && __clib4->__shm_tracking[s].id == id) {
                slot = s;
                break;
            }
        }
    }

    if (si && si->shm_nattach > 0 && (slot >= 0 || __clib4->__shm_tracking_count >= __SHM_TRACKING_MAX)) {
        if (slot >= 0) {
            __clib4->__shm_tracking[slot].id = -1;
            __clib4->__shm_tracking[slot].addr = NULL;
            __clib4->__shm_tracking_count--;
        }

        si->shm_nattach--;
        si->shm_dtime = time(NULL);
        if (si->shm_nattach == 0 && (si->flags & SHMFLG_DeleteMe)) {
            res->shmcx.totshm -= si->shm_segsz;
            IPCRmId(&res->shmcx.keymap, id, (void (*)(struct IPCGeneric *)) shm_destroy);
        }
        ret = 0;
    } else {
        /* Not the start of a segment this process has attached */
        __set_errno(EINVAL);
    }
    /* Unlock */
    IPCUnlock(&res->shmcx.keymap);

    RETURN(ret);
    return ret;
}
