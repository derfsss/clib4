/*
 * $Id: stat_fifo_channel.c,v 1.0 2026-12-20 12:00:00 clib4devs Exp $
*/

#ifndef _STAT_HEADERS_H
#include "stat_headers.h"
#endif /* _STAT_HEADERS_H */

#include <time.h>
#include <limits.h>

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
    if (length > 5 && strncasecmp(channel, "PIPE:", 5) == 0 && strchr(&channel[5], '/') == NULL)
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
