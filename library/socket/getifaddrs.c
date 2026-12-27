/*
 * $Id: getifaddrs.c,v 1.0 2022-02-10 17:02:58 clib4devs Exp $
*/

#ifndef _UNISTD_HEADERS_H
#include "unistd_headers.h"
#endif /* _UNISTD_HEADERS_H */

#ifndef _SOCKET_HEADERS_H
#include "socket_headers.h"
#endif /* _SOCKET_HEADERS_H */

#include <ifaddrs.h>
#include <net/if.h>
#include <stdint.h>

#include <proto/bsdsocket.h>

#define ROUNDUP(x, size)    ((((x) + (size) - 1) / (size)) * (size))
#define IFCONF_STARTENT 10
#define IFCONF_MAXENT 1000

struct ifawrap {
    struct ifaddrs *ifaddrs;
    struct ifaddrs *prev;
};

static int
ifaddrs_add(struct ifawrap *ifawrap, char *name, unsigned int flags,
            struct sockaddr *addr, struct sockaddr *netmask,
            struct sockaddr *dstaddr, const struct ifa_data *stats, size_t addrlen) {
    size_t nameoff, addroff, maskoff, dstoff, dataoff;

    struct ifaddrs *new;
    size_t addrskip;
    size_t namelen;
    size_t nsize;
    char *p;

    namelen = strlen(name) + 1;

    addrskip = ROUNDUP(addrlen, sizeof(uint32_t));

    nsize = 0;
    nsize += ROUNDUP(sizeof(struct ifaddrs), sizeof(uint32_t));
    nameoff = nsize;

    nsize += ROUNDUP(namelen, sizeof(uint32_t));

    nsize += ROUNDUP(sizeof(flags), sizeof(uint32_t));
    addroff = nsize;

    if (addr != NULL)
        nsize += addrskip;
    maskoff = nsize;

    if (netmask != NULL)
        nsize += addrskip;
    dstoff = nsize;

    if (dstaddr != NULL)
        nsize += addrskip;
    dataoff = nsize;

    if (stats != NULL)
        nsize += ROUNDUP(sizeof(struct ifa_data), sizeof(uint32_t));

    if ((new = malloc(nsize)) == NULL)
        return -1; /* let caller free already allocated data */

    if (ifawrap->ifaddrs == NULL || ifawrap->prev == NULL) {
        ifawrap->ifaddrs = new;
    }
    else {
        ifawrap->prev->ifa_next = new;
    }

    ifawrap->prev = new;

    new->ifa_next = NULL;

    p = (char *) new + nameoff;

    strncpy(p, name, namelen - 1);
    p[namelen - 1] = '\0';
    new->ifa_name = p;

    new->ifa_flags = flags;

    if (addr != NULL) {
        p = (char *) new + addroff;
        memcpy(p, addr, addrlen);
        new->ifa_addr = (struct sockaddr *) p;
    } else
        new->ifa_addr = NULL;

    if (netmask != NULL) {
        p = (char *) new + maskoff;
        memcpy(p, netmask, addrlen);
        new->ifa_netmask = (struct sockaddr *) p;
    } else
        new->ifa_netmask = NULL;

    if (dstaddr != NULL) {
        p = (char *) new + dstoff;
        memcpy(p, dstaddr, addrlen);
        new->ifa_dstaddr = (struct sockaddr *) p;
    } else
        new->ifa_dstaddr = NULL;

    if (stats != NULL) {
        p = (char *) new + dataoff;
        memcpy(p, stats, sizeof(struct ifa_data));
        new->ifa_data = p;
    } else
        new->ifa_data = NULL;

    return 0;
}

int
getifaddrs(struct ifaddrs **ifap) {
    int result = ERROR;

    struct List *netiflist = NULL;
    struct Node *node = NULL;
    struct ifawrap _ifawrap, *ifawrap = &_ifawrap;

    DECLARE_SOCKETBASE();

    /* No TCP/IP stack, no interfaces. (This function traces no debug output,
     * so it cannot use CHECK_SOCKET_LIBRARY_R here.) */
    if (!__ensure_socket_library(__socket_clib4))
        return ERROR;

    if (ifap == NULL) {
        __set_errno(EFAULT);
        return ERROR;
    }

    memset(ifawrap, 0, sizeof(*ifawrap));

    netiflist = ObtainInterfaceList();
    if (netiflist != NULL) {
        for (node = GetHead(netiflist); node != NULL; node = GetSucc(node)) {
            struct sockaddr_in address, netmask, other;
            struct sockaddr *address_p = NULL, *netmask_p = NULL, *other_p = NULL;
            LONG mtu = 0, metric = 0, state = SM_Down, debug = FALSE;
            ULONG packetsReceived = 0, packetsSent = 0, badData = 0, overruns = 0;
            struct ifa_data stats;
            unsigned int flags = 0;

            if (node->ln_Name == NULL)
                continue;

            memset(&address, 0, sizeof(address));
            memset(&netmask, 0, sizeof(netmask));
            memset(&other, 0, sizeof(other));

            /* QueryInterfaceTags() returns 0 for success. Each value is asked
             * for by itself: with a tag the TCP/IP stack does not know, the
             * whole call fails, and the values after that tag are not filled
             * in. A value that cannot be had is left out of the entry; the
             * interface is listed in any case. */
            if (QueryInterfaceTags(node->ln_Name, IFQ_Address, &address, TAG_DONE) == 0)
                address_p = (struct sockaddr *) &address;

            if (QueryInterfaceTags(node->ln_Name, IFQ_NetMask, &netmask, TAG_DONE) == 0)
                netmask_p = (struct sockaddr *) &netmask;

            /* The entry holds either the broadcast address or, for a
             * point-to-point interface, the address of the other end. */
            if (QueryInterfaceTags(node->ln_Name, IFQ_BroadcastAddress, &other, TAG_DONE) == 0 &&
                other.sin_addr.s_addr != 0) {
                other_p = (struct sockaddr *) &other;
                flags |= IFF_BROADCAST;
            } else {
                memset(&other, 0, sizeof(other));

                if (QueryInterfaceTags(node->ln_Name, IFQ_DestinationAddress, &other, TAG_DONE) == 0 &&
                    other.sin_addr.s_addr != 0) {
                    other_p = (struct sockaddr *) &other;
                    flags |= IFF_POINTOPOINT;
                }
            }

            /* The state is SM_Up or SM_Down: ready to receive and transmit, or not. */
            if (QueryInterfaceTags(node->ln_Name, IFQ_State, &state, TAG_DONE) == 0 && state == SM_Up)
                flags |= IFF_UP | IFF_RUNNING;

            if (QueryInterfaceTags(node->ln_Name, IFQ_GetDebugMode, &debug, TAG_DONE) == 0 && debug)
                flags |= IFF_DEBUG;

            if (address_p != NULL && (ntohl(address.sin_addr.s_addr) >> 24) == IN_LOOPBACKNET)
                flags |= IFF_LOOPBACK;

            /* The statistics stay 0 where the stack does not tell. */
            (void) QueryInterfaceTags(node->ln_Name, IFQ_HardwareMTU, &mtu, TAG_DONE);
            (void) QueryInterfaceTags(node->ln_Name, IFQ_Metric, &metric, TAG_DONE);
            (void) QueryInterfaceTags(node->ln_Name, IFQ_PacketsReceived, &packetsReceived, TAG_DONE);
            (void) QueryInterfaceTags(node->ln_Name, IFQ_PacketsSent, &packetsSent, TAG_DONE);
            (void) QueryInterfaceTags(node->ln_Name, IFQ_BadData, &badData, TAG_DONE);
            (void) QueryInterfaceTags(node->ln_Name, IFQ_Overruns, &overruns, TAG_DONE);

            stats.ifa_mtu         = (uint32_t) mtu;
            stats.ifa_metric      = (uint32_t) metric;
            stats.ifa_packets_in  = (uint32_t) packetsReceived;
            stats.ifa_packets_out = (uint32_t) packetsSent;
            stats.ifa_errors      = (uint32_t) badData;
            stats.ifa_overruns    = (uint32_t) overruns;

            if (ifaddrs_add(ifawrap, node->ln_Name, flags, address_p, netmask_p, other_p, &stats,
                            sizeof(struct sockaddr_in)) == -1) {
                /* No memory: nothing of the list is handed out. */
                freeifaddrs(ifawrap->ifaddrs);
                ReleaseInterfaceList(netiflist);

                __set_errno(ENOMEM);
                goto out;
            }
        }

        ReleaseInterfaceList(netiflist);
    }

    /* The list, or NULL when there is no interface. */
    *ifap = ifawrap->ifaddrs;

    result = OK;

out:

    __check_abort();

    return result;
}
