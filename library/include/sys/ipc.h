#ifndef _IPC_H
#define _IPC_H

#include <sys/types.h>
#include <stdint.h>
#include <features.h>

__BEGIN_DECLS

typedef uint32_t key_t;

/* Mode bits for the get functions */
#define IPC_CREAT   001000
#define IPC_EXCL    002000
#define IPC_NOWAIT  004000
#define IPC_NOERROR 010000

/* Keys */
#define IPC_PRIVATE ((key_t)0x80000000L)

/* Control commands */
#define IPC_RMID 1
#define IPC_SET 2
#define IPC_STAT 3

struct ipc_perm
{
    uint16_t uid;  /* Owner's UID.  Matches UID/GID types in dos/dos.h */
    uint16_t gid;  /* Owner's GID */
    uint16_t cuid; /* Creator's UID */
    uint16_t cgid; /* Creator's GID */
    uint32_t mode; /* Protection flags. */
    uint32_t seq;  /* Sequence no. */
    key_t key;     /* IPC key */
};

extern key_t ftok(const char *path, int id);

__END_DECLS

#endif