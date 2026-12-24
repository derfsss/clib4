/*
 * $Id: stat_mkfifo.c,v 1.0 2026-12-20 12:00:00 clib4devs Exp $
*/

#ifndef _STAT_HEADERS_H
#include "stat_headers.h"
#endif /* _STAT_HEADERS_H */

#include <time.h>

/*
 * POSIX mkfifo(): make a FIFO special file.
 *
 * AmigaOS file systems have no FIFO objects, but the PIPE: handler has
 * named channels, which any number of processes can open by name: the
 * readers and writers of one name share one channel. mkfifo() makes a
 * soft link at 'path_name' whose text is the name of a new channel. open()
 * of the link opens the channel (see __fifo_channel()), and stat() and
 * lstat() report the link as a FIFO. unlink() and rename() act on the link.
 *
 * The channel name is unique to this call, as a PIPE: channel keeps data
 * that nobody read after both ends are closed.
 *
 * The mode, less the umask, is kept in the channel name, which stat()
 * reports it from.
 */
int
mkfifo(const char *path_name, mode_t mode) {
    struct name_translation_info path_name_nti;
    char channel[64];
    int result = ERROR;
    struct _clib4 *__clib4 = __CLIB4;

    ENTER();

    SHOWSTRING(path_name);
    SHOWVALUE(mode);

    __check_abort_f(__clib4);
    __follow_current_dir(__clib4);

    if (path_name == NULL) {
        SHOWMSG("invalid path name parameter");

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
            __set_errno_r(__clib4, EEXIST);
            goto out;
        }
    } else if (path_name[0] == '\0') {
        __set_errno_r(__clib4, ENOENT);
        goto out;
    }

    /* open() can tell a FIFO only by reading soft links (dos.library 53.117) */
    if (!__dos_reports_soft_links()) {
        __set_errno_r(__clib4, ENOSYS);
        goto out;
    }

    ObtainSemaphore(__clib4->__pipe_semaphore);
    snprintf(channel, sizeof(channel), "PIPE:fifo.%o.%x.%lx.%lx",
             (unsigned) (mode & ~__clib4->__file_mode_mask & (S_IRWXU | S_IRWXG | S_IRWXO)), __clib4->__pipenum++,
             (unsigned long) getpid(),
             (unsigned long) time(NULL));
    ReleaseSemaphore(__clib4->__pipe_semaphore);

    SHOWSTRING(channel);

    if (MakeLink((STRPTR) path_name, (APTR) channel, LINK_SOFT) == DOSFALSE) {
        LONG error = IoErr();

        SHOWMSG("couldn't make the link");

        /* MakeLink() over a name that is itself a soft link (such as another
           FIFO) fails with ERROR_IS_SOFT_LINK: the name exists. */
        if (error == ERROR_OBJECT_EXISTS || error == ERROR_IS_SOFT_LINK)
            __set_errno_r(__clib4, EEXIST);
        else
            __set_errno_r(__clib4, __translate_io_error_to_errno(error));
        goto out;
    }

    result = OK;

out:

    RETURN(result);
    return (result);
}
