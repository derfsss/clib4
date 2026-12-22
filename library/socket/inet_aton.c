/*
 * $Id: socket_inet_aton.c,v 1.4 2006-01-08 12:04:24 clib4devs Exp $
*/

#ifndef _SOCKET_HEADERS_H
#include "socket_headers.h"
#endif /* _SOCKET_HEADERS_H */

#include <ctype.h>
#include <stdint.h>

/* 
 * Check whether "cp" is a valid ascii representation
 * of an Internet address and convert to a binary address.
 * Returns 1 if the address is valid, 0 if not.
 * This replaces inet_addr, the return value from which
 * cannot distinguish between failure and a local broadcast address.
 */
int
inet_aton(const char *cp, struct in_addr *addr) {
    ULONG val = 0;
    int base, n;
    char c;
    LONG parts[4];
    LONG *pp = parts;
    int result = 1;

    ENTER();

    assert(cp != NULL && addr != NULL);

    if (cp == NULL || addr == NULL) {
        SHOWMSG("invalid parameters");

        __set_errno(EFAULT);
        result = 0;
        goto out;
    }

    for (;;) {
        /*
         * Collect number up to ``.''.
         * Values are specified as for C:
         * 0x=hex, 0=octal, other=decimal.
         */
        uint64_t part = 0;
        int digits = 0;

        /* Every part starts with a digit: "", ".", "1..2" and "1.2.3."
           are not addresses. */
        if (!isascii(*cp) || !isdigit(*cp)) {
            result = 0;
            goto out;
        }

        base = 10;
        if (*cp == '0') {
            if (*++cp == 'x' || *cp == 'X') {
                base = 16, cp++;
            } else {
                base = 8;
                digits = 1; /* the "0" itself */
            }
        }
        while ((c = *cp) != '\0') {
            if (isascii(c) && isdigit(c)) {
                if (base == 8 && (c == '8' || c == '9')) {
                    result = 0;
                    goto out;
                }
                part = (part * base) + (c - '0');
            } else if (base == 16 && isascii(c) && isxdigit(c)) {
                part = (part << 4) + (c + 10 - (islower(c) ? 'a' : 'A'));
            } else {
                break;
            }
            /* A part never holds more than 32 bits: do not let it wrap. */
            if (part > 0xffffffffULL) {
                result = 0;
                goto out;
            }
            digits++;
            cp++;
        }
        /* "0x" with no hex digit after it */
        if (digits == 0) {
            result = 0;
            goto out;
        }
        val = (ULONG) part;
        if (*cp == '.') {
            /*
             * Internet format:
             *	a.b.c.d
             *	a.b.c	(with c treated as 16-bits)
             *	a.b	(with b treated as 24 bits)
             */
            if (pp >= parts + 3 || val > 0xff) {
                result = 0;
                goto out;
            }
            *pp++ = val, cp++;
        } else
            break;
    }
    /*
     * Check for trailing characters.
     */
    if (*cp && (!isascii(*cp) || !isspace(*cp))) {
        result = 0;
        goto out;
    }
    /*
     * Concoct the address according to
     * the number of parts specified.
     */
    n = pp - parts + 1;
    switch (n) {
        case 1: /* a -- 32 bits */
            break;
        case 2: /* a.b -- 8.24 bits */
            if (val > 0xffffff) {
                result = 0;
                goto out;
            }
            val |= parts[0] << 24;
            break;
        case 3: /* a.b.c -- 8.8.16 bits */
            if (val > 0xffff) {
                result = 0;
                goto out;
            }
            val |= (parts[0] << 24) | (parts[1] << 16);
            break;
        case 4: /* a.b.c.d -- 8.8.8.8 bits */
            if (val > 0xff) {
                result = 0;
                goto out;
            }
            val |= (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8);
            break;
        default:
            result = 0;
            goto out;
    }
    if (addr)
        addr->s_addr = htonl(val);   /* s_addr is in network order */

out:

    RETURN(result);
    return result;
}
