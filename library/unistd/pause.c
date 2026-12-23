/*
 * $Id: unistd_pause.c,v 1.0 2022-03-15 08:39:45 clib4devs Exp $
*/

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

int pause(void) {
	ENTER();
    struct _clib4 *__clib4 = __CLIB4;
	/* kill() from another program rings kill_wake: a signal that runs a
	   handler ends the wait, an ignored or blocked one does not */
	uint32 kill_wake = __kill_wake_mask(__clib4);
	uint32 wait_mask = SIGBREAKF_CTRL_C | __clib4->_interrupting_alarm_signal | ( 1L << __clib4->__timer_port->mp_SigBit ) | kill_wake;
	uint32 signals;

	SetSignal(0, wait_mask);
	__alarm_wait_begin(__clib4);
	signals = 0;
	/* After the clear, so that a request whose break came just before it is
	   not lost: the end of this thread while the program exits, or exit()
	   on another thread or in a SIGALRM handler */
	__check_thread_end_f(__clib4, TRUE);
	__testcancel_f(__clib4);
	if (__clib4->__exit_requested && (struct Task *) __clib4->self == FindTask(NULL)) {
		__clib4->__exit_requested = FALSE;
		_exit(__clib4->__exit_value);
	}
	for (;;) {
		/* Also one that came before the bit was cleared */
		if (__kill_deliver(__clib4, 0, TRUE))
			break;

		/* __SIGNAL_WAKE: a signal sent to this thread with pthread_kill().
		   It ends the wait only if a handler ran. */
		signals = Wait(wait_mask | __SIGNAL_WAKE);
		__check_thread_end_f(__clib4, TRUE);
		__testcancel_f(__clib4);
		if ((signals & __SIGNAL_WAKE) != 0 && __deliver_thread_signals(__clib4))
			break;
		if (signals & SIGBREAKF_CTRL_C) {
			/* exit() on another thread, or in a SIGALRM handler (on the timer
			   process): leave with its value, not as a ^C break */
			if (__clib4->__exit_requested && (struct Task *) __clib4->self == FindTask(NULL)) {
				__clib4->__exit_requested = FALSE;
				_exit(__clib4->__exit_value);
			}
			SHOWMSG("Received SIGINT");
			raise(SIGINT);
			break;
		}
		if (signals & ~(kill_wake | __SIGNAL_WAKE)) {
			/* In a thread, a signal that is not SIGALRM: a cancel while
			   cancellation is disabled does not end the wait */
			if (__alarm_wake(__clib4) == __ALARM_WAKE_NONE)
				continue;
			/* A SIGALRM: a kill() that came with it is raised too */
			__kill_deliver(__clib4, 0, TRUE);
			break;
		}
	}
	/* Leave a wake raise() sent the main task for its next blocking socket
	   call as it was. */
	if ((signals & __SIGNAL_WAKE) != 0 && __clib4->__signal_wake_pending &&
		(struct Task *) __clib4->self == FindTask(NULL))
		SetSignal(__SIGNAL_WAKE, __SIGNAL_WAKE);
	/* Wait() has cleared _interrupting_alarm_signal: setting it again here would
	   end the next sleep() or usleep() at once */

	__set_errno_r(__clib4, EINTR);
	
	RETURN(-1);

    return -1;
}
