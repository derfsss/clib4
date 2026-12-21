/*
 * $Id: stat_fifo_channel.c,v 1.0 2026-12-20 12:00:00 clib4devs Exp $
*/

#ifndef _STAT_HEADERS_H
#include "stat_headers.h"
#endif /* _STAT_HEADERS_H */

#include <time.h>
#include <limits.h>

/* TRUE if 'text', the text of a soft link, names a PIPE: channel the way
 * mkfifo() stores it ("PIPE:" and a name with no '/'): the link is then a
 * FIFO. */
BOOL
__fifo_link_text(const char *text) {
    return (BOOL) (text != NULL && strncasecmp(text, "PIPE:", 5) == 0 && text[5] != '\0' &&
                   strchr(&text[5], '/') == NULL);
}

/*
 * A FIFO that mkfifo() makes is a soft link whose text is the name of a
 * PIPE: channel, such as "PIPE:fifo.644.0.1a.2b". open() opens the channel
 * through it, and stat() reports it as a FIFO. Lock() cannot reach a
 * PIPE: channel, so this is asked only about names that Lock() fails on.
 *
 * Returns TRUE, with the channel name in 'channel', if 'name' (an AmigaDOS
 * name) is such a link. errno is left as it was.
 */
BOOL
__fifo_channel(struct _clib4 *__clib4, const char *name, char *channel, size_t channel_size) {
    int saved_errno = errno;
    LONG saved_io_err = IoErr();
    BOOL result = FALSE;
    int length;

    if (!__dos_reports_soft_links() || channel_size < 6)
        goto out;

    length = __read_stored_link(__clib4, name, channel, (LONG) channel_size);
    if (length > 5 && __fifo_link_text(channel))
        result = TRUE;

out:

    __set_errno_r(__clib4, saved_errno);
    SetIoErr(saved_io_err);

    return result;
}

/* What stat() and lstat() report for such a FIFO: S_IFIFO, nothing
 * buffered, and the mode that mkfifo() kept in the channel name
 * ("PIPE:fifo.<octal mode>.<...>"), or 0600 if the name has none. */
void
__fifo_stat(struct stat *st, const char *channel) {
    time_t now = time(NULL);
    mode_t mode = S_IRUSR | S_IWUSR;

    if (strncasecmp(channel, "PIPE:fifo.", 10) == 0) {
        char *end;
        unsigned long bits = strtoul(&channel[10], &end, 8);

        if (end != &channel[10] && *end == '.')
            mode = (mode_t) bits & (S_IRWXU | S_IRWXG | S_IRWXO);
    }

    memset(st, 0, sizeof(*st));

    st->st_mode = S_IFIFO | mode;
    st->st_nlink = 1;
    st->st_blksize = PIPE_BUF;
    st->st_mtime = now;
    st->st_atime = now;
    st->st_ctime = now;
}

/* TRUE if a name before the last one in 'name' (an AmigaDOS name) is a FIFO
 * that mkfifo() made: the whole name then reaches into its PIPE: channel,
 * where "fifo/sub" would name a channel of its own. POSIX: ENOTDIR, as for
 * any other file used as a directory. Asked only about names that Lock()
 * fails on with ERROR_ACTION_NOT_KNOWN, as it does on a PIPE: name. errno
 * and IoErr() are left as they were. */
BOOL
__fifo_in_path(struct _clib4 *__clib4, const char *name) {
    char prefix[PATH_MAX];
    char channel[64];
    const char *colon = strchr(name, ':');
    size_t start = (colon != NULL) ? (size_t) (colon - name) + 1 : 0;
    size_t length = strlen(name);
    size_t i;

    if (length >= sizeof(prefix))
        return FALSE;

    for (i = start + 1; i < length; i++) {
        if (name[i] != '/' || name[i - 1] == '/')
            continue;

        memcpy(prefix, name, i);
        prefix[i] = '\0';

        if (__fifo_channel(__clib4, prefix, channel, sizeof(channel)))
            return TRUE;
    }

    return FALSE;
}

/* For chmod(), chown() and the utime() family. A FIFO that mkfifo() made
 * is a soft link to a PIPE: channel; AmigaOS sets the protection, owner and
 * dates of a link's target, here that channel, where SetOwnerInfo() waits
 * for ever and the others fail. Nothing can keep them for the FIFO.
 *
 * Returns 0 if 'name' is neither such a FIFO nor a name below one: the
 * caller goes on as for any name. Returns 1 for a FIFO, with what stat()
 * reports for it in *st: the call succeeds if it asks for no change from
 * that, and fails with EPERM otherwise. Returns 2, with errno set to
 * ENOTDIR, for a name below a FIFO. */
int
__fifo_metadata(struct _clib4 *__clib4, const char *name, struct stat *st) {
    char channel[64];
    BPTR lock;
    int result = 0;

    lock = Lock((STRPTR) name, SHARED_LOCK);
    if (lock != BZERO) {
        UnLock(lock);
        goto out;
    }
    if (IoErr() != ERROR_ACTION_NOT_KNOWN)
        goto out;

    if (__fifo_channel(__clib4, name, channel, sizeof(channel))) {
        __fifo_stat(st, channel);
        result = 1;
    } else if (__fifo_in_path(__clib4, name)) {
        __set_errno_r(__clib4, ENOTDIR);
        result = 2;
    }

out:

    return result;
}
