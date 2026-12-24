/*
 * $Id: stat_chmod.c,v 1.8 2006-01-08 12:04:24 clib4devs Exp $
*/

#ifndef _STAT_HEADERS_H
#include "stat_headers.h"
#endif /* _STAT_HEADERS_H */

/* SetProtection() on the object 'name' leads to, through a soft link,
   by the object's full name. TRUE if that worked. */
static BOOL
follow_link(struct _clib4 *__clib4, const char *name, LONG protection) {
    BOOL done = FALSE;
    char *target;
    BPTR lock;

    lock = Lock((STRPTR) name, SHARED_LOCK);
    if (lock == BZERO)
        return FALSE;

    target = __malloc_r(__clib4, PATH_MAX + 1);
    if (target != NULL) {
        if (NameFromLock(lock, target, PATH_MAX + 1)) {
            UnLock(lock);
            lock = BZERO;
            done = (SetProtection(target, protection) != DOSFALSE);
        }
        __free_r(__clib4, target);
    }

    if (lock != BZERO)
        UnLock(lock);

    return done;
}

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
    __follow_current_dir(__clib4);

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

        /* Some file systems (RAM: is one) do not follow a soft link for
           SetProtection(), as chmod() must. Lock() does: set the
           protection of the object the name leads to, by its full name.
           A dangling link cannot be locked and keeps the first error. */
        if ((error == ERROR_OBJECT_NOT_FOUND || error == ERROR_IS_SOFT_LINK) &&
            follow_link(__clib4, path_name, (LONG) protection)) {
            result = OK;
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
