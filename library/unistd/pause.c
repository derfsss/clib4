/*
 * $Id: unistd_pause.c,v 1.0 2022-03-15 08:39:45 clib4devs Exp $
*/

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

int pause(void) {
	ENTER();
    struct _clib4 *__clib4 = __CLIB4;

	__check_thread_end_f(__clib4);
	SetSignal(0, SIGBREAKF_CTRL_C | __clib4->_interrupting_alarm_signal | ( 1L << __clib4->__timer_port->mp_SigBit ) );
	uint32 signals;
	for (;;) {
		/* __SIGNAL_WAKE: a signal sent to this thread with pthread_kill().
		   It ends the wait only if a handler ran. */
		signals = Wait(SIGBREAKF_CTRL_C | __clib4->_interrupting_alarm_signal | __SIGNAL_WAKE | ( 1L << __clib4->__timer_port->mp_SigBit ));
		if ((signals & __SIGNAL_WAKE) != 0 && __deliver_thread_signals(__clib4))
			break;
		if ((signals & ~__SIGNAL_WAKE) != 0)
			break;
	}
	/* Leave a wake raise() sent the main task for its next blocking socket
	   call as it was. */
	if ((signals & __SIGNAL_WAKE) != 0 && __clib4->__signal_wake_pending &&
		(struct Task *) __clib4->self == FindTask(NULL))
		SetSignal(__SIGNAL_WAKE, __SIGNAL_WAKE);
	__check_thread_end_f(__clib4);
	if (signals & SIGBREAKF_CTRL_C) {
		SHOWMSG("Received SIGINT");
		raise(SIGINT);
	}
	if (signals & __clib4->_interrupting_alarm_signal) {
		SetSignal(__clib4->_interrupting_alarm_signal, __clib4->_interrupting_alarm_signal); // reset signal
	}
	
	__set_errno_r(__clib4, EINTR);
	
	RETURN(-1);

    return -1;
}