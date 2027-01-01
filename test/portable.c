/* Exercise the Unix socket fallback on Linux without relying on a particular
 * cross compiler. A reference to an unavailable API must fail the build. */
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#undef CMSG_SPACE
#pragma GCC poison sendmsg recvmsg msghdr cmsghdr
#ifdef ENET_IPV4_ONLY
#undef AI_NUMERICHOST
#undef NI_NAMEREQD
#undef AF_INET6
#pragma GCC poison addrinfo getaddrinfo freeaddrinfo getnameinfo in6_addr sockaddr_in6 AF_INET6
#endif

#define ENET_IMPLEMENTATION
#define ENET_USE_SELECT
#define ENET_NO_ATOMICS
#include "enet.h"
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; } } while (0)

static int round_trip(const char *target) {
    ENetAddress address = {0}, from = {0};
    ENetSocket socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    enet_uint8 data[ENET_PROTOCOL_MAXIMUM_MTU + 1], copy[sizeof(data)];
    ENetBuffer out[] = {{data, 3}, {NULL, 0}, {data + 3, sizeof(data) - 3}};
    ENetBuffer in[] = {{copy, 2}, {copy + 2, sizeof(copy) - 2}};

    CHECK(socket != ENET_SOCKET_NULL);
    CHECK(enet_address_set_host(&address, target) == 0);
    CHECK(enet_socket_bind(socket, &address) == 0);
    CHECK(enet_socket_get_address(socket, &address) == 0);
    CHECK(enet_socket_set_option(socket, ENET_SOCKOPT_RCVTIMEO, 1000) == 0);
    for (size_t i = 0; i < sizeof(data); ++i) data[i] = (enet_uint8)i;

    /* Reject a datagram that exceeds the receive capacity, then scatter the
     * next one across both buffers even when it exceeds the protocol MTU. */
    CHECK(enet_socket_send(socket, &address, out, 1) == 3);
    CHECK(enet_socket_receive(socket, NULL, in, 1) == -2);
    CHECK(enet_socket_send(socket, &address, out, 3) == (int)sizeof(data));
    CHECK(enet_socket_receive(socket, &from, in, 2) == (int)sizeof(data));
    CHECK(enet_host_equal(from.host, address.host) && from.port == address.port);
    CHECK(memcmp(data, copy, sizeof(data)) == 0);
    CHECK(enet_socket_set_option(socket, ENET_SOCKOPT_NONBLOCK, 1) == 0);
    CHECK(enet_socket_receive(socket, NULL, in, 2) == 0);
    enet_socket_destroy(socket);
    return 0;
}

int main(void) {
    CHECK(enet_initialize() == 0);
    CHECK(enet_time_get() != 0);
#ifdef ENET_IPV4_ONLY
    ENetAddress address = {0};
    char name[64];
    address.port = 1234;
    CHECK(enet_address_set_host_ip(&address, "127.0.0.1") == 0 && address.port == 1234);
    CHECK(enet_address_get_host_ip(&address, name, sizeof(name)) == 0 && strcmp(name, "127.0.0.1") == 0);
    CHECK(enet_address_set_host_ip(&address, "::1") < 0);
    CHECK(enet_address_set_host(&address, "localhost") == 0);
    CHECK(enet_address_get_host(&address, name, sizeof(name)) == 0 && name[0] != '\0');
    CHECK(enet_address_get_host(&address, name, 1) < 0);
#else
    CHECK(round_trip("::1") == 0);
#endif
    CHECK(round_trip("127.0.0.1") == 0);
    enet_deinitialize();
    return 0;
}
