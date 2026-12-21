/*
 * $Id: ipc_ftok.c,v 1.1 2023-07-08 12:19:14 clib4devs Exp $
*/

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/stat.h>

/*
 * The key is the low 8 bits of id (POSIX: only those are significant) over
 * 24 bits that stand for the file: its volume (st_dev) and its object on it
 * (st_ino), folded together. Different files can still give the same key,
 * as with every ftok(), but the same file and id always give the same one.
 */
key_t ftok(const char *path, int id) {
    struct stat st;
    uint64_t ino;
    uint32_t dev, file;
    key_t key;

    ENTER();

    SHOWSTRING(path);
    SHOWVALUE(id);

    if (path == NULL) {
        __set_errno(EFAULT);
        RETURN(-1);
        return (key_t) -1;
    }

    /* stat() sets errno (ENOENT, EACCES, ...) */
    if (stat(path, &st) != 0) {
        RETURN(-1);
        return (key_t) -1;
    }

    ino = (uint64_t) st.st_ino;
    dev = (uint32_t) st.st_dev;
    file = (uint32_t) ino ^ (uint32_t) (ino >> 32);
    /* The device is a pointer: spread its bits before mixing them in */
    file ^= (dev ^ (dev >> 16)) * 0x9E3779B1U;
    file = (file ^ (file >> 24)) & 0xFFFFFF;

    key = (key_t) (((uint32_t) (id & 0xFF) << 24) | file);

    /* Never the value that asks shmget() and the others for a new object */
    if (key == IPC_PRIVATE)
        key = (key_t) ((uint32_t) key | 1);

    RETURN(key);
    return key;
}
