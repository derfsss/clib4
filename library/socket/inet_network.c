/*
 * $Id: socket_inet_network.c,v 1.6 2022-08-10 12:04:24 clib4devs Exp $
*/

#ifndef _SOCKET_HEADERS_H
#include "socket_headers.h"
#endif /* _SOCKET_HEADERS_H */

#include <ctype.h>

/*
 * The number of a network, in host byte order, from "a", "a.b", "a.b.c" or
 * "a.b.c.d". Each part is one byte of the number and the last part is the
 * lowest byte: "10.1" is 0x0a01. (inet_addr() is not that: there the last
 * part fills all the bytes that are left, and "10.1" is 10.0.0.1.) A part
 * is decimal, octal with a leading 0, or hexadecimal with a leading 0x.
 */
in_addr_t
inet_network(const char *cp) {
    in_addr_t result = 0;
    int parts = 0;

    for (;;) {
        unsigned long value = 0;
        int base = 10, digits = 0;

        if (cp[0] == '0' && (cp[1] == 'x' || cp[1] == 'X')) {
            base = 16;
            cp += 2;
        } else if (cp[0] == '0') {
            base = 8;
        }

        for (;; cp++) {
            int c = (unsigned char) *cp;
            int digit;

            if (c >= '0' && c <= '9')
                digit = c - '0';
            else if (base == 16 && c >= 'a' && c <= 'f')
                digit = c - 'a' + 10;
            else if (base == 16 && c >= 'A' && c <= 'F')
                digit = c - 'A' + 10;
            else
                break;

            if (digit >= base)
                return INADDR_NONE;

            value = value * base + digit;
            if (value > 0xff)
                return INADDR_NONE;

            digits++;
        }

        if (digits == 0 || ++parts > 4)
            return INADDR_NONE;

        result = (result << 8) | (in_addr_t) value;

        if (*cp != '.')
            break;
        cp++;
    }

    if (*cp != '\0' && !isspace((unsigned char) *cp))
        return INADDR_NONE;

    return result;
}
