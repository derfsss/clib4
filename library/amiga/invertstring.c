/*
 * $Id: amiga_invertstring.c,v 1.5 2021-01-31 12:04:22 clib4devs Exp $
*/

#include <libraries/commodities.h>
#include <devices/keymap.h>
#include <exec/memory.h>

#include <string.h>

#include <proto/exec.h>
#include <proto/commodities.h>
#include <clib/alib_protos.h>

#include <stdlib.h>

#include "debug.h"

STATIC int
do_escape(int cc) {
    int result;

    switch (cc) {
        case 'n':
        case 'r':

            result = '\r';
            break;

        case 't':

            result = '\t';
            break;

        case '0':

            result = '\0';
            break;

        case '\\':
        case '\"':
        case '\'':
        case '<':

            result = cc;
            break;

        default:

            result = -1;
            break;
    }

    return (result);
}


STATIC ULONG
do_angle(STRPTR *strp, struct InputEvent *ie) {
    ULONG result;
    const char *start = (const char *) (*strp);
    const char *cp;
    char description[256];
    size_t len;
    IX ix;

    /* Find the closing angle '>'. The description before it is parsed from
       a copy: the string is the caller's and may be a constant, so no NUL is
       put into it. */
    for (cp = start; (*cp) != '\0' && (*cp) != '>'; cp++)
        continue;

    len = (size_t) (cp - start);
    if (len >= sizeof(description))
        return ((ULONG) -1); /* too long to be the description of an input event */

    memcpy(description, start, len);
    description[len] = '\0';

    result = ParseIX((STRPTR) description, &ix);

    if ((*cp) == '>')
        (*strp) = (STRPTR) cp; /* ++ will point to the char following '>' */
    else
        (*strp) = (STRPTR) (cp - 1); /* no '>': ++ will point to the terminating null */

    if (result == 0) {
        /* use IX to describe a suitable InputEvent */
        ie->ie_Class = ix.ix_Class;
        ie->ie_Code = ix.ix_Code;
        ie->ie_Qualifier = ix.ix_Qualifier;
    }

    return (result);
}

extern VOID FreeIEvents(struct InputEvent *ie);

struct InputEvent *
InvertString(CONST_STRPTR str, CONST struct KeyMap *km) {
    /* bugs:
       can't escape '>'
       puts '\0' on closing angles */

    /* allocate input event for each character in string   */

    struct InputEvent *result = NULL;
    struct InputEvent *chain = NULL;
    struct InputEvent *ie = NULL;
    int cc;

    if (CxBase == NULL || str == NULL || (*str) == '\0')
        goto out;

    do { /* have checked that str is not null    */
        /* allocate the next ie and link it in */
        /* FreeIEvents() releases each event with FreeVec(). */
        ie = AllocVecTags(sizeof(*ie), AVT_ClearWithValue, 0, TAG_DONE);
        if (ie == NULL)
            goto out;

        ie->ie_NextEvent = chain;
        chain = ie;

        /* now fill in the input event   */
        cc = (*str);
        switch (cc) {
            case '<':

                str++;

                if (do_angle((STRPTR * ) & str, ie) != 0)
                    goto out;

                break;

            case '\\':

                str++;

                cc = do_escape(*str); /* get escaped character */
                if (cc < 0)
                    goto out;

                /* fall through  */

            default:

                InvertKeyMap((ULONG) cc, ie, (struct KeyMap *) km);
                break;
        }

        str++;
    } while ((*str) != '\0');

    result = chain;

out:

    /* Every event made is in the chain: on success the chain is the result,
       which the caller releases, and on failure all of it is released here. */
    if (result == NULL && chain != NULL)
        FreeIEvents(chain);

    return (result);
}
