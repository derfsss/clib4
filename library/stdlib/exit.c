/*
 * $Id: stdlib_exit.c,v 1.6 2006-01-08 12:04:25 clib4devs Exp $
*/

#ifndef _STDLIB_HEADERS_H
#include "stdlib_headers.h"
#endif /* _STDLIB_HEADERS_H */

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

#include "pthread/common.h"

void
_exit(int return_code) {
    struct _clib4 *__clib4 = __CLIB4;

    ENTER();
    SHOWVALUE(return_code);

    /*  If we have timer running tasks for this thread, stop them before raise SIGINT  */
    if (!IsMinListEmpty(&__clib4->tmr_real_list)) {
        /* In a SIGALRM handler, on the timer process: asks the main process
           to leave and goes back to the timer's loop (does not return) */
        __itimer_exit_from_handler(__clib4, return_code);
        /* Block SIGALRM signal from raise */
        sigblock(SIGALRM);
        /* Kill itimer for current thread */
        killitimer();
    }

    /* The main process gets here by itself (main() returned, or it called
       exit()) while an exit() from a thread or from a SIGALRM handler is
       still pending: it was busy, with no call that acts on the request.
       That exit() came first, so the process ends with its value. This
       comes after killitimer(), which waits for a handler still running:
       an exit() in that handler is the one that came first too. Taking the
       request here also keeps the path below, which flushes the files and
       so passes __check_abort_f(), from leaving a second time from inside
       itself. */
    if (__clib4->__exit_requested && (struct Task *) __clib4->self == FindTask(NULL)) {
        __clib4->__exit_requested = FALSE;
        return_code = __clib4->__exit_value;
    }

    D(("%d %d\n", __clib4->processId, GetPID(NULL, GPID_PROCESS)));
    if (__clib4->processId != (pid_t) GetPID(NULL, GPID_PROCESS)) {
        SHOWMSG("NOT IN MAIN TASK");
        /* The main process is already leaving and ending the other threads
         * (struct _clib4's __end_thread_at_exit): the process ends with
         * the main process's exit value, so this thread only ends. Asking
         * the main process to leave again would send it through its exit
         * path a second time, after that path has finished. The hook
         * returns for a thread that is already ending (exit() in one of its
         * cleanup handlers) and for a task that is not a pthread; those go
         * on below as before. */
        if (__clib4->__end_thread_at_exit != NULL)
            __clib4->__end_thread_at_exit();

        /* We are NOT in the main task, and the process ends as a whole
         * (POSIX: _exit() terminates the process, whichever thread calls
         * it). Its stack and exit point belong to the main process, so the
         * main process is asked to leave through its own exit path at its
         * next __check_abort_f() or pthread_join(), and woken. */
        __clib4->__exit_value = return_code;
        __clib4->__exit_requested = TRUE;

        /* With libpthread, the hook wakes the main thread it recorded and
         * ends this thread as a pthread, so a pthread_join() waiting for it
         * returns and the exit-time join of every thread does not wait for
         * it forever. The main process may already be in that join: the
         * hook stays set until every thread has ended, since the join
         * cannot finish before this one does. The hook returns for a task
         * that is not a pthread. Without libpthread the main process is
         * woken here. */
        if (__clib4->__thread_exit_hook != NULL)
            __clib4->__thread_exit_hook();
        else if (__clib4->self != NULL)
            Signal((struct Task *) __clib4->self, SIGBREAKF_CTRL_C);

        RemTask(NULL);
        LEAVE();
        __builtin_unreachable();
    }
    else {
        SHOWMSG("IN MAIN TASK");
        __clib4->__exit_value = return_code;

        /* The process ends with return_code: no ^C acts on it from here
           on. An exit() or _exit() on another thread wakes this process with
           a ^C, and a wait that took the break may have sent it again; the
           flush below passes __check_abort_f(), where that break would run
           SIGINT's default action, end the process with EXIT_FAILURE and run
           the atexit() functions after all. */
        __clib4->__check_abort_enabled = FALSE;
        SetSignal(0, SIGBREAKF_CTRL_C);

        /* Dump all currently unwritten data, especially to the console. */
        __flush_all_files(__clib4, -1);

        LEAVE();

        if (__clib4->__exit_jmp_buf_valid) {
            longjmp(__clib4->__exit_jmp_buf, 1);
            __builtin_unreachable();
        }
        else {
            /* jmp_buf was never initialized; safely terminate the task */
        }
    }
}

/* The C99 version of _exit(). */
void
_Exit(int return_code) {
    _exit(return_code);
}

void
exit(int return_code) {
    __exit_trap_trigger();
    _exit(return_code);
}
