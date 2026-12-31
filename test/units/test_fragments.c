#include "enet.h"
#include "enet_unit.h"

/* Leave a gap at the start so the receiver has to wait for a retransmission. */
static enet_uint8 enet_test_first_fragment[ENET_PROTOCOL_MAXIMUM_MTU];
static size_t enet_test_first_fragment_length;

static int ENET_CALLBACK enet_test_drop_first_fragment(ENetHost *host, void *event) {
    (void)event;
    if (host->receivedDataLength != host->mtu) {
        return 0;
    }
    enet_test_first_fragment_length = host->receivedDataLength;
    memcpy(enet_test_first_fragment, host->receivedData, host->receivedDataLength);
    host->intercept = NULL;
    return 1;
}

static int enet_test_send_large_packet(ENetHost *client, ENetHost *server) {
    ENetAddress address = server->address;
    ENetEvent event;
    ENetPeer *peer;
    ENetPacket *packet;
    enet_uint32 start;
    size_t i;
    int received = 0;

    client->mtu = server->mtu = ENET_PROTOCOL_MINIMUM_MTU;
    client->checksum = server->checksum = enet_crc32;
    peer = enet_host_connect(client, &address, 1, 0);
    if (peer == NULL) return 0;

    start = enet_time_get();
    while (!client->connectedPeers || !server->connectedPeers) {
        if (enet_time_get() - start > 5000 ||
            enet_host_service(client, &event, 0) < 0 || enet_host_service(server, &event, 0) < 0) {
            return 0;
        }
    }

    /* Cross sequence zero and more than seven reliable windows in one packet (#74). */
    peer->channels[0].outgoingReliableSequenceNumber = 0xFFF0;
    server->peers[0].channels[0].incomingReliableSequenceNumber = 0xFFF0;
    enet_test_first_fragment_length = 0;
    server->intercept = enet_test_drop_first_fragment;
    packet = enet_packet_create(NULL, ENET_HOST_DEFAULT_MAXIMUM_PACKET_SIZE, ENET_PACKET_FLAG_RELIABLE);
    if (packet == NULL) return 0;
    for (i = 0; i < packet->dataLength; ++i) {
        packet->data[i] = (enet_uint8) (i ^ (i >> 8));
    }
    if (enet_peer_send(peer, 0, packet) < 0) {
        enet_packet_destroy(packet);
        return 0;
    }

    packet = enet_packet_create("end", 3, ENET_PACKET_FLAG_RELIABLE);
    if (packet == NULL) return 0;
    if (enet_peer_send(peer, 0, packet) < 0) {
        enet_packet_destroy(packet);
        return 0;
    }

    start = enet_time_get();
    while (enet_time_get() - start < 15000) {
        if (enet_host_service(client, &event, 0) < 0 || enet_host_service(server, &event, 0) < 0 ||
            !client->connectedPeers || !server->connectedPeers) {
            return 0;
        }

        if (event.type == ENET_EVENT_TYPE_RECEIVE) {
            int valid;
            packet = event.packet;
            if (received == 0) {
                valid = packet->dataLength == ENET_HOST_DEFAULT_MAXIMUM_PACKET_SIZE;
                for (i = 0; valid && i < packet->dataLength; ++i) {
                    valid = packet->data[i] == (enet_uint8) (i ^ (i >> 8));
                }
            } else {
                valid = received == 1 && packet->dataLength == 3 && memcmp(packet->data, "end", 3) == 0;
            }
            enet_packet_destroy(packet);
            if (!valid) return 0;
            ++received;
        }
        if (received == 2 && peer->reliableDataInTransit == 0) {
            ENetBuffer duplicate;
            enet_uint32 previousPackets = server->totalReceivedPackets;
            if (server->intercept != NULL || enet_test_first_fragment_length == 0 ||
                server->peers[0].totalWaitingData != 0) return 0;

            /* A delayed duplicate must be re-acknowledged without starting
             * another 32 MiB reassembly after the packet was delivered. */
            duplicate.data = enet_test_first_fragment;
            duplicate.dataLength = enet_test_first_fragment_length;
            if (enet_socket_send(client->socket, &server->address, &duplicate, 1) <= 0) return 0;
            start = enet_time_get();
            while (server->totalReceivedPackets == previousPackets && enet_time_get() - start < 1000) {
                if (enet_host_service(server, &event, 0) < 0) return 0;
                if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                    enet_packet_destroy(event.packet);
                    return 0;
                }
                ASSERT_SLEEP(1);
            }
            return server->totalReceivedPackets > previousPackets &&
                server->peers[0].totalWaitingData == 0 &&
                enet_list_empty(&server->peers[0].channels[0].incomingReliableCommands);
        }
    }
    return 0;
}

TEST(a_large_reliable_packet_survives_loss_and_sequence_wrap) {
    ENetAddress address = {0};
    ENetHost *server, *client;
    int delivered;

    ASSERT_THAT(enet_address_set_host(&address, "127.0.0.1"), 0);
    server = enet_host_create(&address, 1, 1, 0, 0);
    client = enet_host_create(NULL, 1, 1, 0, 0);
    delivered = server && client && enet_test_send_large_packet(client, server);
    if (client) enet_host_destroy(client);
    if (server) enet_host_destroy(server);
    ASSERT_THAT(delivered, 1, "the packet and the next reliable send should arrive once, with no stale reassembly after a duplicate");
}
