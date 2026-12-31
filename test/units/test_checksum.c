#include "enet.h"
#include "enet_unit.h"

/* A datagram must never be larger than the peer's MTU, checksum or not.
 *
 * With host->checksum set, the four checksum bytes follow the protocol header. They have to count against the same
 * budget as the commands packed behind them: the receiver reads at most host->mtu bytes and silently skips a
 * datagram that does not fit, so a datagram of mtu + 4 bytes is lost, and the reliable commands in it are resent in
 * the same shape until the peer times out. */

#define ENET_TEST_CHECKSUM_TIMEOUT_MS 2000

/* Connects two hosts over the loopback interface, sends one reliable packet of `firstLength` bytes and, unless
 * `secondLength` is 0, a second one right behind it, and reports how many of them the server received in time. */
static int enet_test_send_packets(int useChecksum, enet_uint16 port, size_t firstLength, size_t secondLength) {
    static enet_uint8 data[4096];
    ENetAddress address = {0};
    ENetHost *server = NULL, *client = NULL;
    ENetPeer *peer = NULL;
    int serverConnected = 0, clientConnected = 0;
    int received = 0;
    int waited = 0;
    int expected = secondLength > 0 ? 2 : 1;

    address.port = port;
    if (enet_address_set_host(&address, "127.0.0.1") != 0) {
        return -1;
    }

#ifdef ENET_USE_MORE_PEERS
    /* Reserve the low slots without opening 2048 sockets. The first free peer ID now needs an extra header byte. */
    server = enet_host_create(&address, 2049, 1, 0, 0);
    if (server != NULL) {
        for (size_t i = 0; i < 2048; ++i) {
            server->peers[i].state = ENET_PEER_STATE_ZOMBIE;
        }
    }
#else
    server = enet_host_create(&address, 1, 1, 0, 0);
#endif
    client = enet_host_create(NULL, 1, 1, 0, 0);

    if (server != NULL && client != NULL) {
        if (useChecksum) {
            server->checksum = enet_crc32;
            client->checksum = enet_crc32;
        }

        peer = enet_host_connect(client, &address, 1, 0);
    }

    if (peer != NULL) {
        int sent = 0;

        while (waited < ENET_TEST_CHECKSUM_TIMEOUT_MS && received < expected) {
            ENetEvent event;

            while (enet_host_service(server, &event, 0) > 0) {
                if (event.type == ENET_EVENT_TYPE_CONNECT) { serverConnected = 1; }
                if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                    received += 1;
                    enet_packet_destroy(event.packet);
                }
            }

            while (enet_host_service(client, &event, 0) > 0) {
                if (event.type == ENET_EVENT_TYPE_CONNECT) { clientConnected = 1; }
                if (event.type == ENET_EVENT_TYPE_RECEIVE) { enet_packet_destroy(event.packet); }
            }

            /* Flush once so the sender packs both commands together if the full header leaves enough room. */
            if (!sent && serverConnected && clientConnected) {
                enet_peer_send(peer, 0, enet_packet_create(data, firstLength, ENET_PACKET_FLAG_RELIABLE));
                if (secondLength > 0) {
                    enet_peer_send(peer, 0, enet_packet_create(data, secondLength, ENET_PACKET_FLAG_RELIABLE));
                }
                enet_host_flush(client);
                sent = 1;
            }

            ASSERT_SLEEP(1);
            waited += 1;
        }
    }

    if (client != NULL) { enet_host_destroy(client); }
    if (server != NULL) { enet_host_destroy(server); }

    return received;
}

/* Two reliable packets whose commands add up to exactly `mtu - slack` bytes behind the protocol header. */
static int enet_test_packed_datagram(int useChecksum, enet_uint16 port, size_t slack) {
    size_t budget = ENET_HOST_DEFAULT_MTU - sizeof(ENetProtocolHeader) - 2 * sizeof(ENetProtocolSendReliable) - slack;

    return enet_test_send_packets(useChecksum, port, 1000, budget - 1000);
}

TEST(packets_filling_the_mtu_arrive_without_a_checksum) {
    ASSERT_THAT(enet_test_packed_datagram(0, 49721, 0), 2,
                "two reliable packets filling the MTU exactly should both arrive");
}

TEST(packets_filling_the_mtu_arrive_with_a_checksum) {
    ASSERT_THAT(enet_test_packed_datagram(1, 49722, 0), 2,
                "with a checksum set, two reliable packets that would fill the MTU should both arrive");
}

TEST(packets_within_the_checksum_size_of_the_mtu_arrive_with_a_checksum) {
    size_t slack;

    /* Cover the last byte that forces a split and the first one that lets both commands fit. */
    size_t overhead = sizeof(enet_uint32);
#ifdef ENET_USE_MORE_PEERS
    overhead += sizeof(enet_uint8);
#endif
    for (slack = 1; slack <= overhead; ++slack) {
        ASSERT_THAT(enet_test_packed_datagram(1, 49723, slack), 2,
                    "with a checksum set, two reliable packets just under the MTU should both arrive");
    }
}

TEST(a_fragmented_packet_arrives_with_a_checksum) {
    /* Every fragment but the last one fills a datagram, checksum included, to the byte. */
    ASSERT_THAT(enet_test_send_packets(1, 49724, 3000, 0), 1,
                "with a checksum set, a packet of several fragments should arrive");
}
