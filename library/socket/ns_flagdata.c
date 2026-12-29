/*
 * $Id: socket_ns_flagdata.c,v 1.1 2026-12-29 12:00:00 clib4devs Exp $
 */

#include <arpa/nameser.h>

/*
 * The table the ns_msg_getflag() macro reads, with one entry for each
 * ns_flag: where the field is in the second 16 bit word of the header of a
 * DNS message (RFC 1035, section 4.1.1; AD and CD are from RFC 2535,
 * section 6.1).
 *
 *     15  14 13 12 11  10   9   8   7   6   5   4   3  2  1  0
 *    +---+-----------+---+---+---+---+---+---+---+------------+
 *    |QR |  Opcode   |AA |TC |RD |RA | Z |AD |CD |   RCODE    |
 *    +---+-----------+---+---+---+---+---+---+---+------------+
 *
 * It is linked into each program from libc, as data cannot be reached
 * through the library's interface. The entries after the last flag are
 * empty, so that a field number up to 15 reads as 0.
 */

/* A field of `bits` bits whose lowest bit is bit `low` */
#define FLAG_FIELD(bits, low) { ((1 << (bits)) - 1) << (low), (low) }

const struct _ns_flagdata _ns_flagdata[16] = {
    [ns_f_qr]     = FLAG_FIELD(1, 15),
    [ns_f_opcode] = FLAG_FIELD(4, 11),
    [ns_f_aa]     = FLAG_FIELD(1, 10),
    [ns_f_tc]     = FLAG_FIELD(1, 9),
    [ns_f_rd]     = FLAG_FIELD(1, 8),
    [ns_f_ra]     = FLAG_FIELD(1, 7),
    [ns_f_z]      = FLAG_FIELD(1, 6),
    [ns_f_ad]     = FLAG_FIELD(1, 5),
    [ns_f_cd]     = FLAG_FIELD(1, 4),
    [ns_f_rcode]  = FLAG_FIELD(4, 0),
};
