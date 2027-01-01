/*
 * $Id: stdlib_protos.h,v 1.18 2010-10-20 13:50:17 clib4devs Exp $
*/

#ifndef _STDLIB_PROTOS_H
#define _STDLIB_PROTOS_H

#ifndef EXEC_TASKS_H
#include <exec/tasks.h>
#endif /* EXEC_TASKS_H */

#ifndef _STDDEF_H
#include <stddef.h>
#endif /* _STDDEF_H */

#ifndef _STDLIB_MEMORY_H
#include "stdlib_memory.h"
#endif /* _STDLIB_MEMORY_H */

#ifndef PROTO_DOS_H
#include <proto/dos.h>
#endif /* PROTO_DOS_H */

#ifndef PROTO_EXEC_H
#include <proto/exec.h>
#endif /* PROTO_EXEC_H */

#ifndef _DEBUG_H
#include "debug/debug.h"
#endif /* _DEBUG_H */

#include <dos.h>

extern int __timezone_init(void);
extern void __timezone_exit(void);

/* stdlib_atexit.c */
extern void __exit_trap_trigger(void);

/* stdlib_showerror.c */
extern void __show_error(const char *message);

/* stdlib_get_sp.c/stdlib_get_sp.s/stdlib_get_sp.asm */
extern void *__get_sp(void);

/* stdlib_wildcard_expand.c */
extern int __wildcard_quote_parameter(unsigned int parameter);
extern int __wildcard_expand_init(void);

/* stdlib_exit.c */
extern void _exit(int return_code);

extern BOOL reent_init(struct _clib4 *__clib4, BOOL fallback);
extern void reent_exit(struct _clib4 *__clib4);

/* signal_checkabort.c */
extern int32 _start(STRPTR argstring, int32 arglen, struct ExecBase *sysbase);

extern void __abort(void);

/* stdlib_assertion_failure.c */
extern void __assertion_failure(const char *file_name, int line_number, const char *expression);

/* stdlib_set_process_window.c */
extern APTR __set_process_window(APTR new_window_pointer);

/* stdlib_set_errno.c */
extern void __set_errno(int new_errno);
extern void __set_errno_r(struct _clib4 *__clibt4, int new_errno);

/* stdlib_get_errno.c */
extern int __get_errno(void);

/* debug/backtrace_symbols.c */
extern int __backtrace_line(void *address, char *line, size_t size);

/* stdlib_semaphore.c */
extern struct SignalSemaphore *__create_semaphore(void);
extern void __delete_semaphore(struct SignalSemaphore *semaphore);
extern APTR __create_mutex(void);
extern APTR __create_recursive_mutex(void);
extern void __delete_mutex(APTR mutex);

/* random functions */
extern void *savestate(void);
extern void loadstate(uint32_t *state);

extern void __srandom(unsigned seed);
extern void *__malloc_r(struct _clib4 *__clib4, size_t size);
extern void *__malloc_aligned_r(struct _clib4 *__clib4, size_t size, int32_t alignment);
extern void *__calloc_r(struct _clib4 *__clib4, size_t num_elements, size_t element_size);
extern size_t __malloc_usable_size_r(struct _clib4 *__clib4, const void *ptr);

extern uint32_t lcg31(uint32_t x);
extern uint64_t lcg64(uint64_t x);

extern char *__randname(char *template);

extern int *__h_errno_r(struct _clib4 *__clib4);
extern int *__errno_r(struct _clib4 *__clib4);

#define errno_r (*__errno_r(__clib4))
extern int *__errno_r(struct _clib4 *__clib4);
#define h_errno_r (*__h_errno_r(__clib4))
extern int *__h_errno_r(struct _clib4 *__clib4);

extern struct DOSIFace *IDOS;
extern struct ExecIFace *IExec;
extern struct MMUIFace  *__IMMU; /* cached MMU interface from libInit */

/* ARM is built with -Os, where a plain C99 inline is not always inlined, and the call then
 * needs an external definition that nothing provides. static makes each use local. */
#if defined(__arm__) || defined(__aarch64__) || \
	(defined(__GNUC__) && __GNUC__ == 8)
#define CLIB4_INLINE static inline
#else
#define CLIB4_INLINE inline
#endif

/* kill.c: raise the signals kill() left pending that are not in keep and
 * not blocked; TRUE when one has a handler (run only if run_handlers) */
extern BOOL __kill_deliver(struct _clib4 *__clib4, uint32 keep, BOOL run_handlers);

/* The signal kill() from another program rings, for a wait on the main
 * process (another thread does not own that bit) */
static inline uint32
__kill_wake_mask(struct _clib4 *__clib4) {
	return ((struct Task *)__clib4->self == (IExec->FindTask)(NULL)) ? __clib4->__kill_wake_signal : 0;
}

/* Faster __check_abort version used when __clib4 is available in the caller function */
CLIB4_INLINE void
__check_abort_f(struct _clib4 *__clib4) {
	/* Another thread ended the process (_exit() on a pthread): the main
	 * process leaves through its own exit path with that thread's value.
	 * Not gated by __check_abort_enabled, which abort() clears. */
	if (__clib4->__exit_requested &&
		(struct Task *)__clib4->self == (IExec->FindTask)(NULL)) {
		/* Taken once: the exit path itself calls in here and joins. */
		__clib4->__exit_requested = FALSE;
		_exit(__clib4->__exit_value);
	}
	/* Signals sent by kill() from another process (see kill.c) */
	if (__clib4->__kill_pending != 0 &&
		(struct Task *)__clib4->self == (IExec->FindTask)(NULL)) {
		uint32 pending = __atomic_exchange_n(&__clib4->__kill_pending, 0, __ATOMIC_SEQ_CST);
		int sig;

		/* Bit sig, as sigmask() sets it */
		for (sig = 1; sig < 32 && pending != 0; sig++) {
			if (pending & (1U << sig)) {
				pending &= ~(1U << sig);
				raise(sig);
			}
		}
	}
	if (__clib4->__check_abort_enabled &&
		(IDOS->CheckSignal)(__clib4->__break_signal_mask)) {
		/* If we aren't on the main thread, skip it because checking it on ITIMER_TASK etc can run into a deadlock */
		if( (struct Task *)__clib4->self == (IExec->FindTask)(NULL) ) {
			SHOWMSG("Raise SIGINT");
			raise(SIGINT);
		}
		else {
			SHOWMSG("Signal CTRL-C to main Process");
			(IExec->Signal)((struct Task *)__clib4->self, SIGBREAKF_CTRL_C);
		}
	}
}

/* What struct _clib4's __thread_wait_hook is told or asked by the calling
 * thread. It does nothing and answers FALSE for the main thread, a task that
 * libpthread did not start and a thread that is already ending.
 *
 * exit() ends the threads that its cancel did not end when all of them wait
 * in the library at the same time: then none is left that could still do
 * something. They are woken with SIGBREAKF_CTRL_C, and only then, so a wait
 * that is not the end of its thread is never cut short. */
#define THREAD_WAITS   0    /* begins to wait */
#define THREAD_WAITED  1    /* waits no more: TRUE if the thread is to end */
#define THREAD_ENDS    2    /* ends the thread, does not return: after THREAD_WAITED said so */
#define THREAD_EXITS   3    /* called exit(): while the main thread does as well, does not return */
#define THREAD_LEFT    4    /* is it one that the exit has not ended so far? */
#define THREAD_CANCELLED 5  /* was it cancelled, with the signal that SIGALRM has too? */
#define THREAD_EXIT_CANCEL 6 /* was it the exit that cancelled it? */
#define THREAD_WAITS_ON 7    /* the next THREAD_WAITS goes on with the wait before it */

CLIB4_INLINE int
__thread_wait_f(struct _clib4 *__clib4, int op) {
	int (*hook)(int) = __clib4->__thread_wait_hook;

	return (hook != NULL && (struct Task *)__clib4->self != (IExec->FindTask)(NULL)) ? hook(op) : FALSE;
}

/* THREAD_WAITS in a call that waits a short time again and again. *again is
 * FALSE before the first time. */
CLIB4_INLINE void
__thread_waits_again_f(struct _clib4 *__clib4, BOOL *again) {
	if (*again)
		__thread_wait_f(__clib4, THREAD_WAITS_ON);
	*again = TRUE;
	__thread_wait_f(__clib4, THREAD_WAITS);
}

/* At the end of a call that waited, where it holds nothing any more, and
 * before __check_abort_f(), which would pass the break to the main thread. */
CLIB4_INLINE void
__thread_waited_f(struct _clib4 *__clib4) {
	if (__thread_wait_f(__clib4, THREAD_WAITED))
		__thread_wait_f(__clib4, THREAD_ENDS);
}

/* A signal handler that runs on another task (SIGALRM is raised by the
 * interval timer's task) wakes the main task with this signal. It is part of
 * the TCP/IP stack's break mask, so a blocking socket call of the main task
 * then fails with EINTR, as POSIX requires for a caught signal. */
#define __SIGNAL_WAKE SIGBREAKF_CTRL_E

/* Set in local_signals_blocked while a handler runs on a task that is not the
 * main task. No signal has the number 0, so its bit is free there. A handler
 * may save errno on entry and put it back on return, as POSIX advises: a call
 * of the main task that is about to fail with EINTR because of that signal
 * waits for the bit to clear first, so that the handler does not put the old
 * errno over EINTR. Two such handlers at the same moment on two tasks share
 * the bit. */
#define __SIGNAL_HANDLER_RUNS 1

/* Called by the main task's blocking socket calls before they wait: a wake
 * left over from a signal whose handler ran while no such call was waiting
 * is dropped, so it does not interrupt a later call. */
CLIB4_INLINE void
__clear_signal_wake_f(struct _clib4 *__clib4) {
	if (__clib4->__signal_wake_pending &&
		(struct Task *)__clib4->self == (IExec->FindTask)(NULL)) {
		__clib4->__signal_wake_pending = 0;
		(IExec->SetSignal)(0, __SIGNAL_WAKE);
	}
}

/* TRUE if a signal handler has woken the main task since the last
 * __clear_signal_wake_f(); the wake is consumed. */
CLIB4_INLINE BOOL
__take_signal_wake_f(struct _clib4 *__clib4) {
	if (__clib4->__signal_wake_pending &&
		(struct Task *)__clib4->self == (IExec->FindTask)(NULL)) {
		__clib4->__signal_wake_pending = 0;
		(IExec->SetSignal)(0, __SIGNAL_WAKE);
		return TRUE;
	}
	return FALSE;
}

/* Does the calling thread have a cancellation pending that it would act on in
 * a sleep, pause(), a message queue call or a pipe read? The exit's own cancel
 * does not count: the thread may hold a semaphore of the program that another
 * one waits for, and is to let go of it after the call. A wait that the cancel
 * signal wakes returns early for it (__alarm_wake()). A thread that waits
 * again is ended by the exit once all of them wait. */
CLIB4_INLINE BOOL
__cancel_pending_f(struct _clib4 *__clib4) {
	return (BOOL)(__clib4->__thread_cancel_pending_hook != NULL &&
		__clib4->__thread_cancel_pending_hook() != 0 &&
		!__thread_wait_f(__clib4, THREAD_EXIT_CANCEL));
}

/* A cancellation point: ends the calling thread if a cancellation is pending
 * that it would act on. Called with no lock held and nothing left to free. */
CLIB4_INLINE void
__testcancel_f(struct _clib4 *__clib4) {
	if (__cancel_pending_f(__clib4) && __clib4->__thread_testcancel_hook != NULL)
		__clib4->__thread_testcancel_hook();
}

/* time/setitimer.c: the waits that SIGALRM interrupts */
#define __ALARM_WAKE_NONE   0 /* nothing for this task: wait on */
#define __ALARM_WAKE_ALARM  1 /* SIGALRM was raised */
#define __ALARM_WAKE_CANCEL 2 /* pthread_cancel() */
extern void __alarm_wait_begin(struct _clib4 *__clib4);
extern int __alarm_wake(struct _clib4 *__clib4);

/* The signal mask of the calling task: its own for a thread that
 * pthread_create() made, the process' (__signals_blocked) for the main
 * thread and any other task. */
CLIB4_INLINE int *
__current_sigmask_f(struct _clib4 *__clib4) {
	int *mask = NULL;

	if (__clib4->__thread_sigmask_hook != NULL)
		mask = __clib4->__thread_sigmask_hook();

	return mask != NULL ? mask : &__clib4->__signals_blocked;
}

/* posix/raise.c */
extern int __raise_r(struct _clib4 *__clib4, int sig, BOOL wake_main, BOOL *handled);

/* posix/thread_signals.c: run the signals pthread_kill() has sent to the
 * calling thread. */
#define __THREAD_SIGNALS_NONE    0 /* none was pending */
#define __THREAD_SIGNALS_IGNORED 1 /* some ran, but no handler */
#define __THREAD_SIGNALS_HANDLED 2 /* a handler of the program ran */
extern int __run_thread_signals(struct _clib4 *__clib4);
extern BOOL __deliver_thread_signals(struct _clib4 *__clib4);
extern BOOL __restart_after_thread_signals(struct _clib4 *__clib4, int result);
extern BOOL __interrupted_by_signal(struct _clib4 *__clib4);

CLIB4_INLINE void
__check_abort(void) {
    struct _clib4 *__clib4 = __CLIB4;

	__check_abort_f(__clib4);	
}

#endif /* _STDLIB_PROTOS_H */
