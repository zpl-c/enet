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
