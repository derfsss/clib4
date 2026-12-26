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
 * Waiting on an empty or full queue, or on a semaphore.
 *
 * The waiter puts a node on the object's list (RequestWakeup(), with the
 * object's lock held), lets the lock go and waits for its own signal
 * (WaitList()). A waker, holding the object's lock, takes every node off
 * the list and signals its task (WakeList()); the waiter then looks again.
 * A signal sent before the waiter waits is not lost, so the waker never
 * waits for the waiter.
 *
 * A signal that can interrupt the call (^C, SIGALRM, kill(), raise() or
 * pthread_kill()) also ends the wait. The waiter takes its node off the list
 * first, so no handler runs and no thread ends while it is on one, and the
 * call then fails with EINTR if a handler ran (IPCWaitInterrupted()).
 *
 * The lists are guarded by ipcWaitLock, so a waiter can leave its list
 * without the object's lock (the object may be gone). An object is freed
 * only after WakeList() has emptied its lists.
 */

static struct SignalSemaphore *
ipc_wait_lock(void) {
    struct Clib4Resource *res = (APTR) OpenResource(RESOURCE_NAME);

    return &res->ipcWaitLock;
}

void
WakeList(struct MinList *ml) {
    struct SignalSemaphore *lock = ipc_wait_lock();
    struct WProc *wp;

    ObtainSemaphore(lock);
    while ((wp = (struct WProc *) RemHead((struct List *) ml)) != NULL) {
        wp->Queued = FALSE;
        Signal(wp->T, 1UL << wp->SigBit);
    }
    ReleaseSemaphore(lock);
}

/* NULL if no signal or memory was left for the wait */
struct WProc *
RequestWakeup(struct MinList *ml) {
    struct SignalSemaphore *lock = ipc_wait_lock();
    struct WProc *wp;
    int8 sig;

    sig = AllocSignal(-1);
    if (sig == -1)
        return NULL;
    wp = AllocSysObjectTags(ASOT_NODE,
                            ASONODE_Size, sizeof(struct WProc),
                            ASONODE_Min, TRUE,
                            TAG_DONE);
    if (wp == NULL) {
        FreeSignal(sig);
        return NULL;
    }
    wp->T = FindTask(NULL);
    wp->SigBit = sig;
    wp->Queued = TRUE;
    ObtainSemaphore(lock);
    AddTail((struct List *) ml, (struct Node *) wp);
    ReleaseSemaphore(lock);
    return wp;
}

/* The signals that can interrupt a wait of the calling task */
static uint32
ipc_interrupt_mask(struct _clib4 *__clib4) {
    return SIGBREAKF_CTRL_C | __clib4->_interrupting_alarm_signal | __kill_wake_mask(__clib4) | __SIGNAL_WAKE;
}

/* What interrupts the wait, given the signals received: IPC_WAIT_WOKEN for
 * nothing. A signal kill() left that is not blocked counts; it is raised
 * only later, once off the list, as its default action may end the program. */
static int
ipc_interrupt(struct _clib4 *__clib4, uint32 signals) {
    if (__clib4->__kill_pending != 0 && (struct Task *) __clib4->self == FindTask(NULL) &&
        (__clib4->__kill_pending & ~(uint32) (__clib4->__signals_blocked | __clib4->local_signals_blocked)) != 0)
        return IPC_WAIT_KILL;
    if (signals & SIGBREAKF_CTRL_C)
        return IPC_WAIT_BREAK;
    if (signals & __clib4->_interrupting_alarm_signal) {
        switch (__alarm_wake(__clib4)) {
            case __ALARM_WAKE_ALARM:
                return IPC_WAIT_ALARM;
            case __ALARM_WAKE_CANCEL:
                return IPC_WAIT_CANCEL;
            default:
                break;
        }
    }
    if (signals & __SIGNAL_WAKE)
        return IPC_WAIT_THREAD;
    return IPC_WAIT_WOKEN;
}

/* Waits for the wake of wp, or a signal that can interrupt the call. The
 * node is off its list and freed on return. */
int
WaitList(struct WProc *wp) {
    struct _clib4 *__clib4 = __CLIB4;
    uint32 wake = 1UL << wp->SigBit;
    uint32 mask = wake | ipc_interrupt_mask(__clib4);
    uint32 signals;
    int why;

    for (;;) {
        why = ipc_interrupt(__clib4, 0);
        if (why != IPC_WAIT_WOKEN)
            break;
        __thread_wait_f(__clib4, THREAD_WAITS);
        signals = Wait(mask);
        if (__thread_wait_f(__clib4, THREAD_WAITED)) {
            /* The exit ends this thread, in IPCWaitInterrupted() */
            why = IPC_WAIT_BREAK;
            break;
        }
        /* An interruption first: a wake that came with it is not lost to
         * anyone (WakeList() wakes all), and the call looks again unless a
         * handler ran. */
        why = ipc_interrupt(__clib4, signals);
        if (why != IPC_WAIT_WOKEN || (signals & wake))
            break;
        /* kill_wake alone: looked at above */
    }

    if (why != IPC_WAIT_WOKEN) {
        struct SignalSemaphore *lock = ipc_wait_lock();

        ObtainSemaphore(lock);
        if (wp->Queued) {
            Remove((struct Node *) wp);
            wp->Queued = FALSE;
        }
        ReleaseSemaphore(lock);
    }
    /* Off the list: no wake can come any more. Drop one that came while leaving. */
    SetSignal(0, wake);
    FreeSignal(wp->SigBit);
    FreeSysObject(ASOT_NODE, wp);
    return why;
}

/* For a wait that looks again every tick (semtimedop()): what interrupts it
 * now, without waiting. The signals looked at are taken, as Wait() would. */
int
IPCPollInterrupt(void) {
    struct _clib4 *__clib4 = __CLIB4;
    uint32 mask = ipc_interrupt_mask(__clib4);

    return ipc_interrupt(__clib4, SetSignal(0, mask) & mask);
}

/* After WaitList() or IPCPollInterrupt() returned why, with no IPC lock held
 * and the call's own records put right: delivers the signal. TRUE (errno
 * EINTR) if the call is to fail with EINTR, which it does when a handler
 * ran, for ^C and for SIGALRM. FALSE if it is to look again (the signal was
 * ignored, blocked or had no effect). semop() and msgsnd()/msgrcv() are never
 * restarted after a handler, SA_RESTART or not. */
BOOL
IPCWaitInterrupted(int why) {
    struct _clib4 *__clib4 = __CLIB4;
    BOOL interrupted = FALSE;

    switch (why) {
        case IPC_WAIT_KILL:
            interrupted = __kill_deliver(__clib4, 0, TRUE);
            break;
        case IPC_WAIT_ALARM:
            /* Its handler has run; a kill() that came with it is raised too */
            __kill_deliver(__clib4, 0, TRUE);
            interrupted = TRUE;
            break;
        case IPC_WAIT_CANCEL:
            /* msgsnd() and msgrcv() are cancellation points and end the
             * thread before they get here. semop() is not one: it fails with
             * EINTR, so that the program gets to one. */
            interrupted = TRUE;
            break;
        case IPC_WAIT_THREAD:
            interrupted = __deliver_thread_signals(__clib4) || __take_signal_wake_f(__clib4);
            break;
        case IPC_WAIT_BREAK:
            /* The exit ends the threads that wait with ^C: one ends here */
            __thread_waited_f(__clib4);
            /* Left set for the break check, which raises SIGINT (or ends the
             * program for an exit on another thread) */
            SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);
            __check_abort_f(__clib4);
            interrupted = TRUE;
            break;
        default:
            break;
    }
    if (interrupted)
        __set_errno_r(__clib4, EINTR);
    return interrupted;
}

