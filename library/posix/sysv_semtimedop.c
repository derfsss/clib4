/*
 * $Id: sysv_semtimedop.c,v 1.1 2023-07-08 17:26:15 clib4devs Exp $
*/

#ifndef _SHM_HEADERS_H
#include "shm_headers.h"
#endif /* _SHM_HEADERS_H */

int
_semtimedop(int semid, const struct sembuf *ops, int nops, struct timespec *to) {
    ENTER();
    int ret = -1;

    SHOWVALUE(semid);
    SHOWPOINTER(ops);
    SHOWVALUE(nops);
    SHOWPOINTER(to);

    /* No time limit: as semop() (Linux does the same) */
    if (to != NULL && (to->tv_sec < 0 || to->tv_nsec < 0 || to->tv_nsec >= 1000000000L)) {
        __set_errno(EINVAL);
        RETURN(ret);
        return ret;
    }

    ret = __semop_timed(semid, ops, nops, to);

    RETURN(ret);
    return ret;
}
