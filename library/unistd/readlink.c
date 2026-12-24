/*
 * $Id: unistd_readlink.c,v 1.10 2026-12-20 12:00:00 clib4devs Exp $
*/

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

#ifndef _STAT_HEADERS_H
#include "stat_headers.h"
#endif /* _STAT_HEADERS_H */

/* LockTags() with LK_ResolveSL, which tells a soft link in the last
 * component from the object it points to, needs dos.library 53.117. */
BOOL
__dos_reports_soft_links(void) {
    struct Library *dos_base = (struct Library *) IDOS->Data.LibBase;

    return (BOOL) (dos_base->lib_Version > 53 ||
                   (dos_base->lib_Version == 53 && dos_base->lib_Revision >= 117));
}

/*
 * The text stored in the soft link 'name' (an AmigaDOS name), as symlink()
 * gave it. ReadSoftLink() returns the stored text with the directory part
 * of the name it is given in front of it, so it is asked about the last
 * component, relative to a lock on the directory that holds it. Soft links
 * in the directory part are followed; a name whose last component is not a
 * soft link gives EINVAL.
 *
 * Returns the length of the text, which 'target' holds with a NUL after it,
 * or -1 with errno set.
 */
int
__read_stored_link(struct _clib4 *__clib4, const char *name, char *target, LONG target_size) {
    const char *base = (const char *) FilePart((STRPTR) name);
    size_t dir_len = (size_t) (base - name);
    char *dir_name = NULL;
    BPTR dir = BZERO;
    BPTR lock;
    BPTR old_dir;
    LONG error;
    LONG length;
    int result = ERROR;

    if (base[0] == '\0') {
        /* "Volume:" or a name ending with a '/' names a directory. */
        __set_errno_r(__clib4, EINVAL);
        goto out;
    }

    dir_name = malloc(dir_len + 1);
    if (dir_name == NULL) {
        __set_errno_r(__clib4, ENOMEM);
        goto out;
    }

    memcpy(dir_name, name, dir_len);
    dir_name[dir_len] = '\0';

    /* An empty name locks the current directory. */
    dir = Lock((STRPTR) dir_name, SHARED_LOCK);
    if (dir == BZERO) {
        __set_errno_r(__clib4, __translate_access_io_error_to_errno(IoErr()));
        goto out;
    }

    old_dir = SetCurrentDir(dir);
    lock = LockTags(LK_Name, base, LK_Mode, SHARED_LOCK, LK_ResolveSL, FALSE, TAG_DONE);
    error = IoErr();
    SetCurrentDir(old_dir);

    if (lock != BZERO) {
        UnLock(lock);

        __set_errno_r(__clib4, EINVAL);
        goto out;
    }

    if (error != ERROR_IS_SOFT_LINK) {
        __set_errno_r(__clib4, __translate_access_io_error_to_errno(error));
        goto out;
    }

    length = ReadSoftLink(((struct Lock *) BADDR(dir))->fl_Port, dir, (STRPTR) base, (STRPTR) target, target_size);
    if (length < 0) {
        /* -2: the buffer is too small; -1: the link could not be read. */
        __set_errno_r(__clib4, length == -2 ? ENAMETOOLONG : EIO);
        goto out;
    }

    target[length] = '\0';
    result = (int) length;

out:

    if (dir != BZERO)
        UnLock(dir);

    if (dir_name != NULL)
        free(dir_name);

    return result;
}

/* Older dos.library: ask __lock(), which gives the path the link resolves
 * to rather than the stored text. */
static int
read_resolved_link(struct _clib4 *__clib4, const char *name, char *target, size_t target_size) {
    int target_length = -1;
    BPTR lock;

    lock = __lock((STRPTR) name, SHARED_LOCK, &target_length, target, target_size);
    if (lock != BZERO) {
        UnLock(lock);

        __set_errno_r(__clib4, EINVAL);
        return ERROR;
    }

    if (target_length <= 0) {
        __set_errno_r(__clib4, __translate_io_error_to_errno(IoErr()));
        return ERROR;
    }

    return (int) strlen(target);
}

/*
 * POSIX readlink(): place the contents of the symbolic link in 'buffer',
 * truncated to 'buffer_size' bytes and without a NUL, and return the number
 * of bytes placed. The contents are the text symlink() stored; with Unix
 * path semantics they are given as a Unix path, and an empty link (the
 * directory that holds it) reads as ".".
 */
int
readlink(const char *path_name, char *buffer, int buffer_size) {
    struct name_translation_info path_name_nti;
    struct name_translation_info target_nti;
    char *target = NULL;
    const char *text;
    int result = ERROR;
    int length;
    struct _clib4 *__clib4 = __CLIB4;

    ENTER();

    SHOWSTRING(path_name);
    SHOWPOINTER(buffer);
    SHOWVALUE(buffer_size);

    assert(path_name != NULL && buffer != NULL);

    __check_abort_f(__clib4);
    __follow_current_dir(__clib4);

    if (path_name == NULL || buffer == NULL) {
        SHOWSTRING("invalid parameters");

        __set_errno_r(__clib4, EFAULT);
        goto out;
    }

    if (buffer_size <= 0) {
        SHOWMSG("no room in the buffer");

        __set_errno_r(__clib4, EINVAL);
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
    }

    target = malloc(PATH_MAX);
    if (target == NULL) {
        __set_errno_r(__clib4, ENOMEM);
        goto out;
    }

    D(("reading the soft link '%s'", path_name));

    if (__dos_reports_soft_links())
        length = __read_stored_link(__clib4, path_name, target, PATH_MAX);
    else
        length = read_resolved_link(__clib4, path_name, target, PATH_MAX);

    if (length < 0)
        goto out;

    /* A FIFO that mkfifo() made is a soft link to a PIPE: channel inside,
       but stat() and lstat() report a FIFO, and readlink() of a FIFO fails
       with EINVAL */
    if (length > 5 && strncasecmp(target, "PIPE:", 5) == 0 && strchr(&target[5], '/') == NULL) {
        __set_errno_r(__clib4, EINVAL);
        length = -1;
        goto out;
    }

    text = target;

    if (__clib4->__unix_path_semantics) {
        if (length == 0) {
            text = ".";
        } else {
            if (__translate_amiga_to_unix_path_name(&text, &target_nti) != 0)
                goto out;
        }

        length = (int) strlen(text);
    }

    SHOWSTRING(text);

    if (length > buffer_size)
        length = buffer_size;

    memcpy(buffer, text, (size_t) length);

    result = length;

out:

    if (target != NULL)
        free(target);

    RETURN(result);
    return (result);
}
