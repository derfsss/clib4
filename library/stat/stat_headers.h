/*
 * $Id: stat_headers.h,v 1.7 2006-11-13 09:25:28 clib4devs Exp $
*/

#ifndef _STAT_HEADERS_H
#define _STAT_HEADERS_H

/****************************************************************************/

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

/****************************************************************************/

#ifndef _STDLIB_HEADERS_H
#include "stdlib_headers.h"
#endif /* _STDLIB_HEADERS_H */

/* stat/mode_to_protection.c: the AmigaDOS protection bits for a POSIX mode */
extern ULONG __convert_mode_to_protection(mode_t mode);

/****************************************************************************/

extern void __convert_file_info_to_stat(const struct MsgPort *file_system, const struct ExamineData *fib, struct stat *st);
extern void __stat_fallback_ino(struct stat *st, BPTR lock, BPTR file);
/* The number of the soft link 'name' (an AmigaDOS name), 0 if not known */
extern ino_t __soft_link_ino(const char *name);
extern BOOL __examine_device_name(const char *name, LONG lock_error, struct ExamineData *exd);
extern BPTR __lock(const char *name, const int mode, int *link_length, char *real_name, size_t real_name_size);
extern BOOL __is_soft_link(const char *name);
extern BOOL __names_soft_link(const char *name);

/* unistd/readlink.c: the text stored in a soft link, as symlink() gave it.
   __read_stored_link() needs __dos_reports_soft_links(). */
extern BOOL __dos_reports_soft_links(void);
extern int __read_stored_link(struct _clib4 *__clib4, const char *name, char *target, LONG target_size);

/* stat/fifo_channel.c: the PIPE: channel behind a FIFO that mkfifo() made */
extern BOOL __fifo_link_text(const char *text);
extern BOOL __fifo_channel(struct _clib4 *__clib4, const char *name, char *channel, size_t channel_size);
extern BOOL __fifo_in_path(struct _clib4 *__clib4, const char *name);
extern int __fifo_metadata(struct _clib4 *__clib4, const char *name, struct stat *st);
extern void __fifo_stat(struct stat *st, const char *channel);

/****************************************************************************/

#endif /* _STAT_HEADERS_H */
