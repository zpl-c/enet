#include "enet.h"
#include "enet_unit.h"

/* An unreliable packet sent with ENET_PACKET_FLAG_UNTHROTTLED must not be dropped by the packet throttle. See issue
 * #94. */

#define ENET_TEST_THROTTLE_PACKETS 64
#define ENET_TEST_THROTTLE_CONNECT_TIMEOUT_MS 5000
#define ENET_TEST_THROTTLE_RECEIVE_TIMEOUT_MS 500

#define ENET_TEST_THROTTLED 'T'
#define ENET_TEST_UNTHROTTLED 'U'

typedef struct {
    ENetHost *server;
    ENetHost *client;
    ENetPeer *peer;
} ENetTestThrottlePair;

/* Connects a client to a server on the loopback address and closes the client's packet throttle: a throttle of 0 that
 * cannot grow lets only one unreliable packet in 32 through. Returns 1 once both sides are connected. */
static int enet_test_throttle_open(ENetTestThrottlePair *pair, enet_uint16 port) {
    ENetAddress address = {0};
    int serverConnected = 0, clientConnected = 0, waited = 0;

    pair->server = NULL;
    pair->client = NULL;
    pair->peer = NULL;

    if (enet_address_set_host(&address, "127.0.0.1") != 0) {
        return 0;
    }
    address.port = port;

    pair->server = enet_host_create(&address, 1, 1, 0, 0);
    pair->client = enet_host_create(NULL, 1, 1, 0, 0);

    if (pair->server != NULL && pair->client != NULL) {
        pair->peer = enet_host_connect(pair->client, &address, 1, 0);
    }

    while (pair->peer != NULL && waited < ENET_TEST_THROTTLE_CONNECT_TIMEOUT_MS &&
           !(serverConnected && clientConnected)) {
        ENetEvent event;

        while (enet_host_service(pair->server, &event, 0) > 0) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) { serverConnected = 1; }
            if (event.type == ENET_EVENT_TYPE_RECEIVE) { enet_packet_destroy(event.packet); }
        }

        while (enet_host_service(pair->client, &event, 0) > 0) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) { clientConnected = 1; }
            if (event.type == ENET_EVENT_TYPE_RECEIVE) { enet_packet_destroy(event.packet); }
        }

        ASSERT_SLEEP(1);
        waited += 1;
    }

    if (!(serverConnected && clientConnected)) {
        return 0;
    }

    pair->peer->packetThrottle = 0;
    pair->peer->packetThrottleLimit = 0;
    pair->peer->packetThrottleAcceleration = 0;

    return 1;
}

/* Queues one unsequenced packet holding the given tag, with ENET_PACKET_FLAG_UNTHROTTLED for the unthrottled tag. */
static void enet_test_throttle_queue(ENetTestThrottlePair *pair, enet_uint8 tag) {
    enet_uint32 flags = ENET_PACKET_FLAG_UNSEQUENCED;
    ENetPacket *packet;

    if (tag == ENET_TEST_UNTHROTTLED) {
        flags |= ENET_PACKET_FLAG_UNTHROTTLED;
    }

    packet = enet_packet_create(&tag, sizeof(tag), flags);
    if (packet != NULL && enet_peer_send(pair->peer, 0, packet) != 0) {
        enet_packet_destroy(packet);
    }
}

/* Services both hosts until the server has received the expected number of packets holding the given tag, or the
 * time is up, and returns how many it received. Packets holding any other tag are counted in *others. */
static int enet_test_throttle_receive(ENetTestThrottlePair *pair, enet_uint8 tag, int expected, int *others) {
    int received = 0, waited = 0;

    *others = 0;

    while (waited < ENET_TEST_THROTTLE_RECEIVE_TIMEOUT_MS && received < expected) {
        ENetEvent event;

        while (enet_host_service(pair->server, &event, 0) > 0) {
            if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                if (event.packet->dataLength == 1 && event.packet->data[0] == tag) {
                    received += 1;
                } else {
                    *others += 1;
                }
                enet_packet_destroy(event.packet);
            }
        }

        while (enet_host_service(pair->client, &event, 0) > 0) {
            if (event.type == ENET_EVENT_TYPE_RECEIVE) { enet_packet_destroy(event.packet); }
        }

        ASSERT_SLEEP(1);
        waited += 1;
    }

    return received;
}

static void enet_test_throttle_close(ENetTestThrottlePair *pair) {
    if (pair->client != NULL) { enet_host_destroy(pair->client); }
    if (pair->server != NULL) { enet_host_destroy(pair->server); }
}

/* Sends ENET_TEST_THROTTLE_PACKETS packets with the given tag, flushing after each one, and returns how many arrived,
 * or -1 if the hosts did not connect. */
static int enet_test_throttle_send_each(enet_uint16 port, enet_uint8 tag) {
    ENetTestThrottlePair pair;
    int received = -1, others, i;

    if (enet_test_throttle_open(&pair, port)) {
        for (i = 0; i < ENET_TEST_THROTTLE_PACKETS; ++i) {
            enet_test_throttle_queue(&pair, tag);
            enet_host_flush(pair.client);
        }
        received = enet_test_throttle_receive(&pair, tag, ENET_TEST_THROTTLE_PACKETS, &others);
    }

    enet_test_throttle_close(&pair);
    return received;
}

TEST(throttle_drops_unreliable_packets) {
    int received = enet_test_throttle_send_each(49713, ENET_TEST_THROTTLED);

    ASSERT_THAT(received != -1, 1, "the client should connect to the server");
    ASSERT_THAT(received < ENET_TEST_THROTTLE_PACKETS, 1,
                "a closed throttle should drop unreliable packets sent without ENET_PACKET_FLAG_UNTHROTTLED");
}

TEST(throttle_keeps_unthrottled_packets) {
    ASSERT_THAT(enet_test_throttle_send_each(49714, ENET_TEST_UNTHROTTLED), ENET_TEST_THROTTLE_PACKETS,
                "every packet sent with ENET_PACKET_FLAG_UNTHROTTLED should arrive");
}

/* When the throttle drops a packet it also drops the queued commands that follow it with the same sequence numbers,
 * which all unsequenced commands share. Unthrottled packets queued behind it must survive that too. */
TEST(throttle_keeps_unthrottled_packets_queued_after_a_dropped_one) {
    ENetTestThrottlePair pair;
    int received = -1, others = -1, i;

    if (enet_test_throttle_open(&pair, 49715)) {
        enet_test_throttle_queue(&pair, ENET_TEST_THROTTLED);
        for (i = 0; i < ENET_TEST_THROTTLE_PACKETS; ++i) {
            enet_test_throttle_queue(&pair, ENET_TEST_UNTHROTTLED);
        }
        enet_host_flush(pair.client);
        received = enet_test_throttle_receive(&pair, ENET_TEST_UNTHROTTLED, ENET_TEST_THROTTLE_PACKETS, &others);
    }

    enet_test_throttle_close(&pair);

    ASSERT_THAT(others, 0,
                "the closed throttle should drop the first packet, which has no ENET_PACKET_FLAG_UNTHROTTLED");
    ASSERT_THAT(received, ENET_TEST_THROTTLE_PACKETS,
                "unthrottled packets queued after a throttled one should all arrive");
}
