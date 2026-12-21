/*
 * $Id: sem.h,v 1.00 2021-02-02 17:03:49 clib4devs Exp $
*/

#ifndef _SYS_SEM_H
#define _SYS_SEM_H

#include <features.h>
/* Get common definition of System V style IPC.  */
#include <sys/ipc.h>
/* struct semid_ds, union semun and the semctl() commands */
#include <sys/shm.h>
#include <time.h>

/* The following System V style IPC functions implement a semaphore
   handling.  The definition is found in XPG2.  */

/* Structure used for argument to `semop' to describe operations.  */
struct sembuf
{
    unsigned short int sem_num; /* semaphore number */
    short int sem_op;           /* semaphore operation */
    short int sem_flg;          /* operation flag */
};

__BEGIN_DECLS

/* Semaphore control operation.  */
extern int _semctl(int semid, int semnum, int cmd, union semun aun);
/* Get semaphore.  */
extern int _semget(key_t key, int nsems, int flags);
/* Operate on semaphore.  */
extern int _semop(int semid, const struct sembuf *ops, int nops);
extern long int _semids(long int *buf, uint32_t nids, long unsigned int *idcnt);
#ifdef __USE_GNU
/* Operate on semaphore with timeout.  */
extern int _semtimedop(int semid, const struct sembuf *ops, int nops, struct timespec *to);
#endif

/* The same functions by their POSIX names. semctl() takes its fourth
 * argument, a union semun, only for the commands that use it. */
extern int semctl(int semid, int semnum, int cmd, ...);
extern int semget(key_t key, int nsems, int flags);
extern int semop(int semid, struct sembuf *ops, size_t nops);
extern long int semids(long int *buf, uint32_t nids, long unsigned int *idcnt);
#ifdef __USE_GNU
extern int semtimedop(int semid, struct sembuf *ops, size_t nops, const struct timespec *to);
#endif

__END_DECLS

#endif /* sys/sem.h */