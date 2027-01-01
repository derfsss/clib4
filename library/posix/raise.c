/*
 * $Id: signal_raise.c,v 1.11 2023-09-12 12:04:24 clib4devs Exp $
*/

#ifndef _SIGNAL_HEADERS_H
#include "signal_headers.h"
#endif /* _SIGNAL_HEADERS_H */

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

#include "pthread/common.h"

/* Whether the default action of sig ends the program. POSIX <signal.h>:
 * every signal ends it (T, A), except those ignored by default (SIGCHLD,
 * SIGURG, SIGWINCH, SIGCONT; SIGIO too, as on the BSDs, whose numbering
 * this follows) and the stop signals, which AmigaOS cannot stop a program
 * for. SIGINT, SIGTERM, SIGKILL and SIGALRM have their own paths. */
static BOOL
default_action_ends(int sig) {
    switch (sig) {
        case SIGCHLD:
        case SIGURG:
        case SIGWINCH:
        case SIGCONT:
        case SIGIO:
        case SIGSTOP:
        case SIGTSTP:
        case SIGTTIN:
        case SIGTTOU:
            return FALSE;
        default:
            return TRUE;
    }
}

int
raise(int sig) {
    return __raise_r(__CLIB4, sig, TRUE, NULL);
}

/* raise() on the calling task. wake_main is FALSE for a signal sent to this
 * thread alone (pthread_kill()): its handler must not make a blocking call
 * of the main task fail. *handled, if given, is set to TRUE when a handler
 * of the program ran. */
int
__raise_r(struct _clib4 *__clib4, int sig, BOOL wake_main, BOOL *handled) {
    ENTER();

    int result = ERROR;
    SHOWVALUE(sig);

    if (handled != NULL)
        *handled = FALSE;

    /* This has to be a well-known and supported signal. 0 is a valid signal*/
    if (sig < 0 || sig >= NSIG) {
        SHOWMSG("unknown signal number");

        __set_errno_r(__clib4, EINVAL);
        goto out;
    }

    /* If sig is 0 just set result to OK and go out */
    if (sig == 0) {
        result = OK;
        goto out;
    }

    /* Can we deliver the signal? */
    if ((FLAG_IS_CLEAR(*__current_sigmask_f(__clib4), sigmask(sig)) && FLAG_IS_CLEAR(__clib4->local_signals_blocked, sigmask(sig))) || sig == SIGKILL) {
        signal_handler_t handler;

        /* This delivery is the signal's delivery: signals do not queue, so
           a raise of it that was left pending while it was blocked (an
           earlier sigprocmask() block) is used up here, and a raise left
           pending while its handler runs is delivered after the handler. */
        __atomic_fetch_and(&__clib4->local_raised_signals_blocked, ~sigmask(sig), __ATOMIC_SEQ_CST);

        /* Which handler is installed for this signal? */
        handler = __clib4->__signal_handler_table[sig - SIGHUP];

        /* Should we ignore this signal? */
        if (handler != SIG_IGN) {
            /* Block delivery of this signal to prevent recursion. */
            SHOWMSG("Blocking signal if it isn't a kill signal");
            /* Atomic: a SIGALRM handler runs on the timer process, maybe
               on another core, while this one raises another signal. Not
               for a handler installed by sigaction() with SA_NODEFER: POSIX
               does not block its signal while it runs, so that it can raise
               it again and have it delivered at once, nested (CPython's
               faulthandler chains to the previous handler so). */
            if (sig != SIGINT && sig != SIGTERM && sig != SIGKILL &&
                !(__clib4->action_array[sig].sa_handler != NULL &&
                  (__clib4->action_array[sig].sa_flags & SA_NODEFER) != 0))
                __atomic_fetch_or(&__clib4->local_signals_blocked, sigmask(sig), __ATOMIC_SEQ_CST);

            /* The default behaviour is to drop into abort(), or do something very much like it. */
            if (handler == SIG_DFL) {
                SHOWMSG("this is the default handler");

                if (sig == SIGINT || sig == SIGTERM || sig == SIGKILL) {
                    __set_errno_r(__clib4, EINTR);
                    /* End the timer of this thread, if it has one */
                    killitimer();

                    char break_string[80];

                    /* Turn off ^C checking for good. */
                    __clib4->__check_abort_enabled = FALSE;

                    Fault(ERROR_BREAK, NULL, break_string, (LONG) sizeof(break_string));

                    __print_termination_message(break_string);

                    SHOWMSG("bye, bye...");

                    /* Run the functions registered with atexit() before terminating.
                       The list is emptied as it is processed, so it is safe if
                       abort() already ran it. */
                    __exit_trap_trigger();

                    /* The message is out: end as __abort() does, without
                       its message. */
                    _exit(EXIT_FAILURE);
                }
                /* If we have a SIGALRM without associated handler send the _interrupting_alarm_signal */
                else if (sig == SIGALRM) {
                    /* SIGALRM is not blocked here: that would keep every later
                       alarm() and setitimer() from reaching the program.
                       Since we got a signal we interrrupt every sleep function like nanosleep.
                       The fallback context has no task and no alarm signal. */
                    if (__clib4->self != NULL && __clib4->_interrupting_alarm_signal != 0)
                        Signal((struct Task *) __clib4->self, __clib4->_interrupting_alarm_signal);
                }
                /* The program ends abnormally, as abort() ends it: no atexit()
                   function runs. A handler that put back SIG_DFL and raised the
                   signal again (as CPython's faulthandler does) ends it here. */
                else if (default_action_ends(sig)) {
                    killitimer();
                    __abort();
                }
            }
            else if (handler == SIG_ERR) {
                __set_errno_r(__clib4, EINVAL);
                result = ERROR;
                goto out;
            }
            else {
                if (*handler != NULL) {
                    /* Read before the call: SA_RESETHAND clears the action */
                    BOOL restart = (__clib4->action_array[sig].sa_flags & SA_RESTART) != 0;

                    /* On another task than the main one: see __SIGNAL_HANDLER_RUNS.
                       A handler that interrupts such a handler leaves the mark
                       to the outer one. Marked before the signal is counted:
                       who sees the count also sees the mark. */
                    BOOL marks = __clib4->self != NULL && (struct Task *) __clib4->self != FindTask(NULL) &&
                                 (__atomic_fetch_or(&__clib4->local_signals_blocked, __SIGNAL_HANDLER_RUNS, __ATOMIC_SEQ_CST) &
                                  __SIGNAL_HANDLER_RUNS) == 0;

                    /* Counted before the handler runs: a wait on another
                       task that sees what the handler did (a byte it wrote
                       to a pipe that select() watches) also sees that a
                       signal was caught, and ends with EINTR. */
                    __atomic_fetch_add(&__clib4->__signals_caught, 1, __ATOMIC_SEQ_CST);

                    SHOWMSG("Calling the handler");
                    (*handler)(sig);
                    if (marks)
                        __atomic_fetch_and(&__clib4->local_signals_blocked, ~__SIGNAL_HANDLER_RUNS, __ATOMIC_SEQ_CST);
                    if (!restart)
                        __clib4->__signals_interrupting++;

                    if (handled != NULL)
                        *handled = TRUE;

                    /* When the handler ran on another task, the main task
                       may be blocked in the TCP/IP stack: wake it so that
                       the call fails with EINTR (see __SIGNAL_WAKE). */
                    if (wake_main && __clib4->self != NULL && (struct Task *) __clib4->self != FindTask(NULL)) {
                        __clib4->__signal_wake_pending = 1;
                        Signal((struct Task *) __clib4->self, __SIGNAL_WAKE);
                    }

                    /* The handler returned: what was going on carries on, so a read that
                       then succeeds leaves errno alone. */
                    if (sig == SIGINT || sig == SIGTERM || sig == SIGKILL)
                        SetSignal(0, SIGBREAKF_CTRL_C);

                    SHOWMSG("done.");
                }
            }

            /* Unblock signal delivery again. */
            SHOWMSG("Unblocking signal");
            __atomic_fetch_and(&__clib4->local_signals_blocked, ~sigmask(sig), __ATOMIC_SEQ_CST);

            /* The handler raised the signal again while it was blocked, so
               it was left pending: POSIX delivers it now that the handler has
               returned and it is unblocked. A handler that puts back SIG_DFL
               and raises its signal (CPython's faulthandler) ends the program
               here. */
            if (FLAG_IS_CLEAR(*__current_sigmask_f(__clib4), sigmask(sig)) &&
                (__atomic_fetch_and(&__clib4->local_raised_signals_blocked, ~sigmask(sig), __ATOMIC_SEQ_CST) & sigmask(sig)) != 0)
                __raise_r(__clib4, sig, wake_main, NULL);
        }
        else {
            if (sig == SIGINT || sig == SIGTERM || sig == SIGKILL) {
                // Reset the signal bit cleared by __check_abort()
                SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);
            }
        }
    } else {
        SHOWMSG("that signal is blocked, remeber that signal was blocked, for sigwaitinfo" );
		__atomic_fetch_or(&__clib4->local_raised_signals_blocked, sigmask(sig), __ATOMIC_SEQ_CST);
		/* A thread in sigtimedwait() for it takes it now */
		__sigwait_ring(__clib4, sig);
    }

    result = OK;

out:

    RETURN(result);
    return (result);
}
