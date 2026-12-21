/*
 * $Id: posix_semctl.c,v 1.0 2026-12-21 12:00:00 clib4devs Exp $
*/

#include <stdarg.h>
#include <sys/sem.h>

/*
 * POSIX semctl(int semid, int semnum, int cmd, ...): the fourth argument, a
 * union semun, is passed only for the commands that use it. The library's
 * _semctl() always takes one. Linked into each program.
 */
int
semctl(int semid, int semnum, int cmd, ...) {
    union semun arg;
    va_list ap;

    arg.buf = NULL;
    switch (cmd) {
        case SETVAL:
        case GETALL:
        case SETALL:
        case IPC_STAT:
        case IPC_SET:
            va_start(ap, cmd);
            arg = va_arg(ap, union semun);
            va_end(ap);
            break;
        default:
            break;
    }

    return _semctl(semid, semnum, cmd, arg);
}
