/*
 * $Id: unistd_current_dir.h,v 1.0 2026-12-24 12:00:00 clib4devs Exp $
 *
 * The current directory belongs to the program (POSIX), but AmigaOS keeps one
 * for each process, and a thread is a process. See current_dir.c.
 */

#ifndef _UNISTD_CURRENT_DIR_H
#define _UNISTD_CURRENT_DIR_H

#include <dos/dos.h>
#include <utility/tagitem.h>

struct _clib4;
struct program_dir;

/* Once, when the library starts, and when it goes */
void __current_dir_init(void);
void __current_dir_exit(void);

/* By the main process, when the program starts: its directory is the one to go back to */
void __add_current_dir(struct _clib4 *__clib4);

/* Start-up from Workbench: the main process has gone to this directory, whose lock is Workbench's */
void __set_start_dir(struct _clib4 *__clib4, BPTR dir_lock);

/* The calling process goes to the program's current directory, if another
 * thread changed it. At the start of each function that takes a name or
 * starts a program. */
void __follow_current_dir(struct _clib4 *__clib4);

/* chdir() and fchdir(): the directory of the program is this lock, which is
 * the library's from now on, and this its name ("" if not known). 0, or an
 * errno value: then nothing has changed and the lock is still the caller's. */
int __change_current_dir(struct _clib4 *__clib4, BPTR dir_lock, const char *path_name);

/* CreateNewProcTagList() for a thread of the program */
struct Process *__create_thread_process(struct _clib4 *__clib4, const struct TagItem *tags);

/* Around each use of __current_path_name */
struct program_dir *__lock_current_path(struct _clib4 *__clib4);
void __unlock_current_path(struct program_dir *program);

/* __current_path_name from the directory's lock: the program's, or the process' one */
void __name_current_dir(struct _clib4 *__clib4, struct Process *process);

/* By the main process, when the program ends, after its threads: back to the directory it was started in */
void __restore_current_dir(struct _clib4 *__clib4);

/* Only what is noted here. The second for a program that was closed from
 * outside: it does not wait long, and says whether it was done. */
void __forget_current_dir(struct _clib4 *__clib4);
BOOL __abandon_current_dir(struct _clib4 *__clib4);

#endif /* _UNISTD_CURRENT_DIR_H */
