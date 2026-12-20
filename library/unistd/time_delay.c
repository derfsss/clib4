/*
 * $Id: unistd_time_delay.c,v 1.9 2006-04-05 08:39:45 clib4devs Exp $
*/

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

#ifndef PROTO_TIMER_H
#include <proto/timer.h>
#endif /* PROTO_TIMER_H */

/* amiga_dotimer.c is a different implementation and use a different timer.device
 * we can't use the same implementation because it pass a Unit parameter.
 * However SIGBREAKF_CTRL_C handling should be implemented in the same way
 */

extern struct TimeRequest *TimeReq;

int
__time_delay(ULONG timercmd, struct timeval *tv) {
    ENTER();
	ULONG wait_mask;
    int result = 0;
    struct _clib4 *__clib4 = __CLIB4;
    struct MsgPort *messagePort;
    struct TimeRequest *timeRequest;

    DECLARE_TIMEZONEBASE_R(__clib4);

	SetSignal(0, SIGF_SINGLE);
    messagePort = AllocSysObjectTags(ASOT_PORT,
                                     ASOPORT_AllocSig, FALSE,
                                     ASOPORT_Signal,   SIGB_SINGLE,
                                     TAG_DONE);
    if (!messagePort)
        return ENOMEM;

    timeRequest = AllocSysObjectTags(ASOT_IOREQUEST,
                                     ASOIOR_Duplicate, TimeReq,
                                     ASOIOR_Size, sizeof(struct TimeRequest),
                                     ASOIOR_ReplyPort, messagePort,
                                     TAG_END);
    if (!timeRequest) {
        FreeSysObject(ASOT_IOREQUEST, messagePort);
        return ENOMEM;
    }

    timeRequest->Request.io_Command = timercmd;
    timeRequest->Time.Seconds = tv->tv_sec;
    timeRequest->Time.Microseconds = tv->tv_usec;

    SHOWMSG("Send IO Request");
	SendIO((struct IORequest *) timeRequest);

    /* __SIGNAL_WAKE: a signal sent to this thread with pthread_kill() */
    wait_mask = __clib4->_interrupting_alarm_signal | SIGBREAKF_CTRL_C | __SIGNAL_WAKE | ( 1L << messagePort->mp_SigBit );

    /* Wait for signals */
    SHOWMSG("Waiting for signal");
    BOOL interrupted = FALSE;
    uint32 signals;
    for (;;) {
        signals = Wait(wait_mask);
        /* A handler that ran ends the sleep with EINTR. A wake with no
           signal pending, or one that is ignored or blocked, does not. */
        if ((signals & __SIGNAL_WAKE) != 0 && __deliver_thread_signals(__clib4))
            interrupted = TRUE;
        if (interrupted || (signals & ~__SIGNAL_WAKE) != 0)
            break;
    }
    /* Leave a wake raise() sent the main task for its next blocking socket
       call (__signal_wake_pending) as it was. */
    if ((signals & __SIGNAL_WAKE) != 0 && __clib4->__signal_wake_pending &&
        (struct Task *) __clib4->self == FindTask(NULL))
        SetSignal(__SIGNAL_WAKE, __SIGNAL_WAKE);

    if (interrupted) {
        if (!CheckIO((struct IORequest *) timeRequest))
            AbortIO((struct IORequest *) timeRequest);
        WaitIO((struct IORequest *) timeRequest);
        __set_errno_r(__clib4, EINTR);
        result = EINTR;
        /* Keep a break or an alarm that came with it for __check_abort_f()
           and the next sleep. */
        SetSignal(signals & (SIGBREAKF_CTRL_C | __clib4->_interrupting_alarm_signal),
                  signals & (SIGBREAKF_CTRL_C | __clib4->_interrupting_alarm_signal));
    }
    else if (signals & SIGBREAKF_CTRL_C || signals & __clib4->_interrupting_alarm_signal) {
        if (!CheckIO((struct IORequest *) timeRequest)) {
	        /* If request is incomplete... */
        	AbortIO((struct IORequest *) timeRequest);  /* break it */
        }
        WaitIO((struct IORequest *) timeRequest);
        if (signals & __clib4->_interrupting_alarm_signal) {
            SHOWMSG("Received __clib4->_interrupting_alarm_signal");
            /* Return EINTR since the request has been interrupted by alarm */
            __set_errno_r(__clib4, EINTR);
            result = EINTR;
            SetSignal(__clib4->_interrupting_alarm_signal, __clib4->_interrupting_alarm_signal); // reset signal
        } else {
            SHOWMSG("Received SIGBREAKF_CTRL_C. Reset it to set state");
            /* Reset SIGBREAKF_CTRL_C to set state since __check_abort can
             * break the execution
             */
            SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);
        }
    }

    SHOWVALUE(timeRequest->Time.Seconds);
    SHOWVALUE(timeRequest->Time.Microseconds);
    tv->tv_sec = timeRequest->Time.Seconds;
    tv->tv_usec = timeRequest->Time.Microseconds;

    FreeSysObject(ASOT_IOREQUEST, timeRequest);
    FreeSysObject(ASOT_PORT, messagePort);

    __check_thread_end_f(__clib4);

    RETURN(result);
    return result;
}
