#ifndef _SYS_MSG_H
#define _SYS_MSG_H

#include <features.h>
#include <sys/cdefs.h>
#include <sys/shm.h>

__BEGIN_DECLS

/* ipcs ctl commands */
#define MSG_STAT 11
#define MSG_INFO 12

/* msgrcv options */
#define MSG_NOERROR 010000 /* no error if message is too big */
#define MSG_EXCEPT  020000  /* recv any msg except of specified type.*/
#define MSG_COPY    040000    /* copy (not remove) all queue messages */

extern int _msgctl(int msqid, int cmd, struct msqid_ds *buf);
extern int _msgget(key_t key, int msgflg);
extern ssize_t _msgrcv(int msqid, void *msgp, size_t msgsz, long msgtyp, int msgflg);
extern int _msgsnd(int msqid, const void *msgp, size_t msgsz, int msgflg);
extern int _msgsnap(int msqid, void *buf, size_t bufsz, long msgtyp);
extern int _msgids(int *buf, size_t nids, size_t  *pnids);

/* The same functions by their POSIX names (stubs on the same vectors) */
extern int msgctl(int msqid, int cmd, struct msqid_ds *buf);
extern int msgget(key_t key, int msgflg);
extern ssize_t msgrcv(int msqid, void *msgp, size_t msgsz, long msgtyp, int msgflg);
extern int msgsnd(int msqid, const void *msgp, size_t msgsz, int msgflg);
extern int msgsnap(int msqid, void *buf, size_t bufsz, long msgtyp);
extern int msgids(int *buf, size_t nids, size_t *pnids);

__END_DECLS

#endif // _SYS_MSG_H