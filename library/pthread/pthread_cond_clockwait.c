/*
	$Id: pthread_cond_clockwait.c,v 1.00 2025-11-02 12:09:49 clib4devs Exp $
*/

#ifndef _TIME_HEADERS_H
#include "time_headers.h"
#endif /* _TIME_HEADERS_H */

#include "common.h"
#include "pthread.h"

int
pthread_cond_clockwait(pthread_cond_t *cond, pthread_mutex_t *mutex, clockid_t clock_id, const struct timespec *abstime) {
	if (cond == NULL || mutex == NULL || abstime == NULL)
		return EINVAL;

	if (clock_id != CLOCK_REALTIME && clock_id != CLOCK_MONOTONIC)
		return EINVAL;

	/* The clock is this wait's only: the condition's own stays as it is for
	 * the other threads waiting on it. */
	return _pthread_cond_timedwait_wake(cond, mutex, clock_id, abstime, FALSE, SIGBREAKF_CTRL_C, NULL);
}