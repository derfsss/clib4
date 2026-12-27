/*
 * $Id: math_s_nanf.c,v 1.5 2023-07-19 12:04:24 clib4devs Exp $
*/

#ifndef _STDIO_HEADERS_H
#include "stdio_headers.h"
#endif /* _STDIO_HEADERS_H */

static __inline int digittoint(int c) {
    if ('0' <= c && c <= '9')
        return (c - '0');
    else if ('A' <= c && c <= 'F')
        return (c - 'A' + 10);
    else if ('a' <= c && c <= 'f')
        return (c - 'a' + 10);
    return 0;
}

static void
__scan_nan(uint32_t *words, int num_words, const char *s) {
    int si;        /* index into s */
    int bitpos;    /* index into words (in bits) */

    /* Allow a leading '0x'. (It's expected, but redundant.) */
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
        s += 2;

    /* Scan forwards in the string, looking for the end of the sequence. */
    for (si = 0; isxdigit(s[si]); si++);

    /* Scan backwards, filling in the bits in words[] as we go: the last
       digit is the lowest four bits of the number. words[] is in the order
       of the memory, so the low word is the last one on a big-endian
       machine. */
    for (bitpos = 0; bitpos < 32 * num_words; bitpos += 4) {
        if (--si < 0)
            break;
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        words[bitpos / 32] |= (uint32_t) digittoint(s[si]) << (bitpos % 32);
#else
        words[num_words - 1 - bitpos / 32] |= (uint32_t) digittoint(s[si]) << (bitpos % 32);
#endif
    }
}

float
nanf(const char *s) {
    union {
        float f;
        uint32_t bits[1];
    } u = { 0 };

    __scan_nan(u.bits, 1, s);
    /* The digits are the payload only: not the sign and not the exponent. */
    u.bits[0] = (u.bits[0] & 0x007fffff) | 0x7fc00000;
    return (u.f);
}
