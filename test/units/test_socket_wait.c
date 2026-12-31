#include "enet.h"
#include "enet_unit.h"

TEST(socket_wait_reports_readiness_and_timeout) {
    ENetAddress address = {0};
    ENetSocket socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    enet_uint32 condition;
    int result;

    ASSERT_THAT(socket != ENET_SOCKET_NULL, true);
    address.host = ENET_HOST_ANY;
    address.port = ENET_PORT_ANY;
    ASSERT_THAT(enet_socket_bind(socket, &address), 0);

    condition = ENET_SOCKET_WAIT_SEND | ENET_SOCKET_WAIT_RECEIVE;
    result = enet_socket_wait(socket, &condition, 0);
    ASSERT_THAT(result, 0);
    ASSERT_THAT((condition & ENET_SOCKET_WAIT_SEND) != 0, true);
    ASSERT_THAT((condition & ENET_SOCKET_WAIT_RECEIVE) == 0, true);

    condition = ENET_SOCKET_WAIT_RECEIVE | ENET_SOCKET_WAIT_INTERRUPT;
    result = enet_socket_wait(socket, &condition, 1);
    ASSERT_THAT(result, 0);
    ASSERT_THAT(condition, ENET_SOCKET_WAIT_NONE);

    enet_socket_destroy(socket);
}

/* Keep one datagram ready at a time so the test doesn't depend on the OS
 * buffering a whole receive batch before the first call to host_service. */
static int enet_test_queue_datagram(ENetHost *host) {
    enet_uint8 byte = 1;
    enet_uint32 condition = ENET_SOCKET_WAIT_RECEIVE;
    return enet_host_send_raw(host, &host->address, &byte, 1) == 1 &&
        enet_socket_wait(host->socket, &condition, 1000) == 0 &&
        (condition & ENET_SOCKET_WAIT_RECEIVE) != 0;
}

static int ENET_CALLBACK enet_test_consume_batch(ENetHost *host, void *event) {
    (void)event;
    /* A real intercept error on the next datagram must still propagate. */
    if (host->totalReceivedPackets > 256) return -1;
    return enet_test_queue_datagram(host) ? 1 : -1;
}

TEST(a_full_receive_batch_yields_without_a_service_error) {
    ENetAddress address = {0};
    ENetHost *host;
    ENetEvent event;
    enet_uint32 firstCount, total;
    int first, second;

    ASSERT_THAT(enet_address_set_host(&address, "127.0.0.1"), 0);
    host = enet_host_create(&address, 1, 1, 0, 0);
    ASSERT_THAT(host != NULL, true);
    enet_host_set_intercept(host, enet_test_consume_batch);
    first = enet_test_queue_datagram(host) ? enet_host_service(host, &event, 0) : -1;
    firstCount = host->totalReceivedPackets;
    second = enet_host_service(host, &event, 0);
    total = host->totalReceivedPackets;
    enet_host_destroy(host);

    ASSERT_THAT(firstCount, 256);
    ASSERT_THAT(first, 0, "processing a full batch without an event should succeed");
    ASSERT_THAT(total, 257);
    ASSERT_THAT(second, -1, "the next call should report the intercept error");
}
