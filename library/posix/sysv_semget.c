/*
 * $Id: sysv_semget.c,v 1.1 2023-07-08 17:39:33 clib4devs Exp $
*/

#ifndef _SHM_HEADERS_H
#include "shm_headers.h"
#endif /* _SHM_HEADERS_H */

static void
sem_setup(struct sem *s) {
    /* A new semaphore starts at 0, as on Linux, the BSDs and System V
       (POSIX leaves the value open): ported code posts to a new set, or
       waits for zero on it, without a SETVAL first. */
    s->semval = 0;
    s->sempid = 0;
    s->semncnt = 0;
    s->semzcnt = 0;
    s->zList = AllocSysObjectTags(ASOT_LIST, ASOLIST_Min, TRUE, TAG_DONE);
    s->nList = AllocSysObjectTags(ASOT_LIST, ASOLIST_Min, TRUE, TAG_DONE);
}

static void sem_destroy(struct semid_ds *si) {
    struct sem *sa;
    int i;
    if (si) {
        /* Wake everyone who is waiting on this semaphore array so they can fail.
         * A set whose making failed part way may lack lists. */
        sa = si->sem_base;
        for (i = 0; sa != NULL && i < si->sem_nsems; i++) {
            if (sa[i].zList != NULL) {
                WakeList(sa[i].zList);
                FreeSysObject(ASOT_LIST, sa[i].zList);
            }
            if (sa[i].nList != NULL) {
                WakeList(sa[i].nList);
                FreeSysObject(ASOT_LIST, sa[i].nList);
            }
        }
        if (si->Lock != NULL)
            FreeSysObject(ASOT_SEMAPHORE, si->Lock);
        if (sa != NULL)
            FreeVec(sa);
        FreeVec(si);
    }
}

static struct semid_ds *sem_construct(int key, int flags) {
    struct semid_ds *si;
    si = AllocVecTags(sizeof(struct semid_ds),
                      AVT_Type, MEMF_SHARED,
                      AVT_ClearWithValue, 0,
                      TAG_DONE);
    if (si) {
        si->sem_base = 0;
        si->sem_perm.mode = flags & 0777;
        si->sem_perm.key = key;
        si->sem_nsems = 0;
        si->sem_binary = 0;
        si->sem_ctime = time(NULL);
        si->Lock = AllocSysObject(ASOT_SEMAPHORE, TAG_DONE);
        if (si->Lock == NULL) {
            FreeVec(si);
            si = NULL;
        }
    }
    return si;
}

int
_semget(key_t key, int nsems, int flags) {
    ENTER();
    int id = -1;
    int i;
    struct sem *sa;
    struct semid_ds *si;

    SHOWVALUE(key);
    SHOWVALUE(nsems);
    SHOWVALUE(flags);

    if (nsems < 0) {
        __set_errno(EINVAL);
        RETURN(-1);
        return -1;
    }

    struct Clib4Resource *res = (APTR) OpenResource(RESOURCE_NAME);

    IPCLock(&res->semcx.keymap);
    /* TODO: Implement system-wide limit on number of semaphores? */
    id = GetIPCKeyId(&res->semcx.keymap, key, flags, (void *(*)(int, int)) sem_construct);
    if (id >= 0) {
        si = GetIPCById(&res->semcx.keymap, id);
        if (si && !si->sem_base) {
            /* Made just now: it needs at least one semaphore */
            int error = EINVAL;

            if (nsems > 0) {
                error = ENOMEM;
                si->sem_base = AllocVecTags(sizeof(struct sem) * nsems,
                                             AVT_Type, MEMF_SHARED,
                                             AVT_ClearWithValue, 0,
                                             TAG_DONE);
            }
            if (si->sem_base) {
                sa = si->sem_base;
                si->sem_nsems = nsems;
                error = 0;
                for (i = 0; i < nsems; i++) {
                    sem_setup(&sa[i]);
                    if (sa[i].zList == NULL || sa[i].nList == NULL)
                        error = ENOMEM;
                }
            }
            if (error != 0) {
                IPCRmId(&res->semcx.keymap, id, (void (*)(struct IPCGeneric *)) sem_destroy);
                __set_errno(error);
                id = -1;
            }
        } else if (si && nsems > si->sem_nsems) {
            /* An existing set with fewer semaphores than asked for */
            __set_errno(EINVAL);
            id = -1;
        }
    } else {
        __set_errno(-id);
        id = -1;
    }

    IPCUnlock(&res->semcx.keymap);

    RETURN(id);
    return id;
}
