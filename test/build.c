#define _WINSOCK_DEPRECATED_NO_WARNINGS

/* Memory trackers can define function-like macros before including ENet (#36). */
#include <stdlib.h>
#define malloc(size) (malloc)(size)
#define free(ptr) (free)(ptr)
#define ENET_IMPLEMENTATION
#include "enet.h"
#undef malloc
#undef free
#include <stdio.h>

#ifdef ENET_USE_MORE_PEERS
#define MAX_CLIENTS 5000
#else
#define MAX_CLIENTS 32
#endif

typedef struct {
    ENetHost *host;
    ENetPeer *peer;
    int replied;
} Client;

static Client clients[MAX_CLIENTS];
static unsigned connected, replies, disconnected, closed;

static int service_host(ENetHost *host, ENetEvent *event, const char *role) {
    enet_uint32 before = host->totalReceivedPackets;
    int result = enet_host_service(host, event, 0);
    if (result < 0) {
#ifdef _WIN32
        int error = WSAGetLastError();
#else
        int error = errno;
#endif
        fprintf(stderr, "%s service failed after receiving %u datagrams in one call (last socket error %d)\n",
                role, (unsigned)(host->totalReceivedPackets - before), error);
    }
    return result;
}

/* Return the client's connection data over its own route, including for
 * peer IDs that need the extra header byte. */
static int service_server(ENetHost *server) {
    ENetEvent event;
    int result;
    while ((result = service_host(server, &event, "server")) > 0) {
        if (event.type == ENET_EVENT_TYPE_CONNECT) {
            ENetPacket *packet = enet_packet_create(&event.data, sizeof(event.data), ENET_PACKET_FLAG_RELIABLE);
            if (packet == NULL) return -1;
            if (enet_peer_send(event.peer, 0, packet) < 0) {
                enet_packet_destroy(packet);
                return -1;
            }
            ++connected;
        } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
            ++disconnected;
        } else {
            fprintf(stderr, "Unexpected server event %d\n", (int)event.type);
            if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
            return -1;
        }
    }
    return result;
}

static int service_client(enet_uint32 id) {
    Client *client = &clients[id];
    ENetEvent event;
    int result;
    while ((result = service_host(client->host, &event, "client")) > 0) {
        if (event.type == ENET_EVENT_TYPE_RECEIVE) {
            int match = event.packet->dataLength == sizeof(id) && memcmp(event.packet->data, &id, sizeof(id)) == 0;
            enet_packet_destroy(event.packet);
            if (!match || client->replied) {
                fprintf(stderr, "Client %u received a %s reply\n", (unsigned)id, match ? "duplicate" : "mismatched");
                return -1;
            }
            client->replied = 1;
            ++replies;
        } else if (event.type == ENET_EVENT_TYPE_DISCONNECT && client->replied) {
            ++closed;
        } else if (event.type != ENET_EVENT_TYPE_CONNECT) {
            fprintf(stderr, "Unexpected event %d on client %u\n", (int)event.type, (unsigned)id);
            return -1;
        }
    }
    return result;
}

static int run_clients(ENetHost *server) {
    ENetAddress targets[2] = {0};
    enet_uint32 i, start;
    int closing = 0;
    targets[0].port = targets[1].port = server->address.port;
    if (enet_address_set_host(&targets[0], "127.0.0.1") < 0) return 1;
#if defined(__linux__)
    if (enet_address_set_host(&targets[1], "127.0.0.2") < 0) return 1;
#elif !defined(ENET_IPV4_ONLY)
    if (enet_address_set_host(&targets[1], "::1") < 0) return 1;
#else
    targets[1] = targets[0];
#endif

    for (i = 0; i < MAX_CLIENTS; ++i) {
        clients[i].host = enet_host_create(NULL, 1, 2, 0, 0);
        if (!clients[i].host) return 1;
        clients[i].peer = enet_host_connect(clients[i].host, &targets[i % 2], 2, i);
        if (!clients[i].peer) return 1;
    }

    /* Drain the server between batches so thousands of simultaneous
     * handshakes or disconnects don't overflow the UDP receive queue. */
    start = enet_time_get();
    while (enet_time_get() - start < 60000) {
        for (i = 0; i < MAX_CLIENTS; ++i) {
            if (service_client(i) < 0) return 1;
            if ((i + 1) % 64 == 0 && service_server(server) < 0) return 1;
        }
        if (service_server(server) < 0) return 1;
        if (!closing && replies == MAX_CLIENTS) {
            if (server->connectedPeers != MAX_CLIENTS || connected != MAX_CLIENTS) return 1;
            closing = 1;
            for (i = 0; i < MAX_CLIENTS; ++i) enet_peer_disconnect(clients[i].peer, 0);
        }
        if (closed == MAX_CLIENTS && disconnected == MAX_CLIENTS) return 0;
    }
    return 1;
}

int main(void) {
    ENetAddress address = {0};
    ENetHost *server;
    unsigned i;
    int status;
    if (enet_initialize() != 0) return 1;

    address.host = ENET_HOST_ANY;
    server = enet_host_create(&address, MAX_CLIENTS, 2, 0, 0);
    status = server == NULL || run_clients(server);
    printf("%u clients: %u connected, %u replies, %u server and %u client disconnects.\n",
           (unsigned)MAX_CLIENTS, connected, replies, disconnected, closed);

    for (i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].host != NULL) enet_host_destroy(clients[i].host);
    }
    if (server != NULL) enet_host_destroy(server);
    enet_deinitialize();
    return status;
}
