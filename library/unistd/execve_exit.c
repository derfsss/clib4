/*
 * $Id: unistd_execve_exit.c,v 1.1 2006-08-06 08:15:42 clib4devs Exp $
*/

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

/****************************************************************************/

/* Called by execve() once the command has run: the calling program ends
   with the command's return code. Its image has been replaced, so its
   atexit() handlers do not run (POSIX execve(), _exit()). */
void
__execve_exit(int return_code)
{
	_exit(return_code);
}
