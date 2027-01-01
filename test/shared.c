/* Links against the enet shared library instead of compiling enet in, the way
 * an application using the prebuilt release binaries would. This checks that
 * the library exports its API and, on Windows, that its import library links. */
#ifndef ENET_FEATURE_ADDRESS_MAPPING
#define ENET_FEATURE_ADDRESS_MAPPING
#endif
#include "enet.h"
#include <stdio.h>
#include <string.h>

static int freed;
static void ENET_CALLBACK packet_freed(void *packet) {
    if (packet != NULL) ++freed;
}

int main(void) {
    ENetVersion version;
    ENetAddress address;
    memset(&address, 0, sizeof(address));
    ENetPacket *packet, *copy;

    if (enet_initialize() != 0) {
        printf("An error occurred while initializing ENet.\n");
        return 1;
    }

    version = enet_linked_version();
    /* A consumer may opt into address mapping with a default-built library. */
    if (enet_address_set_host_ip(&address, "127.0.0.1") != 0) {
        enet_deinitialize();
        return 1;
    }

    packet = enet_packet_create("abc", 3, 0);
    if (packet == NULL) {
        enet_deinitialize();
        return 1;
    }
    copy = enet_packet_copy(packet);
    enet_packet_destroy(packet);
    if (copy == NULL) {
        enet_deinitialize();
        return 1;
    }
    packet = enet_packet_resize(copy, 8);
    if (packet == NULL || packet->dataLength != 8 || memcmp(packet->data, "abc", 3) != 0) {
        enet_packet_destroy(packet != NULL ? packet : copy);
        enet_deinitialize();
        return 1;
    }
#ifdef __cplusplus
    enet_packet_set_free_callback(packet, reinterpret_cast<void *>(packet_freed));
    enet_packet_set_free_callback(packet, nullptr);
#endif
    enet_packet_set_free_callback(packet, packet_freed);
    enet_packet_destroy(packet);
    enet_deinitialize();

    if (freed != 1) {
        printf("Expected one packet free callback.\n");
        return 1;
    }

    if (version != (ENetVersion) ENET_VERSION) {
        printf("Linked ENet version does not match the header.\n");
        return 1;
    }

    printf("Linked against shared ENet %u.%u.%u.\n",
        (unsigned)ENET_VERSION_GET_MAJOR(version),
        (unsigned)ENET_VERSION_GET_MINOR(version),
        (unsigned)ENET_VERSION_GET_PATCH(version));

    return 0;
}
