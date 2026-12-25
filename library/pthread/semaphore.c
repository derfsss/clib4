/*
	Copyright (C) 2015 Szilard Biro
	Copyright (C) 2018 Harry Sintonen

	This software is provided 'as-is', without any express or implied
	warranty.	In no event will the authors be held liable for any damages
	arising from the use of this software.

	Permission is granted to anyone to use this software for any purpose,
	including commercial applications, and to alter it and redistribute it
	freely, subject to the following restrictions:

	1. The origin of this software must not be misrepresented; you must not
		 claim that you wrote the original software. If you use this software
		 in a product, an acknowledgment in the product documentation would be
		 appreciated but is not required.
	2. Altered source versions must be plainly marked as such, and must not be
		 misrepresented as being the original software.
	3. This notice may not be removed or altered from any source distribution.
*/

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

#include <errno.h>
#include <stdarg.h>

#include "common.h"
#include "semaphore.h"

/* A named semaphore. sem_open() hands out a pointer to the sem_t at its
   start; the rest is private bookkeeping, so that sem_unlink() can leave
   the semaphore to those who still have it open. */
struct named_semaphore {
    sem_t sem;
    int open_count;     /* sem_open() calls not yet matched by sem_close() */
    BOOL unlinked;      /* name removed; freed by the last sem_close() */
};

/* Named semaphores that still have a name, and those unlinked while still
   open. Both are guarded by sema_sem. */
static struct List semaphores;
static struct List unlinked_semaphores;
static struct SignalSemaphore sema_sem;
static pthread_once_t once_control = PTHREAD_ONCE_INIT;

static void _Init_Semaphore(void) {
    InitSemaphore(&sema_sem);
    NEWLIST(&semaphores);
    NEWLIST(&unlinked_semaphores);
}

/* Is sem in list? */
static BOOL
in_list(struct List *list, const sem_t *sem) {
    struct _Node *node;

    for (node = (struct _Node *) list->lh_Head;
         node->ln_Succ != NULL;
         node = node->ln_Succ) {
        if (node == &sem->node)
            return TRUE;
    }

    return FALSE;
}

/* Free a named semaphore nobody has open any more. */
static void
free_named_semaphore(struct named_semaphore *named) {
    pthread_mutex_destroy(&named->sem.lock);
    pthread_cond_destroy(&named->sem.count_nonzero);
    free(named);
}

/* Find a named semaphore. sem_t's node is not an exec struct Node (its
   ln_Name is at a different offset), so exec's FindName() cannot be used;
   only ln_Succ and ln_Pred, which AddTail() and Remove() use, match. */
static sem_t *
find_semaphore(const char *name) {
    struct _Node *node;

    for (node = (struct _Node *) semaphores.lh_Head;
         node->ln_Succ != NULL;
         node = node->ln_Succ) {
        if (strcmp(node->ln_Name, name) == 0)
            return (sem_t *) node;
    }

    return NULL;
}

sem_t *
sem_open(const char *name, int oflag, ...) {
    struct named_semaphore *named;
    sem_t *sem;
    unsigned int value = 0;

    /* The mode and the initial value follow oflag only with O_CREAT. The
     * mode is not used. */
    if (oflag & O_CREAT) {
        va_list ap;

        va_start(ap, oflag);
        (void) va_arg(ap, mode_t);
        value = va_arg(ap, unsigned int);
        va_end(ap);
    }

    pthread_once(&once_control, _Init_Semaphore);

    if (name == NULL) {
        errno = EINVAL;
        return SEM_FAILED;
    }

    ObtainSemaphore(&sema_sem);
    sem = find_semaphore(name);
    if (sem != NULL) {
        if ((oflag & (O_CREAT | O_EXCL)) == (O_CREAT | O_EXCL)) {
            ReleaseSemaphore(&sema_sem);
            errno = EEXIST;
            return SEM_FAILED;
        }
    } else {
        if (!(oflag & O_CREAT)) {
            ReleaseSemaphore(&sema_sem);
            errno = ENOENT;
            return SEM_FAILED;
        }

        named = malloc(sizeof(*named) + strlen(name) + 1);
        if (named == NULL) {
            ReleaseSemaphore(&sema_sem);
            errno = ENOMEM;
            return SEM_FAILED;
        }

        sem = &named->sem;
        if (sem_init(sem, 0, value)) {
            free(named);
            ReleaseSemaphore(&sema_sem);
            return SEM_FAILED;
        }
        named->open_count = 0;
        named->unlinked = FALSE;
        sem->node.ln_Name = (char *) (named + 1);
        strcpy(sem->node.ln_Name, name);
        AddTail(&semaphores, (struct Node *) sem);
    }
    ((struct named_semaphore *) sem)->open_count++;
    ReleaseSemaphore(&sema_sem);

    return sem;
}

int
sem_close(sem_t *sem) {
    struct named_semaphore *named;

    pthread_once(&once_control, _Init_Semaphore);

    ObtainSemaphore(&sema_sem);

    /* Only a semaphore sem_open() returned can be closed. */
    if (sem == NULL || (!in_list(&semaphores, sem) && !in_list(&unlinked_semaphores, sem))) {
        ReleaseSemaphore(&sema_sem);
        errno = EINVAL;
        return -1;
    }

    named = (struct named_semaphore *) sem;
    if (named->open_count > 0)
        named->open_count--;

    /* POSIX: an unlinked semaphore is destroyed when the last process that
       has it open closes it. */
    if (named->unlinked && named->open_count == 0) {
        Remove((struct Node *) sem);
        free_named_semaphore(named);
    }

    ReleaseSemaphore(&sema_sem);

    return 0;
}

int
sem_unlink(const char *name) {
    struct named_semaphore *named;
    sem_t *sem;

    pthread_once(&once_control, _Init_Semaphore);

    if (name == NULL) {
        errno = EINVAL;
        return -1;
    }

    ObtainSemaphore(&sema_sem);
    sem = find_semaphore(name);

    if (sem == NULL) {
        ReleaseSemaphore(&sema_sem);
        errno = ENOENT;
        return -1;
    }

    /* The name goes at once, so that a later sem_open() with O_CREAT makes
       a new semaphore. The semaphore itself lives on, unchanged, while it
       is still open (POSIX: destruction is postponed until every reference
       is closed with sem_close()). */
    Remove((struct Node *) sem);
    named = (struct named_semaphore *) sem;
    if (named->open_count > 0) {
        named->unlinked = TRUE;
        AddTail(&unlinked_semaphores, (struct Node *) sem);
    } else {
        free_named_semaphore(named);
    }
    ReleaseSemaphore(&sema_sem);

    return 0;
}

int
sem_init(sem_t *sem, int pshared, unsigned int value) {
    (void) (pshared);
    if (sem == NULL || value > (unsigned int) SEM_VALUE_MAX) {
        errno = EINVAL;
        return -1;
    }

    sem->value = value;
    sem->waiters_count = 0;
    pthread_mutex_init(&sem->lock, NULL);
    pthread_cond_init(&sem->count_nonzero, NULL);

    return 0;
}

int
sem_destroy(sem_t *sem) {
    if (sem == NULL) {
        errno = EINVAL;
        return -1;
    }

    if (pthread_mutex_trylock(&sem->lock) != 0) {
        errno = EBUSY;
        return -1;
    }

    /* A thread waiting in sem_wait() has released the lock in
       pthread_cond_wait(), so the lock alone does not show it. */
    if (sem->waiters_count > 0) {
        pthread_mutex_unlock(&sem->lock);
        errno = EBUSY;
        return -1;
    }

    pthread_mutex_unlock(&sem->lock);
    pthread_mutex_destroy(&sem->lock);
    pthread_cond_destroy(&sem->count_nonzero);
    sem->value = sem->waiters_count = 0;

    return 0;
}

int
sem_trywait(sem_t *sem) {
    int result = 0;

    if (sem == NULL) {
        errno = EINVAL;
        return -1;
    }

    pthread_mutex_lock(&sem->lock);

    if (sem->value > 0)
        sem->value--;
    else
        result = EAGAIN;

    pthread_mutex_unlock(&sem->lock);

    if (result != 0) {
        errno = result;
        return -1;
    }

    return 0;
}

/* A thread cancelled while it waits leaves sem_timedwait() with the
 * semaphore's lock, which the condition wait takes again, unless the program
 * is ending: let it go, or nobody can use the semaphore any more. */
static void
cancel_wait(void *arg) {
    sem_t *sem = (sem_t *) arg;

    sem->waiters_count--;
    if (MutexIsMine(&sem->lock)) {
        /* The post that woke this thread is for another one now */
        if (sem->value > 0 && sem->waiters_count > 0)
            pthread_cond_signal(&sem->count_nonzero);
        pthread_mutex_unlock(&sem->lock);
    }
}

/*
 * POSIX: a signal handler that runs while sem_wait() or sem_timedwait()
 * waits ends the wait with EINTR, unless the semaphore can be taken by
 * then. The condition wait never returns EINTR, so it is also woken by the
 * bits a signal rings: ^C, a signal from kill() (main process) and the wake
 * a handler that ran on another task sends the main process (a SIGALRM
 * handler runs on the timer process). The handler then runs here, with the
 * semaphore's lock released, since it may call sem_post(). Whether one ran
 * is told by __signals_interrupting, which counts the handlers without
 * SA_RESTART: with SA_RESTART the wait goes on, as on Linux.
 *
 * A ^C to a thread other than the main one is passed on to the main
 * process, and the thread waits on. A ^C that SIGINT's action leaves set
 * (SIG_IGN), for the program to see, does not end the wait: it is put aside
 * and set again when the wait returns. The wait still wakes on a new break,
 * since exit() or _exit() on another thread wakes the main thread with one,
 * and the condition wait then ends the process. A signal sent to a waiting
 * thread with pthread_kill() does not end the wait.
 */
int
sem_timedwait(sem_t *sem, const struct timespec *abstime) {
    struct _clib4 *__clib4 = __CLIB4;
    BOOL main_task = ((struct Task *) __clib4->self == FindTask(NULL));
    ULONG const wake = SIGBREAKF_CTRL_C | (main_task ? (__SIGNAL_WAKE | __clib4->__kill_wake_signal) : 0);
    uint32_t interrupting = __clib4->__signals_interrupting;
    BOOL took_wake = FALSE;
    BOOL break_held = FALSE;
    int result = 0;

    if (sem == NULL) {
        errno = EINVAL;
        return -1;
    }

    pthread_mutex_lock(&sem->lock);

    sem->waiters_count++;

    while (sem->value == 0 && result == 0) {
        ULONG woken = 0;

        __pthread_cleanup_push_library(cancel_wait, sem);
        result = _pthread_cond_timedwait_wake(&sem->count_nonzero, &sem->lock, COND_OWN_CLOCK, abstime, FALSE,
                                              wake, &woken);
        pthread_cleanup_pop(0);
        if ((woken & __SIGNAL_WAKE) != 0)
            took_wake = TRUE;
        if (result != 0 || sem->value != 0 || woken == 0)
            continue;

        /* Woken by a signal: let its handler run, without the lock */
        pthread_mutex_unlock(&sem->lock);
        __check_abort_f(__clib4);
        pthread_mutex_lock(&sem->lock);

        /* The break is set again: SIGINT is ignored, and the break left for
           the program. Left set, it would wake this wait at once, again and
           again. One that asks the main thread to exit is not taken: the
           request is made before the break is sent. */
        if ((woken & SIGBREAKF_CTRL_C) != 0 && (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) != 0) {
            if (main_task && __clib4->__exit_requested)
                Signal(FindTask(NULL), SIGBREAKF_CTRL_C);
            else
                break_held = TRUE;
        }

        /* Only on the main thread: another one has passed its ^C on, and the
           handler that was counted ran there. */
        if (main_task && sem->value == 0 && __clib4->__signals_interrupting != interrupting)
            result = EINTR;
    }

    sem->waiters_count--;

    if (break_held)
        SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);

    /* Leave a wake raise() sent the main process for its next blocking
       socket call (__signal_wake_pending) as it was */
    if (took_wake && __clib4->__signal_wake_pending)
        SetSignal(__SIGNAL_WAKE, __SIGNAL_WAKE);

    if (result != 0) {
        pthread_mutex_unlock(&sem->lock);
        errno = result;
        return -1;
    }

    sem->value--;

    pthread_mutex_unlock(&sem->lock);

    /* A signal another thread sent with kill() before it posted is pending
       on the main thread (kill.c) and has woken it, but the post can end
       the wait first. POSIX has the signal pending by then, so its handler
       runs before the wait returns, and not at some later call. */
    if (main_task && __clib4->__kill_pending != 0)
        __check_abort_f(__clib4);

    return 0;
}

int
sem_wait(sem_t *sem) {
    return sem_timedwait(sem, NULL);
}

int
sem_post(sem_t *sem) {
    if (sem == NULL) {
        errno = EINVAL;
        return -1;
    }

    pthread_mutex_lock(&sem->lock);

    if (sem->value >= SEM_VALUE_MAX) {
        pthread_mutex_unlock(&sem->lock);
        errno = EOVERFLOW;
        return -1;
    }

    sem->value++;

    if (sem->waiters_count > 0)
        pthread_cond_signal(&sem->count_nonzero);

    pthread_mutex_unlock(&sem->lock);

    return 0;
}

int
sem_getvalue(sem_t *sem, int *sval) {

    if (sem == NULL || sval == NULL) {
        errno = EINVAL;
        return -1;
    }

    // Acquire the lock to read semaphore state consistently
    pthread_mutex_lock(&sem->lock);
    if (sem->waiters_count > 0)
        *sval = -sem->waiters_count;
    else
        *sval = sem->value;
    pthread_mutex_unlock(&sem->lock);

    return 0;
}
