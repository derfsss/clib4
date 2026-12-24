/*
 * $Id: time_utimes.c,v 1.0 2022-02-24 18:08:57 clib4devs Exp $
*/

#ifndef _TIME_HEADERS_H
#include "time_headers.h"
#endif /* _TIME_HEADERS_H */

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

#include <sys/time.h>

#ifndef _STAT_HEADERS_H
#include "stat_headers.h"
#endif /* _STAT_HEADERS_H */

int
utimes(const char *name, const struct timeval *tvp) {
    struct name_translation_info path_name_nti;
    struct DateStamp ds;
    struct _clib4 *__clib4 = __CLIB4;

    ENTER();

    __check_abort_f(__clib4);
    __follow_current_dir(__clib4);

    if (!tvp) {
        DateStamp(&ds);
    } else {
        if (tvp[1].tv_usec < 0 || tvp[1].tv_usec >= 1000000) {
            __set_errno_r(__clib4, EINVAL);
            return -1;
        }
        /* As utime() does, a time before the AmigaOS epoch (1978) included:
           it reads back as the same time */
        __convert_time_to_datestamp(tvp[1].tv_sec, &ds);
        ds.ds_Tick += tvp[1].tv_usec / (1000000 / TICKS_PER_SECOND);

        while (ds.ds_Tick >= 60 * TICKS_PER_SECOND) {
            ds.ds_Tick -= 60 * TICKS_PER_SECOND;
            ds.ds_Minute++;
        }
        if (ds.ds_Minute >= 24 * 60) {
            ds.ds_Minute -= 24 * 60;
            ds.ds_Days++;
        }
    }

    if (__clib4->__unix_path_semantics) {
        if (__translate_unix_to_amiga_path_name(&name, &path_name_nti) != 0) {
            __set_errno_r(__clib4, EFAULT);
            return -1;
        }

        if (path_name_nti.is_root) {
            __set_errno_r(__clib4, EPERM);
            return -1;
        }
    }

    if (!SetDate((STRPTR) name, &ds)) {
        LONG error = IoErr();
        struct stat fifo_st;

        /* A FIFO that mkfifo() made keeps no dates: they read as now */
        switch (__fifo_metadata(__clib4, name, &fifo_st)) {
            case 1:
                if (tvp == NULL)
                    return 0;
                __set_errno_r(__clib4, EPERM);
                return -1;
            case 2:
                return -1;
        }

        __set_errno_r(__clib4, __translate_io_error_to_errno(error));
        return -1;
    }

    return 0;
}