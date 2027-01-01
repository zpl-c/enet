#include "enet.h"
#include "enet_unit.h"

/* A host bound to one address must still accept connections.
 *
 * On a dual-stack build enet_address_set_host turns "127.0.0.1" into ::ffff:127.0.0.1, and a socket bound to a
 * v4-mapped address is demoted to a plain IPv4 one by some kernels (XNU), which then report the sender of every
 * datagram as a sockaddr_in. enet_socket_receive has to read it as such, or the address it stores matches no peer
 * and the handshake never completes. See issue #59. */

#define ENET_TEST_CONNECT_TIMEOUT_MS 5000

/* Drives a client and a server until both report ENET_EVENT_TYPE_CONNECT, or the time is up. */
static int enet_test_connects(const char *bindTo, enet_uint16 port) {
    ENetAddress address = {0};
    ENetHost *server = NULL, *client = NULL;
    int serverConnected = 0, clientConnected = 0;
    int waited = 0;

    address.port = port;
    if (bindTo == NULL) {
        address.host = ENET_HOST_ANY;
    } else if (enet_address_set_host(&address, bindTo) != 0) {
        return 0;
    }

    server = enet_host_create(&address, 1, 2, 0, 0);
    client = enet_host_create(NULL, 1, 2, 0, 0);

    if (server != NULL && client != NULL) {
        ENetAddress to = {0};
        to.port = port;

        if (enet_address_set_host(&to, "127.0.0.1") == 0 && enet_host_connect(client, &to, 2, 0) != NULL) {
            while (waited < ENET_TEST_CONNECT_TIMEOUT_MS && !(serverConnected && clientConnected)) {
                ENetEvent event;

                while (enet_host_service(server, &event, 0) > 0) {
                    if (event.type == ENET_EVENT_TYPE_CONNECT) { serverConnected = 1; }
                    if (event.type == ENET_EVENT_TYPE_RECEIVE) { enet_packet_destroy(event.packet); }
                }

                while (enet_host_service(client, &event, 0) > 0) {
                    if (event.type == ENET_EVENT_TYPE_CONNECT) { clientConnected = 1; }
                    if (event.type == ENET_EVENT_TYPE_RECEIVE) { enet_packet_destroy(event.packet); }
                }

                ASSERT_SLEEP(1);
                waited += 1;
            }
        }
    }

    if (client != NULL) { enet_host_destroy(client); }
    if (server != NULL) { enet_host_destroy(server); }

    return serverConnected && clientConnected;
}

TEST(connect_to_a_host_bound_to_every_address) {
    ASSERT_THAT(enet_test_connects(NULL, 49711), 1,
                "a client should connect to a host bound to ENET_HOST_ANY");
}

TEST(connect_to_a_host_bound_to_the_loopback_address) {
    ASSERT_THAT(enet_test_connects("127.0.0.1", 49712), 1,
                "a client should connect to a host bound to 127.0.0.1 alone");
}

#if !defined(ENET_IPV4_ONLY) || defined(__linux__) || defined(_WIN32)
/* A wildcard server needs the destination of the initial connect request to
 * send the verification and all subsequent packets from the same address. */
#ifdef _WIN32
#define ENET_TEST_LAST_SOCKET_ERROR WSAGetLastError()
#else
#define ENET_TEST_LAST_SOCKET_ERROR errno
#endif
static int enet_test_reply_from_local_address(const char *target) {
    ENetAddress binding = {0}, address = {0};
    ENetHost *server = NULL, *client = NULL;
    ENetPeer *serverPeer = NULL, *clientPeer = NULL;
    enet_uint32 start;
    int connected = 0, received = 0, result = 0;
    ENetEvent event;

    binding.host = ENET_HOST_ANY;
    server = enet_host_create(&binding, 1, 1, 0, 0);
    client = enet_host_create(NULL, 1, 1, 0, 0);
    if (server == NULL || client == NULL || enet_address_set_host(&address, target) < 0) goto done;
    address.port = server->address.port;
    clientPeer = enet_host_connect(client, &address, 1, 0);
    if (clientPeer == NULL) goto done;

    start = enet_time_get();
    while (enet_time_get() - start < 2000 && (!connected || serverPeer == NULL)) {
        int serviceResult;
        while ((serviceResult = enet_host_service(server, &event, 0)) > 0) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) serverPeer = event.peer;
            if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
        }
        if (serviceResult < 0) {
            fprintf(stderr, "server service error for %s: %d\n", target, ENET_TEST_LAST_SOCKET_ERROR);
            goto done;
        }
        while ((serviceResult = enet_host_service(client, &event, 0)) > 0) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) connected = 1;
            if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
        }
        if (serviceResult < 0) {
            fprintf(stderr, "client service error for %s: %d\n", target, ENET_TEST_LAST_SOCKET_ERROR);
            goto done;
        }
        ASSERT_SLEEP(1);
    }

    if (serverPeer != NULL && connected) {
        ENetSocketPacketInfo *route = &server->peerPacketInfos[serverPeer->incomingPeerID];
        ENetPacket *packet;
        if (!route->valid || !enet_host_equal(route->address.host, address.host)) {
            fprintf(stderr, "missing or wrong local route for %s: valid=%d interface=%u\n",
                target, route->valid, (unsigned)route->interfaceIndex);
            goto done;
        }
        packet = enet_packet_create("reply", 5, ENET_PACKET_FLAG_RELIABLE);
        if (packet == NULL) goto done;
        if (enet_peer_send(serverPeer, 0, packet) < 0) {
            enet_packet_destroy(packet);
            goto done;
        }

        start = enet_time_get();
        while (enet_time_get() - start < 2000 && !received) {
            while (enet_host_service(server, &event, 0) > 0) {
                if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
            }
            while (enet_host_service(client, &event, 0) > 0) {
                if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                    received = event.packet->dataLength == 5 && memcmp(event.packet->data, "reply", 5) == 0;
                    enet_packet_destroy(event.packet);
                }
            }
            ASSERT_SLEEP(1);
        }
    }
    if (!connected || serverPeer == NULL || !received) {
        fprintf(stderr, "reply to %s: clientConnected=%d serverConnected=%d received=%d, datagrams=%u/%u\n",
            target, connected, serverPeer != NULL, received,
            (unsigned)client->totalReceivedPackets, (unsigned)server->totalReceivedPackets);
    }
    result = connected && serverPeer != NULL && received;

done:
    if (client != NULL) enet_host_destroy(client);
    if (server != NULL) enet_host_destroy(server);
    return result;
}
#endif

#ifndef ENET_IPV4_ONLY
TEST(wildcard_replies_from_the_requested_ipv6_address) {
    ASSERT_THAT(enet_test_reply_from_local_address("::1"), 1,
                "the server should keep the local IPv6 destination for its reply");
}
#endif

#ifdef __linux__
TEST(wildcard_replies_from_the_requested_ipv4_address) {
    ASSERT_THAT(enet_test_reply_from_local_address("127.0.0.2"), 1,
                "the server should reply from the requested IPv4 address on a dual-stack or IPv4 socket");
}

TEST(wildcard_keeps_separate_reply_addresses_for_peers) {
    const char *names[] = {"127.0.0.1", "127.0.0.2"};
    ENetAddress binding = {0}, targets[2] = {0};
    ENetHost *server = NULL, *clients[2] = {NULL, NULL};
    ENetPeer *serverPeers[2] = {NULL, NULL};
    int connected[2] = {0, 0}, replied[2] = {0, 0}, ok = 0;
    ENetEvent event;
    enet_uint32 start;
    int i;

    binding.host = ENET_HOST_ANY;
    server = enet_host_create(&binding, 2, 1, 0, 0);
    if (server == NULL) goto done;
    for (i = 0; i < 2; ++i) {
        ENetPeer *peer;
        if (enet_address_set_host(&targets[i], names[i]) < 0) goto done;
        targets[i].port = server->address.port;
        clients[i] = enet_host_create(NULL, 1, 1, 0, 0);
        if (clients[i] == NULL) goto done;
        peer = enet_host_connect(clients[i], &targets[i], 1, 0);
        if (peer == NULL) goto done;
    }

    start = enet_time_get();
    while (enet_time_get() - start < 3000 && (!connected[0] || !connected[1] || !serverPeers[0] || !serverPeers[1])) {
        while (enet_host_service(server, &event, 0) > 0) {
            if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                if (event.packet->dataLength == 1 && event.packet->data[0] < 2)
                    serverPeers[event.packet->data[0]] = event.peer;
                enet_packet_destroy(event.packet);
            }
        }
        for (i = 0; i < 2; ++i) {
            while (enet_host_service(clients[i], &event, 0) > 0) {
                if (event.type == ENET_EVENT_TYPE_CONNECT) {
                    enet_uint8 label = (enet_uint8)i;
                    ENetPacket *packet = enet_packet_create(&label, 1, ENET_PACKET_FLAG_RELIABLE);
                    connected[i] = 1;
                    if (packet == NULL) goto done;
                    if (enet_peer_send(event.peer, 0, packet) < 0) {
                        enet_packet_destroy(packet);
                        goto done;
                    }
                }
                if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
            }
        }
        ASSERT_SLEEP(1);
    }
    if (!connected[0] || !connected[1] || !serverPeers[0] || !serverPeers[1]) goto done;

    for (i = 0; i < 2; ++i) {
        ENetSocketPacketInfo *route = &server->peerPacketInfos[serverPeers[i]->incomingPeerID];
        enet_uint8 label = (enet_uint8)i;
        ENetPacket *packet = enet_packet_create(&label, 1, ENET_PACKET_FLAG_RELIABLE);
        if (!route->valid || !enet_host_equal(route->address.host, targets[i].host) || packet == NULL) {
            if (packet != NULL) enet_packet_destroy(packet);
            goto done;
        }
        if (enet_peer_send(serverPeers[i], 0, packet) < 0) {
            enet_packet_destroy(packet);
            goto done;
        }
    }

    start = enet_time_get();
    while (enet_time_get() - start < 2000 && (!replied[0] || !replied[1])) {
        while (enet_host_service(server, &event, 0) > 0) {
            if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
        }
        for (i = 0; i < 2; ++i) {
            while (enet_host_service(clients[i], &event, 0) > 0) {
                if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                    replied[i] = event.packet->dataLength == 1 && event.packet->data[0] == i;
                    enet_packet_destroy(event.packet);
                }
            }
        }
        ASSERT_SLEEP(1);
    }
    ok = replied[0] && replied[1] && serverPeers[0] != serverPeers[1];

done:
    for (i = 0; i < 2; ++i) if (clients[i] != NULL) enet_host_destroy(clients[i]);
    if (server != NULL) enet_host_destroy(server);
    ASSERT_THAT(ok, 1, "two peers should receive replies from their respective local server addresses");
}
#endif

#if defined(_WIN32)
TEST(wildcard_records_the_ipv4_destination) {
    ASSERT_THAT(enet_test_reply_from_local_address("127.0.0.1"), 1,
                "packet information should record IPv4 destinations on Windows sockets");
}
#endif
