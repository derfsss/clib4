/*
 * $Id: socket_vsyslog.c,v 1.0 2022-01-22 18:27:15 clib4devs Exp $
*/
#ifndef _SOCKET_HEADERS_H
#include "socket_headers.h"
#endif /* _SOCKET_HEADERS_H */

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

#ifndef _TIME_HEADERS_H
#include "time_headers.h"
#endif /* _TIME_HEADERS_H */

/* The names of the levels, in the order of their numbers (LOG_EMERG is 0). */
static const char *const level_names[LOG_PRIMASK + 1] = {
    "emerg", "alert", "crit", "err", "warning", "notice", "info", "debug"
};

void
vsyslog(int priority, const char *message, va_list args) {
    ENTER();

    SHOWVALUE(priority);
    SHOWSTRING(message);
    struct _clib4 *__clib4 = __CLIB4;

    if (!(__clib4->syslog_mask & LOG_MASK(priority & 7)) || (priority & ~0x3ff))
        return;

    int l, l2, l_head, pid;
    char timebuf[16] = {0};
    time_t now;
    struct tm tm;
    char buf[1024] = {0};

    if (!(priority & LOG_FACMASK))
        priority |= __clib4->syslog_facility;

    now = time(NULL);
    gmtime_r(&now, &tm);
    strftime(timebuf, sizeof timebuf, "%b %e %T", &tm);
    pid = (__clib4->syslog_openlog_flags & LOG_PID) ? getpid() : 0;
    /* The name is that of the level. The priority has the facility in it,
       too, and is no index into a table of names. */
    l = snprintf(buf, sizeof buf, "<%s>\t%s %s%s%.0d%s: ", level_names[LOG_PRI(priority)], timebuf, __clib4->syslog_ident, "[" + !pid, pid, "]" + !pid);
    if (l < 0 || (size_t) l >= sizeof buf - 2)
        return;

    l_head = l;

    /* Two bytes are kept for the newline and the NUL of a text that is cut short. */
    l2 = vsnprintf(buf + l, sizeof buf - 1 - l, message, args);
    if (l2 >= 0) {
        if ((size_t) l2 >= sizeof buf - 1 - l)
            l = sizeof buf - 2;
        else
            l += l2;
        if (buf[l - 1] != '\n') buf[l++] = '\n';
        buf[l] = '\0';

        if (__clib4->syslog_fd != NULL) {
            fprintf(__clib4->syslog_fd, "%s", buf);
        }
        else if (__ensure_socket_library(__clib4)) {
            /* The system log goes through bsdsocket.library: without a
             * TCP/IP stack there is nowhere to send it, so drop the line
             * instead of calling through a NULL interface. */
            /* The socket interface takes the arguments as an APTR: a table
             * of them, one after another. A va_list is none on any of the
             * architectures, and this one has been read by vsnprintf() above
             * and cannot be read again. So the text already formatted goes
             * across as the one argument of "%s". */
            {
                ULONG text[1] = { (ULONG) (buf + l_head) };
                __vsyslog(priority, (char *) "%s", (APTR) text);
            }
        }
    }
    LEAVE();
}