/*
 * $Id: stat_mode_to_protection.c,v 1.0 2026-12-20 12:00:00 clib4devs Exp $
*/

#ifndef _STAT_HEADERS_H
#include "stat_headers.h"
#endif /* _STAT_HEADERS_H */

/* The AmigaDOS protection bits for the permission bits of a POSIX mode, as
 * chmod(), mkdir() and open() set them. The owner's bits are active low in
 * AmigaDOS (EXDF_NO_*); write permission also allows deletion. */
ULONG
__convert_mode_to_protection(mode_t mode) {
    ULONG protection = 0;

    if (FLAG_IS_SET(mode, S_IRUSR))
        SET_FLAG(protection, EXDF_NO_READ);

    if (FLAG_IS_SET(mode, S_IWUSR)) {
        SET_FLAG(protection, EXDF_NO_WRITE);
        SET_FLAG(protection, EXDF_NO_DELETE);
    }

    if (FLAG_IS_SET(mode, S_IXUSR))
        SET_FLAG(protection, EXDF_NO_EXECUTE);

    if (FLAG_IS_SET(mode, S_IRGRP))
        SET_FLAG(protection, EXDF_GRP_READ);

    if (FLAG_IS_SET(mode, S_IWGRP)) {
        SET_FLAG(protection, EXDF_GRP_WRITE);
        SET_FLAG(protection, EXDF_GRP_DELETE);
    }

    if (FLAG_IS_SET(mode, S_IXGRP))
        SET_FLAG(protection, EXDF_GRP_EXECUTE);

    if (FLAG_IS_SET(mode, S_IROTH))
        SET_FLAG(protection, EXDF_OTR_READ);

    if (FLAG_IS_SET(mode, S_IWOTH)) {
        SET_FLAG(protection, EXDF_OTR_WRITE);
        SET_FLAG(protection, EXDF_OTR_DELETE);
    }

    if (FLAG_IS_SET(mode, S_IXOTH))
        SET_FLAG(protection, EXDF_OTR_EXECUTE);

    /* The owner's bits were collected as "allowed": invert them. */
    return protection ^ (EXDF_NO_READ | EXDF_NO_WRITE | EXDF_NO_EXECUTE | EXDF_NO_DELETE);
}
