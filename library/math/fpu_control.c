/*
 * $Id: math_fpu_control.c,v 1.0 2026-12-20 12:00:00 clib4devs Exp $
*/

#include <fpu_control.h>

/*
 * The control word <fpu_control.h> declares. It holds _FPU_DEFAULT, the
 * mode a program starts in. It is linked into each program from libc,
 * as data cannot be reached through the library's interface.
 */
fpu_control_t __fpu_control = _FPU_DEFAULT;
