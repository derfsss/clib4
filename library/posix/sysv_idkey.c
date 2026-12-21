/*
 * $Id: ipc_ftok.c,v 1.0 2021-01-26 12:19:14 clib4devs Exp $
 *
 * Common support functions.
 *
 */

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

#include "ipc_headers.h"
#include "clib4.h"
#include "uuid.h"
#include "map.h"

/* The program's own undo record for set id. The map lock is held only to look and to link:
 * never across an allocation, which may wait. A record is for one set: the id of a removed
 * set is given to the next one made, so the set's sequence number must match too (a record
 * left from the removed set has its size, and is skipped at exit). */
static struct UndoInfo *
FindUndo(struct Clib4Node *c2n, int id, uint32 seq) {
    struct UndoInfo *ui;

    for (ui = c2n != NULL ? c2n->undo : NULL; ui != NULL; ui = ui->Next)
        if (ui->Id == id && ui->Seq == seq)
            break;
    return ui;
}

struct UndoInfo *
GetUndo(struct Clib4Resource *res, int id, int create) {
    struct _clib4 *__clib4 = __CLIB4;
    struct UndoInfo *ui, *made;
    struct semid_ds *si;
    struct Clib4Node key;
    struct Clib4Node *c2n;
    memset(&key, 0, sizeof(struct Clib4Node));
    strncpy(key.uuid, __clib4->uuid, UUID4_LEN);

    si = GetIPCById(&res->semcx.keymap, id);
    if (si == NULL)
        return NULL;

    ObtainSemaphore(&res->mapLock);
    ui = FindUndo((struct Clib4Node *) hashmap_get(res->children, &key), id, si->sem_perm.seq);
    ReleaseSemaphore(&res->mapLock);
    if (ui != NULL || !create)
        return ui;
    /* The record hangs off the program's node in the shared children map and is freed
     * with FreeVec() when the program ends or the library is expunged, so it comes from
     * system memory rather than the program's own allocator. */
    made = AllocVecTags(sizeof(struct UndoInfo) + sizeof(int32) * si->sem_nsems,
                        AVT_Type, MEMF_SHARED,
                        AVT_ClearWithValue, 0,
                        TAG_DONE);
    if (made == NULL)
        return NULL;
    made->Id = id;
    made->Seq = si->sem_perm.seq;
    made->NSems = si->sem_nsems;

    ObtainSemaphore(&res->mapLock);
    c2n = (struct Clib4Node *) hashmap_get(res->children, &key);
    ui = FindUndo(c2n, id, made->Seq);
    if (ui == NULL && c2n != NULL) {
        made->Next = c2n->undo;
        c2n->undo = made;
        hashmap_set(res->children, c2n);
        ui = made;
        made = NULL;
    }
    ReleaseSemaphore(&res->mapLock);

    if (made != NULL)
        FreeVec(made);
    return ui;
}

/* SEM_UNDO at exit (POSIX semop(): "the value shall be adjusted ... when
 * the process terminates"): each semaphore of a set the program changed
 * with SEM_UNDO gets back what its operations took. A set removed since, or
 * whose id now names a newer set, is left alone. A value that would go
 * below zero stops at zero; POSIX leaves that case to the implementation,
 * and this is what Linux does. Called at the program's exit with the
 * records already taken off its node, and without the children map's lock:
 * semop() takes a set's lock before that one. */
void
ApplyUndo(struct Clib4Resource *res, struct UndoInfo *list, uint32 pid) {
    struct UndoInfo *ui;

    for (ui = list; ui != NULL; ui = ui->Next) {
        struct semid_ds *si;
        struct sem *sa;
        BOOL any = FALSE;
        int n;

        for (n = 0; n < ui->NSems; n++)
            if (ui->Adj[n] != 0)
                any = TRUE;
        if (!any)
            continue;

        IPCLock(&res->semcx.keymap);
        si = GetIPCById(&res->semcx.keymap, ui->Id);
        if (si != NULL && (si->sem_perm.seq != ui->Seq || si->sem_nsems != ui->NSems))
            si = NULL;
        if (si != NULL)
            ObtainSemaphore(si->Lock);
        IPCUnlock(&res->semcx.keymap);
        if (si == NULL)
            continue;

        sa = si->sem_base;
        for (n = 0; n < ui->NSems; n++) {
            int32 value;

            if (ui->Adj[n] == 0)
                continue;
            value = sa[n].semval + ui->Adj[n];
            if (value < 0)
                value = 0;
            sa[n].semval = value;
            sa[n].sempid = pid;
            if (value == 0)
                WakeList(sa[n].zList);
            else if (ui->Adj[n] > 0)
                WakeList(sa[n].nList);
        }

        ReleaseSemaphore(si->Lock);
    }
}

/* semctl() SETVAL (semnum) or SETALL (semnum < 0) sets the values outright:
 * POSIX clears the semaphores' adjustment values in every process. */
void
ClearUndo(struct Clib4Resource *res, int id, uint32 seq, int semnum) {
    size_t iter = 0;
    void *item;

    ObtainSemaphore(&res->mapLock);
    while (hashmap_iter(res->children, &iter, &item)) {
        const struct Clib4Node *node = item;
        struct UndoInfo *ui;

        for (ui = node->undo; ui != NULL; ui = ui->Next) {
            if (ui->Id != id || ui->Seq != seq)
                continue;
            if (semnum < 0)
                memset(ui->Adj, 0, sizeof(int) * ui->NSems);
            else if (semnum < ui->NSems)
                ui->Adj[semnum] = 0;
        }
    }
    ReleaseSemaphore(&res->mapLock);
}

void
IPCMapInit(struct IPCIdKeyMap *m) {
    if (!m->Lock) {
        m->nobj = 0;
        m->vlen = 0;
        m->idx = 0;
        m->nused = 0;
        m->objv = 0;
        m->Lock = AllocSysObjectTags(ASOT_SEMAPHORE, TAG_DONE); /* AllocSysObject() also calls InitSemaphore() */
    }
}

void
IPCMapUninit(struct IPCIdKeyMap *m) {
    if (m->Lock) {
        if (m->objv) {
            FreeVec(m->objv);
            m->objv = 0;
        }
        FreeSysObject(ASOT_SEMAPHORE, m->Lock);
        m->Lock = 0;
    }
}

/* An id is its object's slot plus the object's sequence number times
 * IPC_ID_SLOTS, as on Linux. A removed object's slot is given to the next
 * object made, and the sequence number keeps the old id from reaching it. */
#define IPC_ID_SLOTS 32768
#define IPC_ID_SEQS 65536

static int
ipc_id(struct IPCIdKeyMap *m, int slot) {
    return slot + (int) (m->objv[slot]->perm.seq % IPC_ID_SEQS) * IPC_ID_SLOTS;
}

/* The slot of the object with this id, or -1 if there is none */
static int
ipc_slot(struct IPCIdKeyMap *m, int id) {
    int slot;

    if (id < 0)
        return -1;
    slot = id % IPC_ID_SLOTS;
    if (slot >= m->nobj || m->objv[slot] == NULL)
        return -1;
    if ((int) (m->objv[slot]->perm.seq % IPC_ID_SEQS) != id / IPC_ID_SLOTS)
        return -1;
    return slot;
}

/* Returns -ERROR on failure. */
int
GetIPCKeyId(struct IPCIdKeyMap *m, key_t key, int flags, void *(*Construct)(int, int)) {
    int id = -1, newidx;
    int i;
    struct IPCGeneric *o;

    newidx = m->nobj;

    if (key != IPC_PRIVATE) {
        for (i = 0; i < m->nobj; i++) {
            if (m->objv[i] != NULL && m->objv[i]->perm.key == key) {
                id = ipc_id(m, i); /* Object already exists. */
                break;
            } else if (m->objv[i] == NULL && newidx == m->nobj) {
                newidx = i; /* First free slot. */
            }
        }
    } else {
        flags |= IPC_CREAT;
    }

    if (flags & IPC_CREAT) { /* Will attempt to create resource */
        if (id >= 0 && (flags & IPC_EXCL)) { /* Exclusive resource requested, but it already exists. */
            id = -EEXIST;
        } else if (id == -1) { /* Create a new resource */
            /* Room for it first: an object made and then not stored would be lost */
            if (newidx >= IPC_ID_SLOTS)
                return -ENOSPC;
            if (newidx == m->nobj && m->nobj == m->vlen) { /* Add more free slots if needed. */
                struct IPCGeneric **tmp;
                /* Use system memory — the objv vector lives in the
                 * global Clib4Resource and must survive process exit. */
                tmp = AllocVecTags(sizeof(struct IPCGeneric *) * (m->vlen + VEXTEND),
                                   AVT_Type, MEMF_SHARED,
                                   AVT_ClearWithValue, 0,
                                   TAG_DONE);
                if (tmp == NULL)
                    return -ENOMEM;
                if (m->objv) {
                    memcpy(tmp, m->objv, sizeof(struct IPCGeneric *) * m->vlen);
                    FreeVec(m->objv);
                }
                m->objv = tmp;
                m->vlen += VEXTEND;
            }
            o = (struct IPCGeneric *) Construct(key, flags);
            if (o == NULL)
                return -ENOMEM;
            o->perm.seq = m->idx++;
            m->objv[newidx] = o;
            if (newidx == m->nobj) {
                m->nobj++;
            }
            id = ipc_id(m, newidx);
            m->nused++;
        } /* Else already ok. */
    } else if (id == -1) {
        id = -ENOENT;
    }

    return (id);
}

void *
GetIPCById(struct IPCIdKeyMap *m, int id) {
    int slot = ipc_slot(m, id);

    return (slot >= 0) ? m->objv[slot] : NULL;
}

void *
GetIPCByP(struct IPCIdKeyMap *m, int (*eq)(void *, void *), void *v, int *id) {
    int i;
    for (i = 0; i < m->nobj; i++) {
        if (m->objv[i]) {
            if (eq(m->objv[i], v)) {
                if (id) {
                    *id = ipc_id(m, i);
                }
                return (m->objv[i]);
            }
        }
    }
    return (0);
}

void
IPCLock(struct IPCIdKeyMap *m) {
    ObtainSemaphore(m->Lock);
}

void
IPCUnlock(struct IPCIdKeyMap *m) {
    ReleaseSemaphore(m->Lock);
}

void
IPCRmId(struct IPCIdKeyMap *m, int id, void (*Destroy)(struct IPCGeneric *)) {
    int slot = ipc_slot(m, id);

    if (slot >= 0) {
        if (Destroy) {
            Destroy(m->objv[slot]);
        }
        m->objv[slot] = 0;
        m->nused--;
    }
}

int
IPCids(struct IPCIdKeyMap *m, int32 *idbuf, uint32 idblen, uint32 *idcnt) {
    int i, n;

    if (idcnt) {
        *idcnt = m->nused;
    }
    if (idblen >= m->nused) {
        for (i = n = 0; i < m->nobj; i++) {
            if (m->objv[i]) {
                idbuf[n++] = ipc_id(m, i);
            }
        }
    }

    return (0);
}

/*
 * How many ticks a waiter that reads as crashed gets before it counts as dead. A task
 * being looked at by whoever may close it reads the same for a moment and then goes on,
 * and it would stay suspended for ever if it were passed over.
 */
#define WAKE_CRASHED_TICKS 5

/* Support for waiting on an empty/full queue. {{{*/
void
WakeList(struct MinList *ml) {
    struct WProc *wp;
    int32 pri;

    wp = (struct WProc *) RemHead((struct List *) ml);
    if (wp) {
        while (wp) {
            int crashed = 0;

            /* A waiter that will never suspend is not waited for, or this would spin with the lock held. */
            while (wp->T->tc_State != TS_SUSPENDED && wp->T->tc_State != TS_REMOVED && crashed <= WAKE_CRASHED_TICKS) {
                if (wp->T->tc_State == TS_CRASHED) {
                    crashed++;
                    Delay(1);
                    continue;
                }
                Reschedule();
            }
            if (wp->T->tc_State == TS_SUSPENDED)
                RestartTask(wp->T, 0);
            /* Do not free nodes here. They are freed by the tasks which allocated then. */
            wp = (struct WProc *) RemHead((struct List *) ml);
        }
    }
}

struct WProc *
RequestWakeup(struct MinList *ml) {
    struct WProc *wp;
    wp = AllocSysObjectTags(ASOT_NODE,
                            ASONODE_Size, sizeof(struct WProc),
                            ASONODE_Min, TRUE,
                            TAG_DONE);
    wp->T = FindTask(0);
    AddTail((struct List *) ml, (struct Node *) wp);
    return (wp);
}

void
CancelWakeup(struct MinList *ml) {
    struct WProc *wp;
    wp = (struct WProc *) RemTail((struct List *) ml);
    if (wp) {
        FreeSysObject(ASOT_NODE, wp);
    }
}

void
WaitList(struct WProc *wp) {
    /* Suspend self. */
    SuspendTask(wp->T, 0);
    /* Try to follow exec autodoc and free resources in the same thread that allocated them when possible. */
    FreeSysObject(ASOT_NODE, wp);
}

