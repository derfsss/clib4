/*
 * $Id: socket_socketpair.c,v 1.0 2021-01-24 18:27:15 clib4devs Exp $
*/

#ifndef _SOCKET_HEADERS_H
#include "socket_headers.h"
#endif /* _SOCKET_HEADERS_H */

/* The address of a socket on the loopback interface, with a port the stack chooses. */
static void
loopback_address(struct sockaddr_in *address) {
    memset(address, 0, sizeof(*address));

    address->sin_family = AF_INET;
    address->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address->sin_port = 0;
}

/* A pair of connected stream sockets: one connects to a listener made for
   that, which accepts the other. */
static int
stream_pair(int socks[2]) {
    struct sockaddr_in address, mine, peer;
    socklen_t addrlen = sizeof(address);
    int reuse = 1, nodelay = 1;
    int result = ERROR;
    int listener;

    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == -1)
        return ERROR;

    loopback_address(&address);

    if (setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, (char *) &reuse, (int) sizeof(reuse)) == -1)
        goto out;
    if (bind(listener, (struct sockaddr *) &address, sizeof(address)) == -1)
        goto out;
    if (getsockname(listener, (struct sockaddr *) &address, &addrlen) == -1)
        goto out;
    if (listen(listener, 1) == -1)
        goto out;

    socks[0] = socket(AF_INET, SOCK_STREAM, 0);
    if (socks[0] == -1)
        goto out;
    if (connect(socks[0], (struct sockaddr *) &address, sizeof(address)) == -1)
        goto out;

    addrlen = sizeof(mine);
    if (getsockname(socks[0], (struct sockaddr *) &mine, &addrlen) == -1)
        goto out;

    /* Any program on this machine can connect to the listener while it is
       open. Only the connection from the first socket is the other end of
       the pair: one from somewhere else is closed. */
    for (;;) {
        addrlen = sizeof(peer);
        memset(&peer, 0, sizeof(peer));

        socks[1] = accept(listener, (struct sockaddr *) &peer, &addrlen);
        if (socks[1] == -1)
            goto out;

        if (peer.sin_port == mine.sin_port && peer.sin_addr.s_addr == mine.sin_addr.s_addr)
            break;

        close(socks[1]);
        socks[1] = -1;
    }

    /* Disable Nagle on both ends so loopback data delivery is immediate. */
    setsockopt(socks[0], IPPROTO_TCP, TCP_NODELAY, (char *) &nodelay, sizeof(nodelay));
    setsockopt(socks[1], IPPROTO_TCP, TCP_NODELAY, (char *) &nodelay, sizeof(nodelay));

    result = OK;

out:

    {
        /* Closing the listener must not change the error of a call that failed. */
        int error = __get_errno();

        close(listener);

        __set_errno(error);
    }

    return result;
}

/* A pair of datagram sockets, each connected to the other: what one sends is
   one datagram for the other, with its length. */
static int
datagram_pair(int socks[2]) {
    struct sockaddr_in address[2];
    socklen_t addrlen;
    int i;

    for (i = 0; i < 2; i++) {
        socks[i] = socket(AF_INET, SOCK_DGRAM, 0);
        if (socks[i] == -1)
            return ERROR;

        loopback_address(&address[i]);

        if (bind(socks[i], (struct sockaddr *) &address[i], sizeof(address[i])) == -1)
            return ERROR;

        addrlen = sizeof(address[i]);
        if (getsockname(socks[i], (struct sockaddr *) &address[i], &addrlen) == -1)
            return ERROR;
    }

    if (connect(socks[0], (struct sockaddr *) &address[1], sizeof(address[1])) == -1)
        return ERROR;
    if (connect(socks[1], (struct sockaddr *) &address[0], sizeof(address[0])) == -1)
        return ERROR;

    return OK;
}

int
socketpair(int domain, int type, int protocol, int socks[2])
{
    /* SOCK_NONBLOCK and SOCK_CLOEXEC apply to both ends. They are set once
       the pair is connected, so that the connect() can block. */
    int type_flags = type & (SOCK_NONBLOCK | SOCK_CLOEXEC);
    int socket_type = type & ~(SOCK_NONBLOCK | SOCK_CLOEXEC);
    int result;
    int error;

    ENTER();

    if (socks == 0) {
        __set_errno(EINVAL);
        RETURN(ERROR);
        return ERROR;
    }

    socks[0] = socks[1] = -1;

    /* A pair is two sockets of the TCP/IP stack connected over the loopback
       interface, also for the local domain: the stack has no other kind. */
    if (domain != AF_UNIX && domain != AF_INET) {
        __set_errno(EAFNOSUPPORT);
        RETURN(ERROR);
        return ERROR;
    }

    if (socket_type != SOCK_STREAM && socket_type != SOCK_DGRAM) {
        __set_errno(EPROTOTYPE);
        RETURN(ERROR);
        return ERROR;
    }

    /* The protocol is the default one of the type, or for AF_INET its name. */
    if (protocol != 0 &&
        (domain != AF_INET || protocol != ((socket_type == SOCK_STREAM) ? IPPROTO_TCP : IPPROTO_UDP))) {
        __set_errno(EPROTONOSUPPORT);
        RETURN(ERROR);
        return ERROR;
    }

    if (socket_type == SOCK_STREAM)
        result = stream_pair(socks);
    else
        result = datagram_pair(socks);

    if (result == OK && (type_flags & SOCK_CLOEXEC)) {
        if (fcntl(socks[0], F_SETFD, FD_CLOEXEC) == -1 || fcntl(socks[1], F_SETFD, FD_CLOEXEC) == -1)
            result = ERROR;
    }

    if (result == OK && (type_flags & SOCK_NONBLOCK)) {
        if (fcntl(socks[0], F_SETFL, fcntl(socks[0], F_GETFL) | O_NONBLOCK) == -1 ||
            fcntl(socks[1], F_SETFL, fcntl(socks[1], F_GETFL) | O_NONBLOCK) == -1)
            result = ERROR;
    }

    if (result != OK) {
        /* The error is that of the call that failed, not of the clean-up. */
        error = __get_errno();

        if (socks[0] != -1)
            close(socks[0]);
        if (socks[1] != -1)
            close(socks[1]);

        socks[0] = socks[1] = -1;

        __set_errno(error);
    }

    RETURN(result);
    return result;
}
