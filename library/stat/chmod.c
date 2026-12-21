/*
 * $Id: stat_chmod.c,v 1.8 2006-01-08 12:04:24 clib4devs Exp $
*/

#ifndef _STAT_HEADERS_H
#include "stat_headers.h"
#endif /* _STAT_HEADERS_H */

int
chmod(const char *path_name, mode_t mode) {
    struct name_translation_info path_name_nti;
    ULONG protection;
    LONG status;
    int result = ERROR;
    struct _clib4 *__clib4 = __CLIB4;

    ENTER();

    SHOWSTRING(path_name);
    SHOWVALUE(mode);

    assert(path_name != NULL);

    __check_abort_f(__clib4);

    if (path_name == NULL) {
        SHOWMSG("invalid path parameter");

        __set_errno_r(__clib4, EFAULT);
        goto out;
    }

    if (__clib4->__unix_path_semantics) {
        if (path_name[0] == '\0') {
            SHOWMSG("no name given");

            __set_errno_r(__clib4, ENOENT);
            goto out;
        }

        if (__translate_unix_to_amiga_path_name(&path_name, &path_name_nti) != 0)
            goto out;

        if (path_name_nti.is_root) {
            __set_errno_r(__clib4, EACCES);
            goto out;
        }
    }

    protection = __convert_mode_to_protection(mode);

    SHOWSTRING(path_name);
    SHOWVALUE(protection);

    status = SetProtection((STRPTR) path_name, (LONG) protection);

    if (status == DOSFALSE) {
        LONG error = IoErr();
        struct stat fifo_st;

        /* A FIFO that mkfifo() made keeps the mode it was made with */
        switch (__fifo_metadata(__clib4, path_name, &fifo_st)) {
            case 1:
                if ((mode & 07777) == (fifo_st.st_mode & 07777))
                    result = OK;
                else
                    __set_errno_r(__clib4, EPERM);
                goto out;
            case 2:
                goto out;
        }

        __set_errno_r(__clib4, __translate_io_error_to_errno(error));
        goto out;
    }

    result = OK;

out:

    RETURN(result);
    return (result);
}
