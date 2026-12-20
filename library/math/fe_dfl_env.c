/*
 * $Id: math_fe_dfl_env.c,v 1.0 2026-12-20 12:00:00 clib4devs Exp $
*/

#include <fenv.h>

#ifdef __SPE__
#include <sys/spr.h>
#endif

/*
 * The environment FE_DFL_ENV points to. It is linked into each program
 * from libc, as data cannot be reached through the library's interface.
 */
#ifndef __SPE__
const fenv_t __fe_dfl_env = 0x00000000;
#else
const fenv_t __fe_dfl_env = SPEFSCR_DFLT;
#endif
