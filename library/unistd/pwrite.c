/*
 * $Id: unistd_pwrite.c,v 1.1 2022-03-04 23:09:27 clib4devs Exp $
*/

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

#ifndef _STDIO_HEADERS_H
#include "../stdio/stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

ssize_t
pwrite(int fd_num, const void *buf, size_t n, off_t off) {
    struct _clib4 *__clib4 = __CLIB4;
    struct fd *fd = NULL;
    BPTR file;
    int64_t saved_pos;
    int64_t new_pos;
    int64_t file_size;
    ssize_t result = -1;

    ENTER();
    SHOWVALUE(fd_num);
    SHOWVALUE(n);
    SHOWVALUE(off);

    if (buf == NULL) {
        __set_errno(EFAULT);
        goto out;
    }

    if (n == 0) {
        result = 0;
        goto out;
    }

    __stdio_lock(__clib4);

    fd = __get_file_descriptor(__clib4, fd_num);
    if (fd == NULL || FLAG_IS_CLEAR(fd->fd_Flags, FDF_IN_USE)) {
        __stdio_unlock(__clib4);
        __set_errno(EBADF);
        goto out;
    }

    /* POSIX: a pipe, a FIFO or a socket has no file offset to write at */
    if (FLAG_IS_SET(fd->fd_Flags, FDF_PIPE) || FLAG_IS_SET(fd->fd_Flags, FDF_IS_SOCKET)) {
        __stdio_unlock(__clib4);
        __set_errno(ESPIPE);
        goto out;
    }

    __fd_lock(fd);
    __stdio_unlock(__clib4);

    file = __resolve_fd_file(fd);
    if (file == BZERO) {
        __fd_unlock(fd);
        __set_errno(EBADF);
        goto out;
    }

    if (FLAG_IS_CLEAR(fd->fd_Flags, FDF_WRITE)) {
        __fd_unlock(fd);
        __set_errno(EBADF);
        goto out;
    }

    /*
     * Save the REAL file position from AmigaOS, not the cached one.
     */
    saved_pos = GetFilePosition(file);
    if (saved_pos == GETPOSITION_ERROR && IoErr() != OK) {
        __fd_unlock(fd);
        __set_errno(EIO);
        goto out;
    }

    /* Seek to the requested offset */
    if (off != saved_pos) {
        /*
         * POSIX: a pwrite() past the end of the file leaves a gap that reads
         * as zeros. Write them first: a handler may refuse a position past
         * the end, or accept it and leave stale data in the gap (SFS), and
         * ChangeFileSize() does not clear what it adds either.
         */
        file_size = GetFileSize(file);
        if (file_size != GETPOSITION_ERROR && off > file_size) {
            if (__extend_file_with_zeros(__clib4, fd, off) < 0) {
                int error = __translate_io_error_to_errno(IoErr());

                ChangeFilePosition(file, saved_pos, OFFSET_BEGINNING);
                fd->fd_Position = saved_pos;
                __fd_unlock(fd);
                __set_errno(error);
                goto out;
            }
        }

        new_pos = ChangeFilePosition(file, off, OFFSET_BEGINNING);
        if (new_pos == CHANGE_FILE_ERROR) {
            ChangeFilePosition(file, saved_pos, OFFSET_BEGINNING);
            fd->fd_Position = saved_pos;
            __fd_unlock(fd);
            __set_errno(EINVAL);
            goto out;
        }
    }

    /* Sync the position cache so fdhookentry updates it correctly */
    fd->fd_Position = off;

    /*
     * POSIX: pwrite ignores O_APPEND.  Temporarily clear FDF_APPEND
     * to prevent fdhookentry from seeking to end of file.
     * Safe because we hold __fd_lock.
     */
    BOOL had_append = FLAG_IS_SET(fd->fd_Flags, FDF_APPEND);
    if (had_append)
        CLEAR_FLAG(fd->fd_Flags, FDF_APPEND);

    /* Use clib4's write() which goes through the optimized fdhookentry */
    /* An lseek() past the end of the file is kept in the descriptor
       (FDF_BEYOND_END) and read()/write() would go there first: it does
       not apply to this call, and it is restored afterwards. */
    struct fd *owner = (fd->fd_Original != NULL) ? fd->fd_Original : fd;
    BOOL had_beyond_end = FLAG_IS_SET(owner->fd_Flags, FDF_BEYOND_END);
    CLEAR_FLAG(owner->fd_Flags, FDF_BEYOND_END);

    result = write(fd_num, buf, n);

    if (had_beyond_end)
        SET_FLAG(owner->fd_Flags, FDF_BEYOND_END);

    if (had_append)
        SET_FLAG(fd->fd_Flags, FDF_APPEND);

    /* Restore the original file position */
    ChangeFilePosition(file, saved_pos, OFFSET_BEGINNING);

    /* Resynchronize the position cache */
    fd->fd_Position = saved_pos;

    __fd_unlock(fd);

out:

    RETURN(result);
    return result;
}
