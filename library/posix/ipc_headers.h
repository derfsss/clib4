
#ifndef __IPC_PRIVATE_H__
#define __IPC_PRIVATE_H__

#include <utility/tagitem.h>
#include <proto/exec.h>
#include <dos/dosextens.h>

#include <sys/ipc.h>
#include <sys/shm.h>

/* Internal flag set on shmid_ds::flags when IPC_RMID is requested
 * but the segment still has attachments.  Deferred deletion happens
 * on the last shmdt(). */
#define SHMFLG_DeleteMe (1L << 0)

#define    DEF_SHMMAX    8388608    /* 8 MB */
#define    DEF_QSIZEMAX    4194304    /* 4 MB */
/* How many slots to add to the object list when full. */
#define VEXTEND 32

#define	DEFAULT_QSIZE	4096	/* Just a guess. Perhaps 2k would be better? 8k? 16k? */

struct Msg {
    struct Msg *Next;
    uint32 Size;
    int32 Type;
    uint8	Data[];
};

struct sem {
    int32 semval;
    uint32 sempid;
    uint16 semncnt;
    uint16 semzcnt;
    APTR zList, nList;    /* Lists of waiting processes. */
};

struct UndoInfo {
    /* Used for semaphore operation which specify the SEM_UNDO flag. Operations are undone when the interface is dropped. */
    struct UndoInfo *Next;
    int Id;         /* Semaphore id */
    uint32 Seq;     /* The set's sem_perm.seq: tells it from a later set with the same id */
    int NSems;      /* Entries in Adj[] */
    int Adj[];      /* Array of adjustment values. */
};

struct IFPrivate {
    struct UndoInfo *Undo;
    int32 ErrNo;
    int32 UID, GID;
};

struct IPCGeneric {
    /* Common header for all ipc structures. */
    struct ipc_perm perm;
};

struct IPCIdKeyMap {
    /* Highest valid index + 1, vector length, total created objects, total used slots */
    int nobj, vlen, idx;
    unsigned int nused;
    struct IPCGeneric **objv;
    struct SignalSemaphore *Lock;
};

struct TimeoutCx {
    int semid;
    struct IPCIdKeyMap *km;
    struct Task *T;
    struct timespec to;
    volatile int Status;
};

/* Wait-queue support: a task waiting on a semaphore or message queue. The
 * node and its signal belong to the waiter; WakeList() takes the node off
 * its list and signals the task. */
struct WProc {
    struct MinNode head;
    struct Task *T;
    int8 SigBit;  /* the waiter's wake signal */
    BOOL Queued;  /* on its list (under ipcWaitLock) */
};

/* Why WaitList() returned: woken (IPC_WAIT_WOKEN), or a signal that may
 * interrupt the call, delivered with IPCWaitInterrupted() */
#define IPC_WAIT_WOKEN  0
#define IPC_WAIT_BREAK  1 /* ^C, or the exit ending this thread */
#define IPC_WAIT_ALARM  2 /* SIGALRM: its handler has run on the timer task */
#define IPC_WAIT_KILL   3 /* a signal kill() left pending */
#define IPC_WAIT_THREAD 4 /* a wake from raise() or pthread_kill() */
#define IPC_WAIT_CANCEL 5 /* pthread_cancel() */

struct Clib4Resource;

extern struct UndoInfo *GetUndo(struct Clib4Resource *res, int id, int create);
extern void ApplyUndo(struct Clib4Resource *res, struct UndoInfo *list, uint32 pid);
extern void ClearUndo(struct Clib4Resource *res, int id, uint32 seq, int semnum);
struct timespec;
struct sembuf;
extern int __semop_timed(int semid, const struct sembuf *ops, int nops, const struct timespec *timeout);
extern void WakeList(struct MinList *ml);
extern struct WProc *RequestWakeup(struct MinList *ml);
extern int WaitList(struct WProc *wp);
extern int IPCPollInterrupt(void);
extern BOOL IPCWaitInterrupted(int why);
extern int GetIPCKeyId(struct IPCIdKeyMap *m, key_t key, int flags, void *(*Construct)(int, int));
extern void IPCMapUninit(struct IPCIdKeyMap *m);
extern void IPCMapInit(struct IPCIdKeyMap *m);
extern void *GetIPCById(struct IPCIdKeyMap *m, int id);
extern void IPCLock(struct IPCIdKeyMap *m);
extern void IPCUnlock(struct IPCIdKeyMap *m);
extern void *GetIPCByP(struct IPCIdKeyMap *m, int (*eq)(void *, void *), void *v, int *id);
extern void IPCRmId(struct IPCIdKeyMap *m, int id, void (*Destroy)(struct IPCGeneric *));
extern int IPCids(struct IPCIdKeyMap *m, int32 *idbuf, uint32 idblen, uint32 *idcnt);

#define    IFPRIVATE(IF)    (void *) ( ((int32)IF) - IF->Data.NegativeSize )
#define    IPCERRNO    (((struct IFPrivate *)IFPRIVATE(Self))->ErrNo)
#define    SELFPID    (((struct Process *)(FindTask(0)))->pr_ProcessID)

/* IPC_SET: the owner and the permission bits of an object come from FROM. */
static inline void
IPCSetPerm(struct ipc_perm *to, const struct ipc_perm *from) {
    to->uid = from->uid;
    to->gid = from->gid;
    to->mode = (to->mode & ~0777) | (from->mode & 0777);
}

#endif

