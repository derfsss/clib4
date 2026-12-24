/*
 * $Id: unistd_current_dir.c,v 1.0 2026-12-24 12:00:00 clib4devs Exp $
 *
 * One current directory for all threads of a program.
 *
 * Only a process itself may change its pr_CurrentDir, so a chdir() cannot do
 * it for the other threads. It is noted here instead, and each thread goes
 * there itself, in __follow_current_dir(), before it next uses a name.
 *
 * A process only follows from a directory this library gave it. One that the
 * program set with SetCurrentDir() is the program's, and so is its lock. The
 * lock a thread starts with is known because the library makes it; dos.library
 * frees the last one when the thread ends (PRF_FREECURRDIR). A process that
 * the program started in another way, or with an older pthread_create(), takes
 * part from its first chdir() on.
 *
 * A lock of ours that the program took out with SetCurrentDir() and did not put
 * back is not freed: the program may still have it.
 *
 * The main process must end with the lock it was started with. The fields
 * __original_current_directory, __current_directory_changed and
 * __unlock_current_directory are for that, and about the main process alone.
 */

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

#include <exec/lists.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <proto/utility.h>

#include "current_dir.h"

/* A process of the program, and the lock the library gave it (the main one: also the lock it was started with) */
struct process_dir {
    struct MinNode node;
    uint32 pid;
    BPTR lock;
    uint32 change;      /* the last change it has followed */
    BOOL runs;          /* for forget_ended_processes() */
};

struct program_dir {
    struct MinNode node;
    struct _clib4 *clib4;
    uint32 pid;         /* of the main process: a context can be at the address of one that was never closed */
    BOOL in_use;        /* has started a thread or changed directory; under programs_lock */
    struct SignalSemaphore lock;
    BPTR dir;
    uint32 change;      /* counts the changes; 0: none so far */
    struct process_dir main;
    struct MinList processes;
    uint32 process_count, process_limit;
};

/* Look for processes that have ended when a program has had this many */
#define PROCESS_LIMIT 64

static struct program_dir *find_program(struct _clib4 *__clib4);

/* All programs. The semaphore is every program's: no DOS call while it is held. */
static struct MinList programs;
static struct SignalSemaphore programs_lock;
static volatile uint32 programs_in_use;

void
__current_dir_init(void) {
    NewMinList(&programs);
    InitSemaphore(&programs_lock);
    programs_in_use = 0;
}

static struct Process *
this_process(void) {
    struct Task *me = FindTask(NULL);

    return me->tc_Node.ln_Type == NT_PROCESS ? (struct Process *) me : NULL;
}

static void
free_program(struct program_dir *program) {
    struct process_dir *process;

    while ((process = (struct process_dir *) RemHead((struct List *) &program->processes)) != NULL)
        FreeVec(process);
    if (program->dir != BZERO)
        UnLock(program->dir);
    FreeVec(program);
}

/* Moves the programs at this address, or all, from the list to another. With programs_lock. */
static void
take_programs(struct _clib4 *__clib4, struct MinList *taken) {
    struct program_dir *program, *next;

    NewMinList(taken);
    for (program = (struct program_dir *) programs.mlh_Head; (next = (struct program_dir *) program->node.mln_Succ) != NULL;
         program = next) {
        if (__clib4 == NULL || program->clib4 == __clib4) {
            Remove((struct Node *) program);
            AddTail((struct List *) taken, (struct Node *) program);
            if (program->in_use)
                programs_in_use--;
        }
    }
}

static void
free_programs(struct MinList *taken) {
    struct program_dir *program;

    while ((program = (struct program_dir *) RemHead((struct List *) taken)) != NULL)
        free_program(program);
}

void
__current_dir_exit(void) {
    struct MinList taken;

    ObtainSemaphore(&programs_lock);
    take_programs(NULL, &taken);
    ReleaseSemaphore(&programs_lock);

    free_programs(&taken);
}

void
__add_current_dir(struct _clib4 *__clib4) {
    struct program_dir *program;
    struct MinList taken;

    program = AllocVecTags(sizeof(*program), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_DONE);

    ObtainSemaphore(&programs_lock);
    /* One that ended without closing the library */
    take_programs(__clib4, &taken);
    if (program != NULL) {
        program->clib4 = __clib4;
        program->pid = __clib4->self->pr_ProcessID;
        InitSemaphore(&program->lock);
        NewMinList(&program->processes);
        program->process_limit = PROCESS_LIMIT;
        program->main.pid = program->pid;
        program->main.lock = GetCurrentDir();
        AddTail((struct List *) &programs, (struct Node *) program);
    }
    ReleaseSemaphore(&programs_lock);

    free_programs(&taken);
}

void
__set_start_dir(struct _clib4 *__clib4, BPTR dir_lock) {
    struct program_dir *program = find_program(__clib4);

    if (program != NULL)
        program->main.lock = dir_lock;
}

void
__forget_current_dir(struct _clib4 *__clib4) {
    struct MinList taken;

    ObtainSemaphore(&programs_lock);
    take_programs(__clib4, &taken);
    ReleaseSemaphore(&programs_lock);

    free_programs(&taken);
}

BOOL
__abandon_current_dir(struct _clib4 *__clib4) {
    struct MinList taken;
    int tries;

    for (tries = 0; !AttemptSemaphore(&programs_lock); tries++) {
        if (tries == 15)
            return FALSE;
        Delay(3);
    }
    take_programs(__clib4, &taken);
    ReleaseSemaphore(&programs_lock);

    free_programs(&taken);

    return TRUE;
}

/* The program's entry stays until it ends, so it can be used without the list's semaphore */
static struct program_dir *
find_program(struct _clib4 *__clib4) {
    struct program_dir *program, *found = NULL;

    if (__clib4->self == NULL)
        return NULL;

    ObtainSemaphoreShared(&programs_lock);
    for (program = (struct program_dir *) programs.mlh_Head; program->node.mln_Succ != NULL;
         program = (struct program_dir *) program->node.mln_Succ) {
        if (program->clib4 == __clib4 && program->pid == __clib4->self->pr_ProcessID) {
            found = program;
            break;
        }
    }
    ReleaseSemaphore(&programs_lock);

    return found;
}

/* The same, NULL also if its processes cannot be in different directories */
static struct program_dir *
find_program_in_use(struct _clib4 *__clib4) {
    struct program_dir *program = programs_in_use != 0 ? find_program(__clib4) : NULL;

    return program != NULL && program->in_use ? program : NULL;
}

/* The same, in use from now on. NULL only without memory when the program started, or for no program. */
static struct program_dir *
use_program(struct _clib4 *__clib4) {
    struct program_dir *program = find_program(__clib4);

    if (program != NULL && !program->in_use) {
        ObtainSemaphore(&programs_lock);
        if (!program->in_use) {
            program->in_use = TRUE;
            programs_in_use++;
        }
        ReleaseSemaphore(&programs_lock);
    }

    return program;
}

static struct process_dir *
find_process(struct program_dir *program, uint32 pid) {
    struct process_dir *process;

    if (program->main.pid == pid)
        return &program->main;

    for (process = (struct process_dir *) program->processes.mlh_Head; process->node.mln_Succ != NULL;
         process = (struct process_dir *) process->node.mln_Succ) {
        if (process->pid == pid)
            return process;
    }

    return NULL;
}

static int32
process_runs(struct Hook *hook, CONST_APTR userdata, struct Process *process) {
    struct process_dir *known = find_process(hook->h_Data, process->pr_ProcessID);

    (void) userdata;
    if (known != NULL)
        known->runs = TRUE;

    return 0;
}

/* Nothing tells the library that a thread has ended. With the program's semaphore, exclusive. */
static void
forget_ended_processes(struct program_dir *program) {
    struct process_dir *process, *next;
    struct Hook hook = { .h_Entry = (HOOKFUNC) process_runs, .h_Data = program };

    if (program->process_count < program->process_limit)
        return;

    for (process = (struct process_dir *) program->processes.mlh_Head; process->node.mln_Succ != NULL;
         process = (struct process_dir *) process->node.mln_Succ)
        process->runs = FALSE;

    ProcessScan(&hook, NULL, 0);

    for (process = (struct process_dir *) program->processes.mlh_Head;
         (next = (struct process_dir *) process->node.mln_Succ) != NULL; process = next) {
        if (!process->runs) {
            Remove((struct Node *) process);
            FreeVec(process);
            program->process_count--;
        }
    }

    program->process_limit = program->process_count * 2;
    if (program->process_limit < PROCESS_LIMIT)
        program->process_limit = PROCESS_LIMIT;
}

static void
add_process(struct program_dir *program, struct process_dir *process) {
    AddTail((struct List *) &program->processes, (struct Node *) process);
    program->process_count++;
}

/* The main process. Returns the lock that nobody uses any more, for UnLock().
 * One that the program set itself is never it. */
static BPTR
set_main_dir(struct _clib4 *__clib4, struct program_dir *program, BPTR dir_lock) {
    BPTR old_dir = SetCurrentDir(dir_lock);
    BPTR last_lock = program != NULL ? program->main.lock : old_dir;
    BPTR unused = BZERO;

    if (!__clib4->__current_directory_changed) {
        __clib4->__original_current_directory = last_lock;
        __clib4->__current_directory_changed = TRUE;
    } else if (__clib4->__unlock_current_directory && old_dir == last_lock) {
        unused = old_dir;
    }
    __clib4->__unlock_current_directory = TRUE;

    if (program != NULL)
        program->main.lock = dir_lock;

    return unused;
}

void
__restore_current_dir(struct _clib4 *__clib4) {
    struct program_dir *program = find_program(__clib4);

    if (__clib4->__current_directory_changed) {
        BPTR dir_lock = GetCurrentDir();
        BPTR last_lock = program != NULL ? program->main.lock : dir_lock;

        /* The program may have gone back itself */
        if (dir_lock != __clib4->__original_current_directory) {
            SetCurrentDir(__clib4->__original_current_directory);
            if (__clib4->__unlock_current_directory && dir_lock == last_lock && dir_lock != BZERO)
                UnLock(dir_lock);
        }

        __clib4->__original_current_directory = BZERO;
        __clib4->__unlock_current_directory = FALSE;
        __clib4->__current_directory_changed = FALSE;
    }

    if (program != NULL)
        __forget_current_dir(__clib4);
}

/* With the program's semaphore, shared or not: only the process itself changes its entry */
static void
follow(struct _clib4 *__clib4, struct program_dir *program, struct Process *me) {
    struct process_dir *process = find_process(program, me->pr_ProcessID);
    BPTR dir_lock = BZERO, old_dir;

    /* Not from a directory the program set itself: it may follow later */
    if (process == NULL || process->change == program->change || GetCurrentDir() != process->lock)
        return;

    if (program->dir != BZERO) {
        dir_lock = DupLock(program->dir);
        if (dir_lock == BZERO)
            return;
    }

    if (process == &program->main) {
        old_dir = set_main_dir(__clib4, program, dir_lock);
    } else {
        old_dir = SetCurrentDir(dir_lock);
        process->lock = dir_lock;
    }
    process->change = program->change;

    if (old_dir != BZERO)
        UnLock(old_dir);
}

void
__follow_current_dir(struct _clib4 *__clib4) {
    struct program_dir *program = find_program_in_use(__clib4);
    struct Process *me;

    if (program == NULL || program->change == 0 || (me = this_process()) == NULL)
        return;

    ObtainSemaphoreShared(&program->lock);
    follow(__clib4, program, me);
    ReleaseSemaphore(&program->lock);
}

int
__change_current_dir(struct _clib4 *__clib4, BPTR dir_lock, const char *path_name) {
    struct Process *me = this_process();
    BOOL is_main = me == NULL || __clib4->self == NULL || me == __clib4->self;
    struct program_dir *program = use_program(__clib4);
    struct process_dir *process;
    BPTR program_lock = BZERO, old_dir, old_program_dir;

    if (program == NULL) {
        if (!is_main)
            return ENOMEM;
        old_dir = set_main_dir(__clib4, NULL, dir_lock);
        if (old_dir != BZERO)
            UnLock(old_dir);
        /* ZZZ this must not fail */
        __set_current_path(path_name);
        return 0;
    }

    if (dir_lock != BZERO) {
        program_lock = DupLock(dir_lock);
        if (program_lock == BZERO)
            return __translate_io_error_to_errno(IoErr());
    }

    ObtainSemaphore(&program->lock);

    if (is_main) {
        process = &program->main;
        old_dir = set_main_dir(__clib4, program, dir_lock);
    } else {
        BOOL ours = TRUE;

        process = find_process(program, me->pr_ProcessID);
        if (process == NULL) {
            forget_ended_processes(program);
            process = AllocVecTags(sizeof(*process), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_DONE);
            if (process == NULL) {
                ReleaseSemaphore(&program->lock);
                if (program_lock != BZERO)
                    UnLock(program_lock);
                return ENOMEM;
            }
            process->pid = me->pr_ProcessID;
            add_process(program, process);
            /* Not known who set the lock it has: it is the one that dos.library would free */
            process->lock = GetCurrentDir();
            ours = (me->pr_Flags & PRF_FREECURRDIR) != 0;
        }

        old_dir = SetCurrentDir(dir_lock);
        if (!ours || old_dir != process->lock)
            old_dir = BZERO;
        process->lock = dir_lock;
    }

    old_program_dir = program->dir;
    program->dir = program_lock;
    if (++program->change == 0)
        program->change = 1;
    process->change = program->change;

    __set_current_path(path_name);

    ReleaseSemaphore(&program->lock);

    /* Not before: this can wait for a file system, and that for this program */
    if (old_dir != BZERO)
        UnLock(old_dir);
    if (old_program_dir != BZERO)
        UnLock(old_program_dir);

    return 0;
}

struct Process *
__create_thread_process(struct _clib4 *__clib4, const struct TagItem *tags) {
    DECLARE_UTILITYBASE();
    struct program_dir *program = NULL;
    struct process_dir *process = NULL, *creator;
    struct Process *me = this_process(), *result;
    BPTR dir_lock;
    int32 pid;

    /* With a directory from the caller it takes no part */
    if (me != NULL && FindTagItem(NP_CurrentDir, tags) == NULL && (program = use_program(__clib4)) != NULL)
        process = AllocVecTags(sizeof(*process), AVT_Type, MEMF_SHARED, AVT_ClearWithValue, 0, TAG_DONE);
    if (process == NULL)
        return CreateNewProcTagList(tags);

    /* No change from here until the new process is in the list; it waits for that at its first name */
    ObtainSemaphore(&program->lock);

    forget_ended_processes(program);
    follow(__clib4, program, me);

    /* It starts where its creator is. That may be a directory the program set
     * itself, or an old one if there was no lock for the new one: then the
     * new process follows as its creator would. */
    creator = find_process(program, me->pr_ProcessID);
    dir_lock = GetCurrentDir();
    process->change = creator != NULL && creator->lock == dir_lock ? creator->change : program->change;

    if (dir_lock != BZERO && (dir_lock = DupLock(dir_lock)) == BZERO) {
        ReleaseSemaphore(&program->lock);
        FreeVec(process);
        return CreateNewProcTagList(tags);
    }
    process->lock = dir_lock;

    {
        struct TagItem dir_tags[] = {
            { dir_lock != BZERO ? NP_CurrentDir : TAG_IGNORE, (ULONG) dir_lock },
            { TAG_MORE, (ULONG) tags }
        };

        result = CreateNewProcTagList(dir_tags);
        /* The ID, not a look into the process: it may have ended already */
        pid = IoErr();
    }

    if (result != NULL) {
        process->pid = (uint32) pid;
        add_process(program, process);
    }

    ReleaseSemaphore(&program->lock);

    if (result == NULL) {
        FreeVec(process);
        if (dir_lock != BZERO)
            UnLock(dir_lock);
        SetIoErr(pid);
    }

    return result;
}

struct program_dir *
__lock_current_path(struct _clib4 *__clib4) {
    struct program_dir *program = find_program_in_use(__clib4);

    if (program != NULL)
        ObtainSemaphoreShared(&program->lock);

    return program;
}

void
__unlock_current_path(struct program_dir *program) {
    if (program != NULL)
        ReleaseSemaphore(&program->lock);
}

void
__name_current_dir(struct _clib4 *__clib4, struct Process *process) {
    struct program_dir *program = find_program_in_use(__clib4);
    char name[256] = {0};
    BPTR dir_lock;

    if (program != NULL)
        ObtainSemaphore(&program->lock);

    dir_lock = program != NULL && program->change != 0 ? program->dir : process->pr_CurrentDir;
    if (NameFromLock(dir_lock, name, sizeof(name)))
        __set_current_path(name);

    if (program != NULL)
        ReleaseSemaphore(&program->lock);
}
