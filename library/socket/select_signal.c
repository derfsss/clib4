/*
 * $Id: socket_select_signal.c,v 1.8 2024-07-22 14:39:23 clib4devs Exp $
*/

#ifndef _SOCKET_HEADERS_H
#include "socket_headers.h"
#endif /* _SOCKET_HEADERS_H */

#ifndef _STDLIB_MEMORY_H
#include "stdlib_memory.h"
#endif /* _STDLIB_MEMORY_H */

#ifndef _TERMIOS_HEADERS_H
#include "termios_headers.h"
#endif /* _TERMIOS_HEADERS_H */

#ifndef _TIME_HEADERS_H
#include "time_headers.h"
#endif /* _TIME_HEADERS_H */

// #define SOCKET_DEBUG if you want to track socket descriptor mapping and other select-related operations

// #define SOCKET_DEBUG
#if defined(SOCKET_DEBUG) && !defined(DEBUG)
#error "SOCKET_DEBUG NEEDS DEBUG FLAG ON"
#endif


STATIC void
copy_fd_set(fd_set *to, fd_set *from, int num_fds) {
#ifdef SOCKET_DEBUG    
    ENTER();

    SHOWPOINTER(to);
    SHOWPOINTER(from);
    SHOWVALUE(num_fds);
#endif

    if (to != NULL && from != NULL && num_fds > 0) {
        size_t num_bytes;

        num_bytes = sizeof(unsigned long) * ((num_fds + 31) / 32);
#ifdef SOCKET_DEBUG
        SHOWVALUE(num_bytes);
#endif
        memmove(to, from, num_bytes);
    }

#ifdef SOCKET_DEBUG    
    LEAVE();
#endif
}

STATIC void
zero_fd_set(fd_set *set, int num_fds) {
#ifdef SOCKET_DEBUG
    ENTER();

    SHOWPOINTER(set);
    SHOWVALUE(num_fds);
#endif
    
    if (set != NULL && num_fds > 0) {
        size_t num_bytes;

        num_bytes = sizeof(unsigned long) * ((num_fds + 31) / 32);

#ifdef SOCKET_DEBUG
        SHOWVALUE(num_bytes);
#endif

        memset(set, 0, num_bytes);
    }

#ifdef SOCKET_DEBUG
    LEAVE();
#endif
}

static fd_set *
allocate_fd_set(struct _clib4 *__clib4, int num_fds, fd_set *duplicate_this_set) {
    fd_set *result = NULL;
    size_t num_bytes;
    fd_set *set;

#ifdef SOCKET_DEBUG
    ENTER();

    assert(num_fds > 0);

    SHOWVALUE(num_fds);
#endif

    if (num_fds <= 0) {
        __set_errno_r(__clib4, EINVAL);
        goto out;
    }

    num_bytes = sizeof(unsigned long) * ((num_fds + 31) / 32);

#ifdef SOCKET_DEBUG
    SHOWVALUE(num_bytes);
#endif

    set = (fd_set *) __malloc_r(__clib4, num_bytes);
    if (set != NULL) {
        if (duplicate_this_set != NULL)
            copy_fd_set(set, duplicate_this_set, num_fds);
        else
            zero_fd_set(set, num_fds);

        result = set;
    }

out:
#ifdef SOCKET_DEBUG
    RETURN(result);
#endif
    return (result);
}

static void
free_fd_set(struct _clib4 *__clib4, fd_set *set) {
    if (set != NULL)
        __free_r(__clib4, set);
}

static struct fd *
get_file_descriptor(struct _clib4 *__clib4, int file_descriptor) {
    struct fd *result = NULL;
    struct fd *fd;

    __stdio_lock(__clib4);

    if (file_descriptor < 0 || file_descriptor >= __clib4->__num_fd)
        goto out;

    assert(__clib4->__fd != NULL);

    fd = __clib4->__fd[file_descriptor];

    assert(fd != NULL);

    if (FLAG_IS_CLEAR(fd->fd_Flags, FDF_IN_USE))
        goto out;

    result = fd;

out:

    __stdio_unlock(__clib4);

    return (result);
}

/* Unlocked variant for use when the caller already holds __stdio_lock.
 * ObtainSemaphore is nestable on AmigaOS but the extra acquire/release
 * pairs add measurable overhead when called in a tight loop. */
static INLINE struct fd *
get_file_descriptor_nolock(struct _clib4 *__clib4, int file_descriptor) {
    struct fd *fd;

    if (file_descriptor < 0 || file_descriptor >= __clib4->__num_fd)
        return NULL;

    fd = __clib4->__fd[file_descriptor];
    if (fd == NULL || FLAG_IS_CLEAR(fd->fd_Flags, FDF_IN_USE))
        return NULL;

    return fd;
}

/* A standard stream (fd 0-2) that is neither a console nor a pipe: a plain
 * file, as with redirected input or output. Such a file is always ready: a
 * read or write returns at once, with data or at end-of-file. */
static INLINE BOOL
is_stdio_file(struct fd *fd) {
    return (BOOL) (FLAG_IS_SET(fd->fd_Flags, FDF_STDIO) && FLAG_IS_CLEAR(fd->fd_Flags, FDF_IS_INTERACTIVE) &&
                   FLAG_IS_CLEAR(fd->fd_Flags, FDF_PIPE));
}

/* Is this descriptor on NIL:? dos.library handles that itself, without a
 * handler, and fh_MsgPort is NULL. Reads and writes never wait (as
 * WaitForData() has it): a read returns the end of the file at once. */
static BOOL
is_nil_file(struct fd *fd) {
    BPTR file;

    if (FLAG_IS_SET(fd->fd_Flags, FDF_IS_SOCKET) || FLAG_IS_SET(fd->fd_Flags, FDF_IS_DIRECTORY))
        return FALSE;

    file = __resolve_fd_file(fd);
    return (BOOL) (file != BZERO && ((struct FileHandle *) BADDR(file))->fh_MsgPort == NULL);
}

static void
map_descriptor_sets(
        struct _clib4 *__clib4,
        const fd_set *input_fds,
        int num_input_fds,

        fd_set *socket_fds,
        int num_socket_fds,
        int *total_socket_fd_ptr,

        fd_set *file_fds,
        int num_file_fds,
        int *total_file_fd_ptr) {
#ifdef SOCKET_DEBUG
    ENTER();

    SHOWPOINTER(input_fds);
    SHOWVALUE(num_input_fds);

    SHOWPOINTER(socket_fds);
    SHOWVALUE(num_socket_fds);

    SHOWPOINTER(file_fds);
    SHOWVALUE(num_file_fds);
#endif

    /* This routine maps file descriptor sets
     * from one format to another. We map
     * socket descriptors and regular file
     * descriptor sets.
     */
    if (input_fds != NULL && num_input_fds > 0) {
        int total_socket_fd;
        int total_file_fd;
        struct fd *fd;
        int file_fd;

        total_socket_fd = (*total_socket_fd_ptr);
        total_file_fd = (*total_file_fd_ptr);

#ifdef SOCKET_DEBUG
        SHOWVALUE(total_socket_fd);
        SHOWVALUE(total_file_fd);
#endif

        for (file_fd = 0; file_fd < num_input_fds; file_fd++) {
            if (NOT FD_ISSET(file_fd, input_fds))
                continue;

#ifdef SOCKET_DEBUG
        D(("descriptor %ld is set", file_fd));
#endif

            /* map_descriptor_sets is always called under __stdio_lock; use the
             * no-lock variant to avoid the redundant nested semaphore acquire. */
            fd = get_file_descriptor_nolock(__clib4, file_fd);
            if (fd == NULL) {
#ifdef SOCKET_DEBUG
                SHOWMSG("but no file is attached to it");
#endif
                continue;
            }

            /* Is this a socket descriptor? */
            if (FLAG_IS_SET(fd->fd_Flags, FDF_IS_SOCKET)) {
                int socket_fd = fd->fd_Socket;

#ifdef SOCKET_DEBUG
                D(("corresponds to socket #%ld", socket_fd));
#endif
                if (socket_fds != NULL && socket_fd < num_socket_fds) {
#ifdef SOCKET_DEBUG
                    SHOWMSG("setting it");
#endif
                    FD_SET(socket_fd, socket_fds);

                    if (total_socket_fd < socket_fd + 1)
                        total_socket_fd = socket_fd + 1;
                } else {
#ifdef SOCKET_DEBUG
                    SHOWMSG("can't set it, though");
#endif
                }
            } else {
                /* We watch files bound to console streams, pipes and disk files which may have data stored in them,
                 * standard streams included. */

                /* If we are dealing with a console STDIN, mark it as Socket. This flag is used in
                 * read() calls to handle carriage return.
                 * Use fd number (file_fd), not the BPTR (fd->fd_File).
                 */
                if (file_fd == STDIN_FILENO && FLAG_IS_SET(fd->fd_Flags, FDF_IS_INTERACTIVE)) {
                    SET_FLAG(fd->fd_Flags, FDF_NON_BLOCKING);
                    SET_FLAG(fd->fd_Flags, FDF_STDIN_AS_SOCKET);
                }

                if (FLAG_IS_SET(fd->fd_Flags, FDF_IS_INTERACTIVE) || FLAG_IS_SET(fd->fd_Flags, FDF_POLL) || is_nil_file(fd)) {
#ifdef SOCKET_DEBUG
                    SHOWMSG("this is an interactive / poll stream");
#endif
                } else {
                    struct ExamineData *fib;

                    /* Let's see if we can examine the file. Some file systems
                       may not support this. */
                    fib = ExamineObjectTags(EX_FileHandleInput, fd->fd_File, TAG_DONE);
                    if (fib == NULL) {
#ifdef SOCKET_DEBUG
                        SHOWMSG("file is unusable; we cannot examine the file.");
#endif
                        continue;
                    }

                    /* If we can't make assumptions about the file position, then
                       this better be a pipe. A standard stream that is not a pipe
                       may also be a plain file (redirected input or output). */
                    if (FLAG_IS_CLEAR(fd->fd_Flags, FDF_CACHE_POSITION) &&
                        (is_stdio_file(fd) ? NOT EXD_IS_FILE(fib) : NOT EXD_IS_PIPE(fib))) {
                        FreeDosObject(DOS_EXAMINEDATA, fib);
#ifdef SOCKET_DEBUG
                        SHOWMSG("file is unusable; it is not a file system and not a pipe.");
#endif
                        continue;
                    }
                    FreeDosObject(DOS_EXAMINEDATA, fib);
                }

                if (file_fds != NULL && file_fd < num_file_fds) {
#ifdef SOCKET_DEBUG
                    SHOWMSG("setting it");
#endif
                    FD_SET(file_fd, file_fds);

                    if (total_file_fd < file_fd + 1)
                        total_file_fd = file_fd + 1;
                } else {
#ifdef SOCKET_DEBUG
                    SHOWMSG("can't set it, though");
#endif
                }
            }
        }

        (*total_socket_fd_ptr) = total_socket_fd;
        (*total_file_fd_ptr) = total_file_fd;

#ifdef SOCKET_DEBUG
        SHOWVALUE(total_socket_fd);
        SHOWVALUE(total_file_fd);
#endif        
    }

#ifdef SOCKET_DEBUG    
    LEAVE();
#endif
}

static void
remap_descriptor_sets(
        struct _clib4 *__clib4,
        const fd_set *socket_fds,
        int num_socket_fds,

        const fd_set *file_fds,
        int num_file_fds,

        fd_set *output_fds,
        int num_output_fds) {
#ifdef SOCKET_DEBUG
    ENTER();

    SHOWPOINTER(socket_fds);
    SHOWVALUE(num_socket_fds);

    SHOWPOINTER(file_fds);
    SHOWVALUE(num_file_fds);

    SHOWPOINTER(output_fds);
    SHOWVALUE(num_output_fds);
#endif

    /* This routine reverses the mapping established
     * above. We map the file and socket descriptor
     * sets back into the original set.
     */
    if (output_fds != NULL && num_output_fds > 0) {
        zero_fd_set(output_fds, num_output_fds);

        if (socket_fds != NULL && num_socket_fds > 0) {
            struct fd *fd;
            int output_fd;

#ifdef SOCKET_DEBUG
            SHOWMSG("taking care of the sockets");
#endif

            /* Single O(N) pass: for each output descriptor that is a socket,
             * check in O(1) whether its socket number is flagged in socket_fds.
             * The original double loop was O(socket_fds * output_fds). */
            for (output_fd = 0; output_fd < num_output_fds; output_fd++) {
                fd = get_file_descriptor_nolock(__clib4, output_fd);
                if (fd != NULL && FLAG_IS_SET(fd->fd_Flags, FDF_IS_SOCKET)) {
                    int socket_fd = fd->fd_Socket;
                    if (socket_fd < num_socket_fds && FD_ISSET(socket_fd, socket_fds)) {
#ifdef SOCKET_DEBUG
                        D(("setting file %ld for socket #%ld", output_fd, socket_fd));
#endif
                        FD_SET(output_fd, output_fds);
                    }
                }
            }
        }

        if (file_fds != NULL && num_file_fds > 0) {
            int file_fd;

#ifdef SOCKET_DEBUG
            SHOWMSG("taking care of the files");
#endif

            for (file_fd = 0; file_fd < num_file_fds; file_fd++) {
                if (FD_ISSET(file_fd, file_fds)) {
                    int output_fd = file_fd;

#ifdef SOCKET_DEBUG
                    assert(output_fd < num_output_fds);
                    assert(FLAG_IS_CLEAR(__clib4->__fd[output_fd]->fd_Flags, FDF_IS_SOCKET));

                    D(("setting file %ld", file_fd));
#endif
                    FD_SET(output_fd, output_fds);
                }
            }
        }
    }

#ifdef SOCKET_DEBUG
    LEAVE();
#endif
}

/* Check select()'s arguments as POSIX requires: EINVAL for a negative nfds
   or timeout, EBADF for a descriptor in any of the sets that is not open.
   Returns 0, or -1 with errno set. An nfds above FD_SETSIZE is not refused: a
   program may define its own FD_SETSIZE (<sys/select.h>), which is not known
   here. */
static int
check_select_arguments(struct _clib4 *__clib4, int num_fds, fd_set *read_fds, fd_set *write_fds, fd_set *except_fds, const struct timeval *timeout) {
    int which_fd;

    if (num_fds < 0) {
        __set_errno_r(__clib4, EINVAL);
        return -1;
    }

    if (timeout != NULL && (timeout->tv_sec < 0 || timeout->tv_usec < 0)) {
        __set_errno_r(__clib4, EINVAL);
        return -1;
    }

    for (which_fd = 0; which_fd < num_fds; which_fd++) {
        if ((read_fds != NULL && FD_ISSET(which_fd, read_fds)) ||
            (write_fds != NULL && FD_ISSET(which_fd, write_fds)) ||
            (except_fds != NULL && FD_ISSET(which_fd, except_fds))) {
            if (__get_file_descriptor(__clib4, which_fd) == NULL) {
                __set_errno_r(__clib4, EBADF);
                return -1;
            }
        }
    }

    return 0;
}

static void
get_num_descriptors_used(struct _clib4 *__clib4, int num_fds, int *num_socket_used_ptr, int *num_file_used_ptr) {
    int num_socket_used = 0;
    int num_file_used = 0;
    int which_file_fd;
    struct fd *fd;

    assert(num_socket_used_ptr != NULL);
    assert(num_file_used_ptr != NULL);

    for (which_file_fd = 0; which_file_fd < num_fds; which_file_fd++) {
        fd = get_file_descriptor(__clib4, which_file_fd);
        if (fd != NULL) {
            if (FLAG_IS_SET(fd->fd_Flags, FDF_IS_SOCKET)) {
                int which_socket_fd = fd->fd_Socket;

                if (num_socket_used < which_socket_fd + 1)
                    num_socket_used = which_socket_fd + 1;
            } else {
                if (num_file_used < which_file_fd + 1)
                    num_file_used = which_file_fd + 1;
            }
        }
    }

    (*num_socket_used_ptr) = num_socket_used;
    (*num_file_used_ptr) = num_file_used;
}

/* What select()/poll() can find out about a pipe end */
enum pipe_input {
    PIPE_INPUT_UNKNOWN,     /* not a pipe made by pipe()/pipe2(), or no answer */
    PIPE_INPUT_NONE,        /* empty, and a writer is still there */
    PIPE_INPUT_READY,       /* data is waiting */
    PIPE_INPUT_NO_WRITER    /* empty, and no writer was found: end-of-file? */
};

/* How many bytes wait in a file handle (past the read position, where it is
 * known); -1 if that cannot be found out. *is_file (if given) tells whether
 * this is a plain file of a file system. */
static int64
bytes_waiting(struct fd *fd, BOOL *is_file) {
    struct ExamineData *fib;
    BPTR file;
    int64 size;

    file = __resolve_fd_file(fd);
    if (file == BZERO)
        return -1;

    fib = ExamineObjectTags(EX_FileHandleInput, file, TAG_DONE);
    if (fib == NULL)
        return -1;

    size = fib->FileSize;
    if (FLAG_IS_SET(fd->fd_Flags, FDF_CACHE_POSITION))
        size = (size > fd->fd_Position) ? size - fd->fd_Position : 0;
    if (is_file != NULL)
        (*is_file) = EXD_IS_FILE(fib) && FLAG_IS_SET(fd->fd_Flags, FDF_CACHE_POSITION);
    FreeDosObject(DOS_EXAMINEDATA, fib);

    return size;
}

/* Reads one byte from an empty pipe read end without waiting, to tell an
 * empty pipe whose writer is still there (ERROR_WOULD_BLOCK) from one at
 * end-of-file (0, or ERROR_BROKEN_PIPE): the PIPE: handler answers
 * WaitForData(), WaitForChar() and ExamineObject() the same way for both. A
 * byte that arrived meanwhile is kept in the descriptor, and read() returns
 * it first. Returns PIPE_INPUT_READY, PIPE_INPUT_NO_WRITER, PIPE_INPUT_NONE,
 * or PIPE_INPUT_UNKNOWN when a read in another thread holds the descriptor. */
static enum pipe_input
pipe_probe_read(struct fd *reader) {
    enum pipe_input state = PIPE_INPUT_NONE;
    int32 mode = 0;
    BPTR file;
    LONG n;
    UBYTE c;

    file = __resolve_fd_file(reader);
    if (file == BZERO)
        return PIPE_INPUT_UNKNOWN;

    if (reader->fd_Lock != NULL && NOT MutexAttempt(reader->fd_Lock))
        return PIPE_INPUT_UNKNOWN;

    if (FLAG_IS_CLEAR(reader->fd_Flags, FDF_NON_BLOCKING))
        mode = SetBlockingMode(file, SBM_NON_BLOCKING);

    SetIoErr(0);
    n = Read(file, &c, 1);
    if (n == 1) {
        reader->fd_HeldByte = c;
        reader->fd_HasHeldByte = TRUE;
        state = PIPE_INPUT_READY;
    } else if (n == 0 || IoErr() == ERROR_BROKEN_PIPE) {
        state = PIPE_INPUT_NO_WRITER;
    }

    if (mode != 0 && mode != -1)
        SetBlockingMode(file, SBM_BLOCKING);

    if (reader->fd_Lock != NULL)
        MutexRelease(reader->fd_Lock);

    return state;
}

/* Is data waiting in this pipe end, and if not, is any writer left?
 *
 * DOS cannot tell an empty PIPE: from one at end-of-file without a Read(), so
 * the writers are looked up: any other end of the same pipe open in this
 * process, and the children that were given the write end. That is a guess:
 * a writer can hold the handle in ways not seen here (a grandchild, a handle
 * passed on by hand). A wrong guess makes the pipe look readable while a
 * read() then reports EAGAIN (the PIPE: answers ERROR_WOULD_BLOCK, not
 * ERROR_BROKEN_PIPE), so the caller polls again: a busy wait, never wrong
 * data. look_for_writers = FALSE skips that search (the answer is then
 * PIPE_INPUT_NONE for an empty pipe).
 *
 * PIPE_INPUT_UNKNOWN for a pipe not made by pipe()/pipe2() (popen(), one
 * inherited from a parent): the caller keeps its old test. */
static enum pipe_input
pipe_input_state(struct _clib4 *__clib4, struct fd *fd, BOOL look_for_writers) {
#ifdef USE_TEMPFILES
    /* Pipes are files in T: here, which these tests do not fit */
    (void) __clib4;
    (void) fd;
    (void) look_for_writers;
    return PIPE_INPUT_UNKNOWN;
#else
    struct fd *reader = (fd->fd_Original != NULL) ? fd->fd_Original : fd;
    uint32 pids[PIPE_WRITER_SLOTS];
    BOOL writer_alive = FALSE;
    int64 size;
    int i, k;

    /* A byte an earlier probe took is waiting in the descriptor */
    if (reader->fd_HasHeldByte)
        return PIPE_INPUT_READY;

    size = bytes_waiting(fd, NULL);
    if (size < 0)
        return PIPE_INPUT_UNKNOWN;
    if (size > 0)
        return PIPE_INPUT_READY;

    /* A PIPE: that answers WaitForData() knows whether a writer is still
     * open: with nothing waiting, "a Read() would not wait" is end-of-file.
     * One that does not answer (ERROR_ACTION_NOT_KNOWN, 0) leaves it to the
     * guess below. */
    {
        BPTR file = __resolve_fd_file(fd);

        if (file != BZERO && (WaitForData(file, WFDF_READ, 0) & WFDF_READ) != 0)
            return PIPE_INPUT_NO_WRITER;
    }

    /* Not every PIPE: handler answers that; a read does. Only when the
     * probe cannot be made (another thread is reading) is the writer search
     * below left to guess. */
    {
        enum pipe_input probed = pipe_probe_read(reader);

        if (probed != PIPE_INPUT_UNKNOWN)
            return probed;
    }

    /* The search for writers needs a pipe made by pipe()/pipe2() */
    if (reader->fd_PipeId == 0)
        return PIPE_INPUT_UNKNOWN;

    if (!look_for_writers)
        return PIPE_INPUT_NONE;

    __stdio_lock(__clib4);

    /* Is a write end of this pipe still open in this process? */
    for (i = 0; i < __clib4->__num_fd && !writer_alive; i++) {
        struct fd *other = __clib4->__fd[i];

        if (other == NULL || FLAG_IS_CLEAR(other->fd_Flags, FDF_IN_USE))
            continue;
        if (other->fd_Original != NULL)
            other = other->fd_Original;
        if (other != reader && other->fd_PipeId == reader->fd_PipeId && FLAG_IS_SET(other->fd_Flags, FDF_WRITE))
            writer_alive = TRUE;
    }

    for (k = 0; k < PIPE_WRITER_SLOTS; k++)
        pids[k] = reader->fd_PipeWriterPids[k];

    __stdio_unlock(__clib4);

    /* Or a child that was given the write end and still runs? */
    for (k = 0; k < PIPE_WRITER_SLOTS && !writer_alive; k++) {
        if (pids[k] != 0) {
            struct Hook h = {{NULL, NULL}, (HOOKFUNC) processscan_hook_function, NULL, NULL};

            if (ProcessScan(&h, (CONST_APTR) pids[k], 0) != 0) {
                writer_alive = TRUE;
            } else {
                /* Gone: no need to look again (unless the slot was reused meanwhile) */
                __stdio_lock(__clib4);
                if (reader->fd_PipeWriterPids[k] == pids[k])
                    reader->fd_PipeWriterPids[k] = 0;
                __stdio_unlock(__clib4);
            }
        }
    }

    return writer_alive ? PIPE_INPUT_NONE : PIPE_INPUT_NO_WRITER;
#endif
}

/* poll() reports POLLHUP for a pipe read end at end-of-file. Only the
 * handler's own answer counts here, not the search for writers, which
 * can miss one: a hang-up must not be reported for a pipe still open. */
BOOL
__pipe_at_eof(struct fd *fd) {
    return (BOOL) (pipe_input_state(__CLIB4, fd, FALSE) == PIPE_INPUT_NO_WRITER);
}

/* How many bytes still fit in the pipe this write end of a pipe() belongs
 * to; -1 if that cannot be found out. Only the read end of a PIPE: handle
 * tells how much it holds, so this needs a read end of the same pipe open in
 * this process. Without one (the reader is a child, say) the caller keeps
 * its old answer. */
static int64
pipe_output_room(struct _clib4 *__clib4, struct fd *fd) {
#ifdef USE_TEMPFILES
    (void) __clib4;
    (void) fd;
    return -1;
#else
    struct fd *writer = (fd->fd_Original != NULL) ? fd->fd_Original : fd;
    int64 room = -1;
    int i;

    if (writer->fd_PipeId == 0)
        return -1;

    __stdio_lock(__clib4);

    for (i = 0; i < __clib4->__num_fd; i++) {
        struct fd *other = __clib4->__fd[i];

        if (other == NULL || FLAG_IS_CLEAR(other->fd_Flags, FDF_IN_USE))
            continue;
        if (other->fd_Original != NULL)
            other = other->fd_Original;
        if (other != writer && other->fd_PipeId == writer->fd_PipeId &&
            FLAG_IS_SET(other->fd_Flags, FDF_READ) && FLAG_IS_CLEAR(other->fd_Flags, FDF_WRITE)) {
            int64 waiting = bytes_waiting(other, NULL);

            if (waiting >= 0)
                room = (waiting < PIPE_CAPACITY) ? PIPE_CAPACITY - waiting : 0;
            break;
        }
    }

    __stdio_unlock(__clib4);

    return room;
#endif
}

/* Pipe doorbell. Waiting for input on a pipe used to mean checking it once
 * a tick (Delay(1), 20 ms): GLib's main loop, woken through a pipe by its
 * other threads, lost up to a tick on every wakeup. A select()/poll() that
 * waits on pipe() read ends of this process now registers those pipes with
 * a signal of its own, and waits for that signal or the tick, whichever
 * comes first; a write to one of them, or the close of its write end, rings
 * it (__pipe_ring()). The tick stays as the fallback for everything else
 * (another program writing to the pipe, files, timeouts). */

extern struct TimeRequest *TimeReq;
extern struct TimerIFace *ITimer;

#define PIPE_WAITER_IDS 8

struct pipe_waiter {
    struct MinNode node;
    struct Task *task;
    ULONG mask;
    int count;                      /* -1: any pipe of this process */
    uint32 ids[PIPE_WAITER_IDS];
};

struct select_waiter {
    struct pipe_waiter pw;
    BYTE signal;                    /* -1: not registered, no pipe to wait for */
    BOOL tried;                     /* registration attempted */
    struct MsgPort *port;
    struct TimeRequest *tr;
};

void
__pipe_ring(struct _clib4 *__clib4, uint32 pipe_id) {
    struct pipe_waiter *pw;

    if (pipe_id == 0)
        return;

    /* Whatever was written is in the pipe before a waiter is looked for;
     * a waiter registers before it looks at its pipes. */
    __sync_synchronize();
    if (IsMinListEmpty(&__clib4->__pipe_waiters))
        return;

    ObtainSemaphore(__clib4->__pipe_semaphore);
    for (pw = (struct pipe_waiter *) __clib4->__pipe_waiters.mlh_Head;
         pw->node.mln_Succ != NULL;
         pw = (struct pipe_waiter *) pw->node.mln_Succ) {
        BOOL hit = (pw->count < 0);
        int j;

        for (j = 0; !hit && j < pw->count; j++)
            hit = (pw->ids[j] == pipe_id);
        if (hit)
            Signal(pw->task, pw->mask);
    }
    ReleaseSemaphore(__clib4->__pipe_semaphore);
}

static void
select_waiter_start(struct _clib4 *__clib4, struct select_waiter *sw, fd_set *file_read_fds, int total_file_fd) {
    int i;

    if (sw->signal != -1 || file_read_fds == NULL)
        return;

    sw->pw.count = 0;
    for (i = 0; i < total_file_fd; i++) {
        struct fd *fd;

        if (!FD_ISSET(i, file_read_fds))
            continue;
        fd = get_file_descriptor(__clib4, i);
        if (fd == NULL)
            continue;
        if (fd->fd_Original != NULL)
            fd = fd->fd_Original;
        if (FLAG_IS_CLEAR(fd->fd_Flags, FDF_PIPE) || FLAG_IS_CLEAR(fd->fd_Flags, FDF_READ) || fd->fd_PipeId == 0)
            continue;
        if (sw->pw.count < 0)
            break;
        if (sw->pw.count == PIPE_WAITER_IDS)
            sw->pw.count = -1;
        else
            sw->pw.ids[sw->pw.count++] = fd->fd_PipeId;
    }
    if (sw->pw.count == 0)
        return;

    sw->port = AllocSysObjectTags(ASOT_PORT, TAG_DONE);
    if (sw->port != NULL)
        sw->tr = AllocSysObjectTags(ASOT_IOREQUEST,
                                    ASOIOR_Duplicate, TimeReq,
                                    ASOIOR_Size, sizeof(struct TimeRequest),
                                    ASOIOR_ReplyPort, sw->port,
                                    TAG_END);
    if (sw->tr != NULL)
        sw->signal = AllocSignal(-1);
    if (sw->signal == -1) {
        if (sw->tr != NULL)
            FreeSysObject(ASOT_IOREQUEST, sw->tr);
        if (sw->port != NULL)
            FreeSysObject(ASOT_PORT, sw->port);
        sw->tr = NULL;
        sw->port = NULL;
        return;
    }

    sw->pw.task = FindTask(NULL);
    sw->pw.mask = 1UL << sw->signal;
    SetSignal(0, sw->pw.mask);

    ObtainSemaphore(__clib4->__pipe_semaphore);
    AddTail((struct List *) &__clib4->__pipe_waiters, (struct Node *) &sw->pw.node);
    ReleaseSemaphore(__clib4->__pipe_semaphore);
}

/* The time a timeout is measured with, in microseconds. It never goes back,
 * also when the system time is set. */
static uint64
select_uptime(void) {
    struct TimeVal now;

    GetUpTime(&now);

    return (uint64) now.Seconds * 1000000 + now.Microseconds;
}

/* When a wait of this length that starts now ends; 0 for a zero timeout. */
static uint64
select_stop_when(const struct timeval *timeout) {
    if (timeout->tv_sec == 0 && timeout->tv_usec == 0)
        return 0;

    return select_uptime() + (uint64) timeout->tv_sec * 1000000 + timeout->tv_usec;
}

/* How long the next wait may take, in microseconds: a tick, or what is left
 * of the timeout if that is less. 0 when the time is up. */
static ULONG
select_next_wait(const struct timeval *timeout, uint64 stop_when) {
    const ULONG tick = 1000000 / TICKS_PER_SECOND;
    uint64 now;

    if (timeout == NULL)
        return tick;
    if (stop_when == 0)
        return 0;

    now = select_uptime();
    if (now >= stop_when)
        return 0;

    return (stop_when - now < tick) ? (ULONG) (stop_when - now) : tick;
}

/* Delay() for less than a tick; a whole one if there is no memory for it. */
static void
select_short_delay(ULONG micros) {
    struct TimeRequest *tr = NULL;
    struct MsgPort *port = AllocSysObjectTags(ASOT_PORT,
                                              ASOPORT_AllocSig, FALSE,
                                              ASOPORT_Signal, SIGB_SINGLE,
                                              TAG_DONE);

    if (port != NULL)
        tr = AllocSysObjectTags(ASOT_IOREQUEST,
                                ASOIOR_Duplicate, TimeReq,
                                ASOIOR_Size, sizeof(struct TimeRequest),
                                ASOIOR_ReplyPort, port,
                                TAG_END);
    if (tr != NULL) {
        SetSignal(0, SIGF_SINGLE);
        tr->Request.io_Command = TR_ADDREQUEST;
        tr->Time.Seconds = 0;
        tr->Time.Microseconds = micros;
        DoIO((struct IORequest *) tr);
        FreeSysObject(ASOT_IOREQUEST, tr);
    } else {
        Delay(1);
    }
    if (port != NULL)
        FreeSysObject(ASOT_PORT, port);
}

/* The given time, or less when one of our pipes rings. The waiter registers only
 * when a select()/poll() is about to wait for the first time, and then
 * returns at once for one more look at the pipes, so no write is missed;
 * calls that never wait (a zero timeout, data at once) cost nothing. */
static void
select_waiter_wait(struct _clib4 *__clib4, struct select_waiter *sw, fd_set *file_read_fds, int total_file_fd, ULONG micros) {
    ULONG timer_mask;

    if (!sw->tried) {
        sw->tried = TRUE;
        select_waiter_start(__clib4, sw, file_read_fds, total_file_fd);
        if (sw->signal != -1)
            return;
    }

    if (sw->signal == -1) {
        if (micros < 1000000 / TICKS_PER_SECOND)
            select_short_delay(micros);
        else
            Delay(1);
        return;
    }

    timer_mask = 1UL << sw->port->mp_SigBit;
    sw->tr->Request.io_Command = TR_ADDREQUEST;
    sw->tr->Time.Seconds = 0;
    sw->tr->Time.Microseconds = micros;
    SendIO((struct IORequest *) sw->tr);

    /* kill() from another program rings __kill_wake_signal: no need to wait
       for the tick to see the signal */
    Wait(sw->pw.mask | timer_mask | __kill_wake_mask(__clib4));

    if (!CheckIO((struct IORequest *) sw->tr))
        AbortIO((struct IORequest *) sw->tr);
    WaitIO((struct IORequest *) sw->tr);
    SetSignal(0, timer_mask);
}

static void
select_waiter_end(struct _clib4 *__clib4, struct select_waiter *sw) {
    if (sw->signal == -1)
        return;

    ObtainSemaphore(__clib4->__pipe_semaphore);
    Remove((struct Node *) &sw->pw.node);
    ReleaseSemaphore(__clib4->__pipe_semaphore);

    /* A ring after the last Wait() leaves the bit set: clear it */
    SetSignal(0, sw->pw.mask);
    FreeSignal(sw->signal);
    FreeSysObject(ASOT_IOREQUEST, sw->tr);
    FreeSysObject(ASOT_PORT, sw->port);
    sw->tr = NULL;
    sw->port = NULL;
    sw->signal = -1;
}

/* __check_abort_f() may leave __select() without returning: _exit() for a
 * break or an exit requested by another thread, or a signal handler that
 * longjmp()s, also one for a signal kill() left pending. The waiter lives on this stack, so it leaves the list first
 * whenever such a check can act, and comes back if the check returns.
 * TRUE when a signal from kill() ran its handler: select()/poll() then end
 * with EINTR, as for a caught signal. */
static BOOL
select_check_abort(struct _clib4 *__clib4, struct select_waiter *sw, fd_set *file_read_fds, int total_file_fd) {
    BOOL handled = FALSE;

    if (sw->signal != -1 &&
        (__clib4->__exit_requested || __clib4->__kill_pending != 0 ||
         (__clib4->__check_abort_enabled && (SetSignal(0, 0) & __clib4->__break_signal_mask) != 0))) {
        select_waiter_end(__clib4, sw);
        handled = __kill_deliver(__clib4, 0, TRUE);
        __check_abort_f(__clib4);
        select_waiter_start(__clib4, sw, file_read_fds, total_file_fd);
        return handled;
    }
    /* Registered: a kill() that came after the look above is seen on the
       next pass (its wake signal ends the wait at once) */
    if (sw->signal == -1)
        handled = __kill_deliver(__clib4, 0, TRUE);
    __check_abort_f(__clib4);
    return handled;
}

/* The call fails with EINTR. The handler of the signal that ends it may still
 * run, on the interval timer's task: the byte it wrote to a watched pipe can
 * be seen before it returns. A handler that puts back the errno it saved on
 * entry must do that before EINTR is set, not after. One that never returns
 * holds the call for a second at most. */
static void
select_interrupted(struct _clib4 *__clib4) {
    if ((struct Task *) __clib4->self == FindTask(NULL)) {
        int ticks;

        for (ticks = 0; ticks < TICKS_PER_SECOND && (__clib4->local_signals_blocked & __SIGNAL_HANDLER_RUNS) != 0; ticks++)
            Delay(1);
    }
    __set_errno_r(__clib4, EINTR);
}

int
__select(int num_fds, fd_set *read_fds, fd_set *write_fds, fd_set *except_fds, struct timeval *timeout, ULONG *signal_mask_ptr) {
    BOOL cancel_pending = FALSE;
    uint32_t signals_caught = __CLIB4->__signals_caught;
    BOOL ends = FALSE, again = FALSE;
    fd_set *backup_socket_read_fds = NULL;
    fd_set *backup_socket_write_fds = NULL;
    fd_set *backup_socket_except_fds = NULL;

    fd_set *backup_file_read_fds = NULL;
    fd_set *backup_file_write_fds = NULL;

    fd_set *socket_read_fds = NULL;
    fd_set *socket_write_fds = NULL;
    fd_set *socket_except_fds = NULL;
    int total_socket_fd;

    fd_set *file_read_fds = NULL;
    fd_set *file_write_fds = NULL;
    int total_file_fd;

    ULONG signal_mask;

    struct fd *fd;
    int result = ERROR;
    BOOL sets_mapped = FALSE;
    BOOL stdin_stays_non_blocking = FALSE;

    int num_socket_used;
    int num_file_used;
    int i;

    struct select_waiter sw = {.signal = -1};

    struct _clib4 *__clib4 = __CLIB4;

#ifdef SHOW_DEBUG
    ENTER();

    SHOWVALUE(num_fds);
    SHOWPOINTER(read_fds);
    SHOWPOINTER(write_fds);
    SHOWPOINTER(except_fds);
    SHOWPOINTER(timeout);

    if (timeout != NULL) {
        SHOWVALUE(timeout->tv_sec);
        SHOWVALUE(timeout->tv_usec);
    }
#endif

    DECLARE_SOCKETBASE_NOLAZY_R(__clib4);

    if (signal_mask_ptr != NULL) {
        signal_mask = (*signal_mask_ptr);
        (*signal_mask_ptr) = 0;
    } else {
        signal_mask = 0;
    }

    if (check_select_arguments(__clib4, num_fds, read_fds, write_fds, except_fds, timeout) < 0)
        goto out;

    /* Figure out the number of file and socket descriptors in use. */
    get_num_descriptors_used(__clib4, num_fds, &num_socket_used, &num_file_used);

#ifdef SOCKET_DEBUG
    SHOWVALUE(num_socket_used);
    SHOWVALUE(num_file_used);
#endif

    /* Dynamically allocate the tables to keep track of which descriptor
     * is ready for I/O.
     */
    if (read_fds != NULL) {
        if (num_socket_used > 0) {
#ifdef SOCKET_DEBUG
            SHOWMSG("allocating read socket fd_set");
#endif
            socket_read_fds = allocate_fd_set(__clib4, num_socket_used, NULL);
            if (socket_read_fds == NULL)
                goto out;
        }

        if (num_file_used > 0) {
#ifdef SOCKET_DEBUG
            SHOWMSG("allocating read file fd_set");
#endif
            file_read_fds = allocate_fd_set(__clib4, num_file_used, NULL);
            if (file_read_fds == NULL)
                goto out;
        }
    }

    if (write_fds != NULL) {
        if (num_socket_used > 0) {
#ifdef SOCKET_DEBUG
            SHOWMSG("allocating write socket fd_set");
#endif
            socket_write_fds = allocate_fd_set(__clib4, num_socket_used, NULL);
            if (socket_write_fds == NULL)
                goto out;
        }

        if (num_file_used > 0) {
#ifdef SOCKET_DEBUG
            SHOWMSG("allocating write file fd_set");
#endif
            file_write_fds = allocate_fd_set(__clib4, num_file_used, NULL);
            if (file_write_fds == NULL)
                goto out;
        }
    }

    if (except_fds != NULL) {
        if (num_socket_used > 0) {
#ifdef SOCKET_DEBUG
            SHOWMSG("allocating except socket fd_set");
#endif
            socket_except_fds = allocate_fd_set(__clib4, num_socket_used, NULL);
            if (socket_except_fds == NULL)
                goto out;
        }
    }

    total_socket_fd = 0;
    total_file_fd = 0;

#ifdef SOCKET_DEBUG
    SHOWMSG("mapping the fd_sets");
#endif

    /* Translate from the tables the caller provided to us to the local copies,
     * which take the files and sockets into account.
     */
    __stdio_lock(__clib4);

    /* map_descriptor_sets() makes a console on stdin non-blocking for the
     * time of this call. Remember if the program had done so itself. */
    fd = get_file_descriptor(__clib4, STDIN_FILENO);
    stdin_stays_non_blocking = (BOOL) (fd != NULL && FLAG_IS_SET(fd->fd_Flags, FDF_NON_BLOCKING) &&
                                       FLAG_IS_CLEAR(fd->fd_Flags, FDF_STDIN_AS_SOCKET));
    sets_mapped = TRUE;

    map_descriptor_sets(__clib4, read_fds,   num_fds, socket_read_fds,   num_socket_used, &total_socket_fd, file_read_fds,  num_file_used, &total_file_fd);
    map_descriptor_sets(__clib4, write_fds,  num_fds, socket_write_fds,  num_socket_used, &total_socket_fd, file_write_fds, num_file_used, &total_file_fd);
    map_descriptor_sets(__clib4, except_fds, num_fds, socket_except_fds, num_socket_used, &total_socket_fd, NULL,           0,             &total_file_fd);

    __stdio_unlock(__clib4);

    /* Wait for socket input? */
    if (total_socket_fd > 0) {
        __clear_signal_wake_f(__clib4);

#ifdef SOCKET_DEBUG
        SHOWMSG("we have to deal with sockets");
#endif

        /* Files, too? With a zero timeout the loop below makes one pass,
           which also tells which files are ready; the sockets-only wait
           further down would leave the file sets as they came in. */
        if (total_file_fd > 0) {
            uint64 stop_when = 0;
            ULONG next_wait;
            struct timeval zero;
            ULONG break_mask;
            BOOL got_input;
            BOOL got_output;

#ifdef SOCKET_DEBUG
            SHOWMSG("we also have to deal with files");
#endif

            /* We may poll the sockets and files several times in a row.
             * The results stored in the tables can tell only a single
             * story, though. This is why we need to keep a backup copy
             * of each table around, to be used for each iteration of
             * the loop in which the sockets and files are checked.
             */
            if (read_fds != NULL) {
                if (num_socket_used > 0) {
#ifdef SOCKET_DEBUG
                    SHOWMSG("allocating backup read socket fd_set");
#endif

                    backup_socket_read_fds = allocate_fd_set(__clib4, num_socket_used, socket_read_fds);
                    if (backup_socket_read_fds == NULL)
                        goto out;
                }

                if (num_file_used > 0) {
#ifdef SOCKET_DEBUG
                    SHOWMSG("allocating backup read file fd_set");
#endif

                    backup_file_read_fds = allocate_fd_set(__clib4, num_file_used, file_read_fds);
                    if (backup_file_read_fds == NULL)
                        goto out;
                }
            }

            if (write_fds != NULL) {
                if (num_socket_used > 0) {
#ifdef SOCKET_DEBUG
                    SHOWMSG("allocating backup write socket fd_set");
#endif

                    backup_socket_write_fds = allocate_fd_set(__clib4, num_socket_used, socket_write_fds);
                    if (backup_socket_write_fds == NULL)
                        goto out;
                }

                if (num_file_used > 0) {
#ifdef SOCKET_DEBUG
                    SHOWMSG("allocating backup write file fd_set");
#endif

                    backup_file_write_fds = allocate_fd_set(__clib4, num_file_used, file_write_fds);
                    if (backup_file_write_fds == NULL)
                        goto out;
                }
            }

            if (except_fds != NULL) {
                if (num_socket_used > 0) {
#ifdef SOCKET_DEBUG
                    SHOWMSG("allocating backup except socket fd_set");
#endif

                    backup_socket_except_fds = allocate_fd_set(__clib4, num_socket_used, socket_except_fds);
                    if (backup_socket_except_fds == NULL)
                        goto out;
                }
            }

            /* We are going to poll all streams; for the timeout
             * feature to work, we absolutely must know when to
             * stop polling.
             *
             * Why aren't we using asynchronous DOS packets?
             * The answer is that once a packet is sent, you
             * cannot easily abort it. Polling is safer in
             * that respect. Yes, I know that ACTION_STACK
             * can be used to fake input to a console stream,
             * but I'd rather not rely upon it.
             */
            if (timeout != NULL)
                stop_when = select_stop_when(timeout);

            while (TRUE) {
                /* Check for break signal. */
                if (select_check_abort(__clib4, &sw, backup_file_read_fds, total_file_fd)) {
                    select_interrupted(__clib4);
                    result = -1;
                    break;
                }

                /* A cancellation point: leave, free the sets, then act on it. */
                if (__clib4->__thread_cancel_pending_hook != NULL && __clib4->__thread_cancel_pending_hook()) {
                    cancel_pending = TRUE;
                    select_interrupted(__clib4);
                    result = -1;
                    break;
                }

                /* Signals pthread_kill() sent this thread run here. A signal
                   caught since the call began (its handler ran) ends the wait. */
                __run_thread_signals(__clib4);
                if (__clib4->__signals_caught != signals_caught) {
                    select_interrupted(__clib4);
                    result = -1;
                    break;
                }

                /* This tells WaitSelect() to poll the sockets for input. */
                zero.tv_sec = 0;
                zero.tv_usec = 0;

                /* Signals to stop on; we want to stop when a break signal arrives. */
                break_mask = signal_mask;

                if (__clib4->__check_abort_enabled)
                    break_mask |= __clib4->__break_signal_mask;

                /* Check for socket input. */
                result = __WaitSelect(total_socket_fd, socket_read_fds, socket_write_fds, socket_except_fds, (struct timeval *) &zero, &break_mask);
                /* WaitSelect() fills in the signals it stopped for only when it
                   does not fail. On an error such as EBADF (another thread closed
                   a socket the call waits on) the mask still holds the signals
                   asked for, which is no break. */
                if (result < 0 && __get_errno() != EINTR)
                    break_mask = 0;

                /* Stop if a break signal arrives. A caught signal's wake
                   (__SIGNAL_WAKE) ends the call with EINTR, not as ^C. */
                if (result < 0 && __get_errno() == EINTR && __interrupted_by_signal(__clib4)) {
                    SHOWMSG("interrupted by a caught signal");
                } else if ((result < 0 && __get_errno() == EINTR) || FLAG_IS_SET(break_mask, __clib4->__break_signal_mask)) {
                    SetSignal(__clib4->__break_signal_mask, __clib4->__break_signal_mask);
                    if (select_check_abort(__clib4, &sw, backup_file_read_fds, total_file_fd)) {
                        select_interrupted(__clib4);
                        result = -1;
                        break;
                    }
                }

                /* Stop if the return value from WaitSelect() is negative (timeout, abort or serious error). */
                if (result < 0) {
                    /* Update the signal mask if we received an interesting
                       signal. */
                    if (signal_mask_ptr != NULL && (break_mask & signal_mask) != 0)
                        (*signal_mask_ptr) = signal_mask & break_mask;

                    break;
                }

                /* Check all files for input. We also poll
                 * them for input, but each with a little
                 * delay of about 1 microsecond. We stop
                 * as soon as we find one file that has
                 * input in it.
                 */
                for (i = 0; i < total_file_fd; i++) {
                    got_input = got_output = FALSE;

                    fd = get_file_descriptor(__clib4, i);
                    if (fd != NULL) {
                        if (file_read_fds != NULL && FD_ISSET(i, file_read_fds)) {
                            if (FLAG_IS_SET(fd->fd_Flags, FDF_READ)) {
                                enum pipe_input pipe_state = FLAG_IS_SET(fd->fd_Flags, FDF_PIPE) ?
                                                             pipe_input_state(__clib4, fd, FLAG_IS_SET(fd->fd_Flags, FDF_POLL)) :
                                                             PIPE_INPUT_UNKNOWN;

                                /* A pipe made by pipe(): data waiting, or empty with a writer left. */
                                if (pipe_state == PIPE_INPUT_READY ||
                                    (pipe_state == PIPE_INPUT_NO_WRITER && FLAG_IS_CLEAR(fd->fd_Flags, FDF_POLL))) {
                                    got_input = TRUE;
                                }
                                else if (pipe_state == PIPE_INPUT_NONE) {
                                    /* Nothing to read yet */
                                }
                                else if (is_nil_file(fd)) {
                                    got_input = TRUE;
                                }
                                /* poll() marks every descriptor it watches with FDF_POLL. Before,
                                 * all of them were tested with Input(), the process's own stdin,
                                 * which says nothing about any other descriptor. */
                                else if (FLAG_IS_SET(fd->fd_Flags, FDF_POLL) && i == STDIN_FILENO &&
                                         FLAG_IS_SET(fd->fd_Flags, FDF_STDIO)) {
                                    if (WaitForChar(fd->fd_File, 1)) {
                                        got_input = TRUE;
                                    }
                                }
                                /* An interactive one is asked itself. */
                                else if (FLAG_IS_SET(fd->fd_Flags, FDF_POLL) && FLAG_IS_SET(fd->fd_Flags, FDF_IS_INTERACTIVE)) {
                                    if (WaitForChar(fd->fd_File, 1))
                                        got_input = TRUE;
                                }
                                else if (FLAG_IS_SET(fd->fd_Flags, FDF_POLL)) {
                                    BOOL is_file = FALSE;
                                    int64 waiting = (pipe_state == PIPE_INPUT_NO_WRITER) ? 0 : bytes_waiting(fd, &is_file);

                                    /* A plain file is always readable. Anything else (a pipe, a
                                     * handle of another handler, no answer) is readable with data
                                     * waiting; when it is empty, end-of-file cannot be told for
                                     * sure, so the old test still decides. */
                                    /* No writer left: end-of-file, which a read() reports, so
                                     * this is readable (as in the test without a timeout). */
                                    if (pipe_state == PIPE_INPUT_NO_WRITER) {
                                        got_input = TRUE;
                                    }
                                    else if (waiting < 0 || !is_file || FLAG_IS_SET(fd->fd_Flags, FDF_PIPE)) {
                                        if (waiting > 0 || WaitForChar(Input(), 1))
                                            got_input = TRUE;
                                    } else {
                                        got_input = TRUE;
                                    }
                                }
                                /* Does this one have input? */
                                else if (FLAG_IS_SET(fd->fd_Flags, FDF_IS_INTERACTIVE)) {
                                    /* For an interactive stream, we simply ask. */
                                    if (WaitForChar(fd->fd_File, 1)) {
                                        got_input = TRUE;
                                    }
                                } else {
                                    struct ExamineData *fib;

                                    /* For a file we check how much data is now in the file and
                                       compare it against the current file position. If there's
                                       unread data in the file, we will be able to read from it.
                                       For pipes, any data reported to be in the "file" indicates
                                       that there is something worth reading available. */
                                    /* A plain file is always ready to read (POSIX), a
                                       read returns at once. */
                                    if (is_stdio_file(fd) || FLAG_IS_SET(fd->fd_Flags, FDF_CACHE_POSITION)) {
                                        got_input = TRUE;
                                    } else {
                                        fib = ExamineObjectTags(EX_FileHandleInput, fd->fd_File, TAG_DONE);
                                        if (fib != NULL) {
                                            /* Does the pipe contain any data to read? */
                                            if (fib->FileSize != 0)
                                                got_input = TRUE;
                                            FreeDosObject(DOS_EXAMINEDATA, fib);
                                        }
                                    }
                                }
                            }
                        }

                        if (file_write_fds != NULL && FD_ISSET(i, file_write_fds)) {
                            int64 room = (FLAG_IS_SET(fd->fd_Flags, FDF_PIPE) && FLAG_IS_SET(fd->fd_Flags, FDF_WRITE)) ?
                                         pipe_output_room(__clib4, fd) : -1;

                            /* A pipe made by pipe(), with its read end here: writable
                             * while PIPE_BUF bytes still fit. Before, a pipe always
                             * counted as writable, so "write until poll() says full"
                             * never stopped. */
                            if (room >= 0) {
                                if (room >= PIPE_BUF)
                                    got_output = TRUE;
                            }
                            /* If this is a writable stream, assume that we can
                             * write to it. ZZZ AmigaDOS needs a method to check
                             * if the write will block.
                             */
                            else {
                                if (FLAG_IS_SET(fd->fd_Flags, FDF_WRITE)) {
                                    got_output = TRUE;
                                }
                                if (FLAG_IS_SET(fd->fd_Flags, FDF_POLL)) {
                                    got_output = TRUE;
                                }
                            }
                        }
                    }

                    /* POSIX: the result is the number of bits set, so a
                       descriptor ready for reading and writing counts twice. */
                    result += (got_input ? 1 : 0) + (got_output ? 1 : 0);

                    if (file_read_fds != NULL && NOT got_input) {
                        FD_CLR(i, file_read_fds);
                    }

                    if (file_write_fds != NULL && NOT got_output) {
                        FD_CLR(i, file_write_fds);
                    }
                }

                /* Did we receive a stop signal? WaitSelect() may miss one
                   when its timeout is zero, so look here, too. As below, the
                   break signal must stay set. */
                if (signal_mask != 0)
                    break_mask |= signal_mask & SetSignal(0, signal_mask & ~__clib4->__break_signal_mask);

                if (signal_mask_ptr != NULL && (break_mask & signal_mask) != 0) {
                    /* Leave the interesting signal mask bits set. */
                    (*signal_mask_ptr) = signal_mask & break_mask;
                    break;
                }

                /* Did we get any input? If so, stop polling. */
                if (result > 0)
                    break;

                /* If a timeout was set, check if we are already beyond the point of time when we should have stopped polling. */
                next_wait = select_next_wait(timeout, stop_when);
                if (next_wait == 0)
                    break;

                /* No I/O ready yet. Delay a tick to avoid busy-waiting, restore
                 * the sets and retry. Delay is placed here rather than at the top
                 * of the loop so that data available on the very first iteration
                 * is returned without an unnecessary 1-tick wait. A pipe of
                 * ours that gets data or loses its writer ends the wait early. */
                __thread_waits_again_f(__clib4, &again);
                select_waiter_wait(__clib4, &sw, backup_file_read_fds, total_file_fd, next_wait);
                ends = (BOOL) __thread_wait_f(__clib4, THREAD_WAITED);
                if (ends) {
                    result = -1;
                    break;
                }

                copy_fd_set(socket_read_fds, backup_socket_read_fds, num_socket_used);
                copy_fd_set(socket_write_fds, backup_socket_write_fds, num_socket_used);
                copy_fd_set(socket_except_fds, backup_socket_except_fds, num_socket_used);

                copy_fd_set(file_read_fds, backup_file_read_fds, num_file_used);
                copy_fd_set(file_write_fds, backup_file_write_fds, num_file_used);
            }
        } else {
            ULONG break_mask;
            /* kill() from another program rings it; not if the caller
               waits for that bit itself */
            ULONG kill_wake = __kill_wake_mask(__clib4) & ~signal_mask;
            BOOL handled = FALSE;

            break_mask = signal_mask | kill_wake;

            if (__clib4->__check_abort_enabled)
                break_mask |= __clib4->__break_signal_mask;

            if (kill_wake != 0) {
                /* A bit left set by a kill() whose signal was taken already
                   (by __check_abort_f(), say) must not end this wait. One
                   still pending that runs a handler ends it before it
                   starts; a kill() from now on rings the bit again. */
                SetSignal(0, kill_wake);
                handled = __kill_deliver(__clib4, 0, TRUE);
            }

            if (handled) {
                select_interrupted(__clib4);
                result = -1;
                break_mask = 0;
            } else {
                __thread_wait_f(__clib4, THREAD_WAITS);
                result = __WaitSelect(total_socket_fd, socket_read_fds, socket_write_fds, socket_except_fds, (struct timeval *) timeout, &break_mask);
                /* As above: after an error the mask is not an answer. */
                if (result < 0 && __get_errno() != EINTR)
                    break_mask = 0;
                ends = (BOOL) __thread_wait_f(__clib4, THREAD_WAITED);
                if (ends) {
                    result = -1;
                    goto out;
                }
                if (result < 0 && __get_errno() == EINTR && __interrupted_by_signal(__clib4)) {
                    /* A caught signal interrupted the wait (__SIGNAL_WAKE): EINTR stands. */
                    SHOWMSG("interrupted by a caught signal");
                    handled = TRUE;
                } else if ((result < 0 && __get_errno() == EINTR) || FLAG_IS_SET(break_mask, __clib4->__break_signal_mask)) {
                    SetSignal(__clib4->__break_signal_mask, __clib4->__break_signal_mask);
                    handled = select_check_abort(__clib4, &sw, backup_file_read_fds, total_file_fd);
                }
                if (!handled && kill_wake != 0 && (break_mask & kill_wake) != 0)
                    handled = __kill_deliver(__clib4, 0, TRUE);
                /* Ended by the kill() signal with nothing ready: EINTR too, also
                   when its signal was ignored (the descriptor sets were not
                   kept for a second wait) */
                if (result == 0 && (handled || (kill_wake != 0 && (break_mask & kill_wake) != 0 &&
                                                (break_mask & signal_mask) == 0))) {
                    select_interrupted(__clib4);
                    result = -1;
                }
            }
            break_mask &= ~kill_wake;

            if (signal_mask_ptr != NULL && (break_mask & signal_mask) != 0)
                (*signal_mask_ptr) = signal_mask & break_mask;
        }
    } else {
        uint64 stop_when = 0;
        ULONG next_wait;
        BOOL got_input;
        BOOL got_output;

#ifdef SOCKET_DEBUG
        SHOWMSG("we have to deal with files");
#endif
        if (num_file_used > 0) {
            if (read_fds != NULL) {
#ifdef SOCKET_DEBUG
                SHOWMSG("allocating backup file read fd_set");
#endif
                backup_file_read_fds = allocate_fd_set(__clib4, num_file_used, file_read_fds);
                if (backup_file_read_fds == NULL)
                    goto out;
            }

            if (write_fds != NULL) {
#ifdef SOCKET_DEBUG
                SHOWMSG("allocating backup file write fd_set");
#endif
                backup_file_write_fds = allocate_fd_set(__clib4, num_file_used, file_write_fds);
                if (backup_file_write_fds == NULL)
                    goto out;
            }
        }

        if (timeout != NULL)
            stop_when = select_stop_when(timeout);

        while (TRUE) {
            if (select_check_abort(__clib4, &sw, backup_file_read_fds, total_file_fd)) {
                select_interrupted(__clib4);
                result = -1;
                break;
            }

            /* A cancellation point: leave, free the sets, then act on it. */
            if (__clib4->__thread_cancel_pending_hook != NULL && __clib4->__thread_cancel_pending_hook()) {
                cancel_pending = TRUE;
                select_interrupted(__clib4);
                result = -1;
                break;
            }

            /* Signals pthread_kill() sent this thread run here. A signal
               caught since the call began (its handler ran) ends the wait. */
            __run_thread_signals(__clib4);
            if (__clib4->__signals_caught != signals_caught) {
                select_interrupted(__clib4);
                result = -1;
                break;
            }

            result = 0;
            for (i = 0; i < total_file_fd; i++) {
                got_input = got_output = FALSE;

                fd = get_file_descriptor(__clib4, i);
                if (fd != NULL) {
                    if (file_read_fds != NULL && FD_ISSET(i, file_read_fds)) {
                        if (FLAG_IS_SET(fd->fd_Flags, FDF_READ)) {
#ifdef SOCKET_DEBUG
                            SHOWVALUE(FLAG_IS_SET(fd->fd_Flags, FDF_TERMIOS));
#endif
                            /* The tests below count a POLL descriptor, and a NON_BLOCKING
                             * one, as readable at once, if it is no console. */
                            BOOL ready_before = FLAG_IS_SET(fd->fd_Flags, FDF_POLL) ||
                                                (FLAG_IS_SET(fd->fd_Flags, FDF_NON_BLOCKING) && FLAG_IS_CLEAR(fd->fd_Flags, FDF_TERMIOS));
                            enum pipe_input pipe_state = FLAG_IS_SET(fd->fd_Flags, FDF_PIPE) ?
                                                         pipe_input_state(__clib4, fd, ready_before) : PIPE_INPUT_UNKNOWN;

                            /* A pipe made by pipe(): readable with data waiting or at
                             * (likely) end-of-file. Before, every polled pipe counted as
                             * readable at once, so poll() never waited on an empty pipe. */
                            if (pipe_state != PIPE_INPUT_UNKNOWN) {
                                if (pipe_state == PIPE_INPUT_READY || pipe_state == PIPE_INPUT_NO_WRITER)
                                    got_input = TRUE;
                            }
                            else if (is_nil_file(fd)) {
                                got_input = TRUE;
                            }
                            /* A console is asked first, also for poll() and with the
                             * NON_BLOCKING flag that stdin gets here: it is readable with a
                             * key in raw mode, and with a complete line in cooked mode. One
                             * that cannot answer counts as readable, as in read(). */
                            else if (FLAG_IS_SET(fd->fd_Flags, FDF_IS_INTERACTIVE) || FLAG_IS_SET(fd->fd_Flags, FDF_TERMIOS)) {
#ifdef SOCKET_DEBUG
                                SHOWVALUE("FLAG_IS_SET(fd->fd_Flags, FDF_IS_INTERACTIVE");
                                SHOWVALUE(i);
#endif
                                SetIoErr(0);
                                if (WaitForChar(fd->fd_File, 1) || IoErr() != 0) {
                                    got_input = TRUE;
                                }
                            }
                            /* Anything else that poll() watches, or that is NON_BLOCKING, is
                             * readable at once. */
                            else if (FLAG_IS_SET(fd->fd_Flags, FDF_POLL) || FLAG_IS_SET(fd->fd_Flags, FDF_NON_BLOCKING)) {
#ifdef SOCKET_DEBUG
                                SHOWVALUE("FLAG_IS_SET(fd->fd_Flags, FDF_POLL | FDF_NON_BLOCKING)");
                                SHOWVALUE(i);
#endif
                                got_input = TRUE;
                            } else {
#ifdef SOCKET_DEBUG
                                SHOWVALUE("FLAG_IS_SET(fd->fd_Flags, FDF_IS_INTERACTIVE");
                                SHOWVALUE(i);
#endif
                                /* POSIX: "File descriptors associated with regular files
                                   shall always select true for ready to read": a read
                                   returns at once, with data or at end-of-file. */
                                if (is_stdio_file(fd) || FLAG_IS_SET(fd->fd_Flags, FDF_CACHE_POSITION)) {
                                    got_input = TRUE;
                                } else {
                                    struct ExamineData *fib = ExamineObjectTags(EX_FileHandleInput, fd->fd_File, TAG_DONE);
                                    if (fib != NULL) {
                                        if (fib->FileSize != 0)
                                            got_input = TRUE;
                                        FreeDosObject(DOS_EXAMINEDATA, fib);
                                    }
                                }
                            }
                        }
                    }

                    if (file_write_fds != NULL && FD_ISSET(i, file_write_fds)) {
                        if (FLAG_IS_SET(fd->fd_Flags, FDF_WRITE)) {
                            int64 room = FLAG_IS_SET(fd->fd_Flags, FDF_PIPE) ? pipe_output_room(__clib4, fd) : -1;

                            assert(FLAG_IS_CLEAR(fd->fd_Flags, FDF_IS_SOCKET));
                            /* A pipe made by pipe(), with its read end here: writable
                             * while PIPE_BUF bytes still fit (as in the waiting loop) */
                            if (room < 0 || room >= PIPE_BUF)
                                got_output = TRUE;
                        }
                    }
                }
#ifdef SOCKET_DEBUG
                SHOWVALUE(got_input);
                SHOWVALUE(got_output);
#endif
                if (file_read_fds != NULL && NOT got_input) {
                    FD_CLR(i, file_read_fds);
                }

                if (file_write_fds != NULL && NOT got_output) {
                    FD_CLR(i, file_write_fds);
                }

                result += (got_input ? 1 : 0) + (got_output ? 1 : 0);
            }

            /* Check for a stop signal. */
            if (signal_mask != 0 && (SetSignal(0, 0) & signal_mask) != 0) {
                /* Remember which signal bits were set, and clear the
                   signal mask. Note that if the signal mask includes the
                   standard break signal bit, then we must not clear the
                   break signal. The ^C checking depends upon it to
                   remain set. */
                (*signal_mask_ptr) = signal_mask & SetSignal(0, signal_mask & ~__clib4->__break_signal_mask);
                break;
            }

            if (result > 0)
                break;

            /* This also ends a poll with a zero timeout after a single pass. */
            next_wait = select_next_wait(timeout, stop_when);
            if (next_wait == 0)
                break;

            /* Delay a tick to avoid busy-waiting. Placed at the end so that
             * data available on the first iteration is returned immediately.
             * A pipe of ours that gets data or loses its writer ends it early. */
            __thread_waits_again_f(__clib4, &again);
            select_waiter_wait(__clib4, &sw, backup_file_read_fds, total_file_fd, next_wait);
            ends = (BOOL) __thread_wait_f(__clib4, THREAD_WAITED);
            if (ends) {
                result = -1;
                break;
            }

            copy_fd_set(file_read_fds, backup_file_read_fds, num_file_used);
            copy_fd_set(file_write_fds, backup_file_write_fds, num_file_used);
        }
    }

    /* A signal was caught while the call ran: POSIX select() fails with
       EINTR when a signal interrupts it, also when its handler made a
       descriptor ready, as a handler that writes a byte to a pipe the call
       watches does (CPython's signal.set_wakeup_fd()). The handler runs on
       another task here, and the call could otherwise see the byte first. */
    if (result > 0 && __clib4->__signals_caught != signals_caught) {
        select_interrupted(__clib4);
        result = -1;
    }

    /* The descriptor sets remain unchanged in
     * case of error.
     */
    if (result >= 0) {
#ifdef SOCKET_DEBUG
        SHOWMSG("remapping fd_sets");
#endif
        __stdio_lock(__clib4);

        remap_descriptor_sets(__clib4, socket_read_fds, total_socket_fd, file_read_fds, total_file_fd, read_fds, num_fds);
        remap_descriptor_sets(__clib4, socket_write_fds, total_socket_fd, file_write_fds, total_file_fd, write_fds, num_fds);
        remap_descriptor_sets(__clib4, socket_except_fds, total_socket_fd, NULL, 0, except_fds, num_fds);

        __stdio_unlock(__clib4);
    }

out:

    /* Clean up temporary flags set on stdin by map_descriptor_sets.
     * FDF_NON_BLOCKING and FDF_STDIN_AS_SOCKET were only needed
     * during the select operation itself. This is done on every way
     * out, and an O_NONBLOCK that the program set itself is kept. */
    if (sets_mapped) {
        struct fd *stdin_fd = get_file_descriptor(__clib4, STDIN_FILENO);
        if (stdin_fd != NULL && FLAG_IS_SET(stdin_fd->fd_Flags, FDF_STDIN_AS_SOCKET)) {
            CLEAR_FLAG(stdin_fd->fd_Flags, FDF_STDIN_AS_SOCKET);
            if (NOT stdin_stays_non_blocking)
                CLEAR_FLAG(stdin_fd->fd_Flags, FDF_NON_BLOCKING);
        }
    }

    select_waiter_end(__clib4, &sw);

    free_fd_set(__clib4, socket_read_fds);
    free_fd_set(__clib4, socket_write_fds);
    free_fd_set(__clib4, socket_except_fds);

    free_fd_set(__clib4, file_read_fds);
    free_fd_set(__clib4, file_write_fds);

    free_fd_set(__clib4, backup_socket_read_fds);
    free_fd_set(__clib4, backup_socket_write_fds);
    free_fd_set(__clib4, backup_socket_except_fds);

    free_fd_set(__clib4, backup_file_read_fds);
    free_fd_set(__clib4, backup_file_write_fds);

    if (ends)
        __thread_wait_f(__clib4, THREAD_ENDS);
    /* A cancelled thread ends here, with nothing left allocated. */
    if (cancel_pending && __clib4->__thread_testcancel_hook != NULL)
        __clib4->__thread_testcancel_hook();

#ifdef SOCKET_DEBUG
    RETURN(result);
#endif
    return (result);
}
