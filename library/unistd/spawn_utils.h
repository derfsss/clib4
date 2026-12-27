/*
 * $Id: unistd_spawn_utils.h,v 1.0 2025-01-06 11:04:00 clib4devs Exp $
*/

#ifndef _SPAWN_UTILS_H
#define _SPAWN_UTILS_H

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

/*
 * Build the fd-inheritance spec string for a child process.
 * Pass fhin/fhout/fherr >= 0 to enable STDIN/STDOUT/STDERR symbolic tokens
 * (needed for PIPE: handles).  Pass -1 when no stdio redirection is in use.
 * Returns a string allocated with AllocVecTags() (release it with FreeVec()),
 * or NULL if no fds need inheritance.
 */
char *build_fd_inherit_spec(struct _clib4 *__clib4, int fhin, int fhout, int fherr);

/*
 * Close DupFileHandle'd BPTRs stored in an fd-inheritance spec, skipping
 * symbolic tokens (STDIN/STDOUT/STDERR).
 */
void close_fd_inherit_spec_handles(char *spec);

/* A new non-zero id shared by the two ends of a pipe() */
uint32 __new_pipe_id(void);

/*
 * Remember child pid as a possible writer of the pipes whose write ends it
 * got (fhout/fherr, and with inherits the descriptors build_fd_inherit_spec()
 * passes on), so that select()/poll() can tell when a pipe reached end-of-file.
 */
void __note_pipe_writer_child(struct _clib4 *__clib4, uint32 pid, int fhin, int fhout, int fherr, BOOL inherits);

/*
 * The local variable that holds the names of those local variables that are
 * part of the environment, separated by '=' (no name has one). A program's
 * environ is made from the global variables and these (makeEnvironment()).
 * Like all local variables it is copied to the processes started from here.
 */
#define ENV_NAMES_VARIABLE "CLIB4_ENV_NAMES"

/*
 * Copy the "name=value" strings of deltaenv for a child to a block for
 * spawnData.env (release with FreeVec). *env is NULL if there are none.
 * Returns FALSE if there is no memory.
 */
BOOL build_child_env(char *const *deltaenv, char **env);

/*
 * Runs on the new process, before its program: set the variables from
 * build_child_env() as its local variables and note their names in
 * ENV_NAMES_VARIABLE. The local variables of the caller stay as they are.
 */
void set_child_env(char *env);

#endif /* _SPAWN_UTILS_H */
