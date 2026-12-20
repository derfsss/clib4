/*
 * $Id: stat_fchmod.c,v 1.14 2021-01-31 14:39:23 clib4devs Exp $
*/

#ifndef _STAT_HEADERS_H
#include "stat_headers.h"
#endif /* _STAT_HEADERS_H */

int
fchmod(int file_descriptor, mode_t mode) {
    struct ExamineData *fib = NULL;
    ULONG protection;
    BPTR parent_dir = BZERO;
    BPTR old_current_dir = BZERO;
    BOOL current_dir_changed = FALSE;
    int result = ERROR;
    struct fd *fd = NULL;
    LONG success;
    struct _clib4 *__clib4 = __CLIB4;

    ENTER();

    SHOWVALUE(file_descriptor);
    SHOWVALUE(mode);

    assert(file_descriptor >= 0 && file_descriptor < __clib4->__num_fd);
    assert(__clib4->__fd[file_descriptor] != NULL);
    assert(FLAG_IS_SET(__clib4->__fd[file_descriptor]->fd_Flags, FDF_IN_USE));

    __check_abort_f(__clib4);

    __stdio_lock(__clib4);

    fd = __get_file_descriptor(__clib4, file_descriptor);
    if (fd == NULL) {
        __set_errno_r(__clib4, EBADF);
        goto out;
    }

    __fd_lock(fd);

    if (FLAG_IS_SET(fd->fd_Flags, FDF_IS_SOCKET)) {
        __set_errno_r(__clib4, EINVAL);
        goto out;
    }

    if (FLAG_IS_SET(fd->fd_Flags, FDF_STDIO)) {
        __set_errno_r(__clib4, EBADF);
        goto out;
    }

    /* The owner's bits are active low in AmigaDOS; the helper inverts them
       (this used to set them as they came, denying what was granted). */
    protection = __convert_mode_to_protection(mode);

    parent_dir = ParentOfFH(fd->fd_File);
    if (parent_dir == BZERO) {
        SHOWMSG("couldn't find parent directory");

        __set_errno_r(__clib4, __translate_io_error_to_errno(IoErr()));
        goto out;
    }

    fib = ExamineObjectTags(EX_FileHandleInput, fd->fd_File, TAG_DONE);
    success = (fib != NULL);
    if (NO success) {
        SHOWMSG("could not obtain file name");

        __set_errno_r(__clib4, __translate_io_error_to_errno(IoErr()));
        goto out;
    }

    old_current_dir = SetCurrentDir(parent_dir);
    current_dir_changed = TRUE;

    if (CANNOT SetProtection((STRPTR)fib->Name, protection)) {
        __set_errno_r(__clib4, __translate_io_error_to_errno(IoErr()));
        goto out;
    }

    /* The mode given here replaces the one open(O_CREAT) would set when the
       new file is closed. */
    CLEAR_FLAG(fd->fd_Flags, FDF_CREATED);
    if (fd->fd_Original != NULL)
        CLEAR_FLAG(fd->fd_Original->fd_Flags, FDF_CREATED);

    result = OK;

out:

    __fd_unlock(fd);
    __stdio_unlock(__clib4);

    if (current_dir_changed)
        SetCurrentDir(old_current_dir);

    if (fib != NULL)
        FreeDosObject(DOS_EXAMINEDATA, fib);

    UnLock(parent_dir);

    RETURN(result);
    return (result);
}

void
__convert_stat64_to_stat(const struct stat64 *st64, struct stat *st) {
    ENTER();

    assert(st64 != NULL && st != NULL);

    memset(st, 0, sizeof(*st));

    st->st_dev = st64->st_dev;
    st->st_ino = st64->st_ino;
    st->st_mode = st64->st_mode;
    st->st_nlink = st64->st_nlink;
    st->st_uid = st64->st_uid;
    st->st_gid = st64->st_gid;
    st->st_rdev = st64->st_rdev;
    st->st_size = st64->st_size;
    st->st_atime = st64->st_atime;
    st->st_mtime = st64->st_mtime;
    st->st_ctime = st64->st_ctime;
    st->st_blksize = st64->st_blksize;
    st->st_blocks = st64->st_blocks;
    st->st_spare1 = st->st_atime;
    st->st_spare2 = st->st_mtime;
    st->st_spare3 = st->st_ctime;
    LEAVE();
}
