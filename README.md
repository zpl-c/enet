<div align="center">
    <a href="https://github.com/zpl-c/enet"><img src="https://user-images.githubusercontent.com/2182108/111983468-d5593e80-8b12-11eb-9c59-8c78ecc0504e.png" alt="zpl/enet" /></a>
</div>

<br />

<div align="center">
    <a href="https://github.com/zpl-c/enet/actions"><img src="https://img.shields.io/github/actions/workflow/status/zpl-c/enet/tests.yml?branch=master&label=Tests&style=for-the-badge" alt="build status" /></a>
    <img src="https://img.shields.io/github/package-json/v/zpl-c/enet?style=for-the-badge" alt="version" /></a>
    <a href="https://discord.gg/2fZVEym"><img src="https://img.shields.io/discord/354670964400848898?color=7289DA&style=for-the-badge" alt="discord" /></a>
    <a href="LICENSE"><img src="https://img.shields.io/github/license/zpl-c/enet?style=for-the-badge" alt="license" /></a>
</div>

<br />

<div align="center">
  ENet - Simple, lightweight and reliable UDP networking library written on pure C
</div>

<div align="center">
  <sub>
    Brought to you by 
    <a href="https://github.com/lsalzman">@lsalzman</a>,
    <a href="https://github.com/inlife">@inlife</a>,
    <a href="https://github.com/zpl-zak">@zpl-zak</a>,
    <a href="https://github.com/nxrighthere">@nxrighthere</a>
    and other <a href="https://github.com/zpl-c/enet/graphs/contributors">contributors</a>
  </sub>
</div>

## Disclaimer

This is a fork of the original library [lsalzman/enet](https://github.com/lsalzman/enet). While original repo offers a stable, time-tested wonderful library,
we are trying to change some things, things, which can't be reflected on the main repo, like:

* integrated ipv6 support
* added monotonic time
* applied project-wide code style change
* cleaned up project
* single-header style code
* removed some of older/outdated methods
* and many other various changes

## Description

ENet's purpose is to provide a relatively thin, simple and robust network communication
layer on top of UDP (User Datagram Protocol). The primary feature it provides is optional
reliable, in-order delivery of packets, and fragmentation.

ENet omits certain higher level networking features such as authentication, lobbying,
server discovery, encryption, or other similar tasks that are particularly application
specific so that the library remains flexible, portable, and easily embeddable.

## Installation

On platforms without `poll.h`, define `ENET_USE_SELECT` before including the single header, or configure the CMake build with `-DENET_USE_SELECT=ON`. The default on non-Windows platforms remains `poll`.

If your target lacks 64-bit atomics, define `ENET_NO_ATOMICS` when compiling the implementation or use `-DENET_NO_ATOMICS=ON` with CMake. GCC and Clang select this automatically on targets without 64-bit compare-and-swap. In this mode `enet_time_get()` uses the system monotonic clock's origin. Use differences between timestamps to measure elapsed time.

On Unix-like systems, `ENET_IPV4_ONLY` builds can use `gethostbyname` and `gethostbyaddr` when the modern resolver is unavailable. ENet detects missing resolver flags, or you can define `ENET_NO_GETADDRINFO` explicitly. On systems without `CMSG_SPACE`, ENet uses `sendto` and `recvfrom`. Bind the server to a specific local address if replies must use that address, since this fallback cannot select a source address per datagram.

Download file [releases/latest/enet.h](https://github.com/zpl-c/enet/releases/latest/download/enet.h) and just add to your project.

## Usage (Shared library)

Build the shared library:

```sh
$ cmake -B build -DENET_SHARED=1 -DCMAKE_BUILD_TYPE=Release
$ cmake --build build
```

Use it:

```c
#define ENET_DLL
#include <enet.h>
#include <stdio.h>

int main(void) {
    if (enet_initialize () != 0) {
        printf("An error occurred while initializing ENet.\n");
        return 1;
    }

    enet_deinitialize();
    return 0;
}
```

## Usage (Static library)

Build the static library:

```sh
$ cmake -B build -DENET_STATIC=1 -DCMAKE_BUILD_TYPE=Release
$ cmake --build build
```

Use it:

```c
#include <enet.h>
#include <stdio.h>

int main(void) {
    if (enet_initialize () != 0) {
        printf("An error occurred while initializing ENet.\n");
        return 1;
    }

    enet_deinitialize();
    return 0;
}
```

## Usage (Single Header, Preferred)

Define `ENET_IMPLEMENTATION` in exactly one source file per program before
including `enet.h`. Save the examples below as `server.c` and `client.c`.
From the repository root on Linux or macOS, build and start the server with

```sh
cc -Iinclude server.c -o server
cc -Iinclude client.c -o client
./server
```

In another terminal, run `./client`. It connects to `127.0.0.1` on UDP port
7777, sends a five-byte message and disconnects. The server stays up for
more clients. Stop it with Ctrl+C.

For a remote server, run `./client <server-address>` with its reachable IP
address or hostname. Loopback always points to the client's own machine.
Allow inbound **UDP** on port 7777 in the server firewall and any cloud
firewall. If the server is behind NAT, forward that UDP port to the server.

### Server

`ENET_HOST_ANY` listens on all local addresses. To restrict the listener,
use `enet_address_set_host` with a specific local address and check its result.
Both peers must call `enet_host_service` regularly to send and receive packets.
A return value of zero means the wait expired with no event.

```c
#define ENET_IMPLEMENTATION
#include "enet.h"
#include <stdio.h>

int main(void) {
    ENetAddress address = {0};
    ENetEvent event;
    if (enet_initialize() != 0) return 1;

    address.host = ENET_HOST_ANY;
    address.port = 7777;
    ENetHost *server = enet_host_create(&address, 32, 1, 0, 0);
    if (server == NULL) {
        fprintf(stderr, "Could not listen on UDP port %u.\n", (unsigned)address.port);
        enet_deinitialize();
        return 1;
    }

    printf("Listening on UDP port %u.\n", (unsigned)address.port);
    for (;;) {
        int result = enet_host_service(server, &event, 1000);
        if (result < 0) break;
        if (result == 0) continue;

        switch (event.type) {
            case ENET_EVENT_TYPE_CONNECT: {
                char ip[64];
                if (enet_address_get_host_ip(&event.peer->address, ip, sizeof ip) == 0)
                    printf("Connected to %s on port %u.\n", ip, (unsigned)event.peer->address.port);
                break;
            }
            case ENET_EVENT_TYPE_RECEIVE:
                printf("Received %zu bytes on channel %u.\n",
                       event.packet->dataLength, (unsigned)event.channelID);
                enet_packet_destroy(event.packet);
                break;
            case ENET_EVENT_TYPE_DISCONNECT:
                puts("Client disconnected.");
                break;
            case ENET_EVENT_TYPE_DISCONNECT_TIMEOUT:
                puts("Client timed out.");
                break;
            case ENET_EVENT_TYPE_NONE:
                break;
        }
    }

    fprintf(stderr, "Server service failed.\n");
    enet_host_destroy(server);
    enet_deinitialize();
    return 1;
}
```

### Client

A successful `enet_peer_send` transfers ownership of the packet to ENet.
Use `enet_peer_disconnect_later` to let the reliable send finish before
disconnecting. Keep servicing the host until the disconnect event arrives
or the application's deadline expires.

```c
#define ENET_IMPLEMENTATION
#include "enet.h"
#include <stdio.h>

static int send_hello(ENetHost *client, const char *host) {
    ENetAddress address = {0};
    ENetEvent event;
    if (enet_address_set_host(&address, host) < 0) {
        fprintf(stderr, "Could not resolve %s.\n", host);
        return 1;
    }
    address.port = 7777;
    printf("Connecting to %s on UDP port %u.\n", host, (unsigned)address.port);
    ENetPeer *peer = enet_host_connect(client, &address, 1, 0);
    if (peer == NULL || enet_host_service(client, &event, 5000) <= 0 ||
        event.type != ENET_EVENT_TYPE_CONNECT) {
        fprintf(stderr, "Connection failed.\n");
        return 1;
    }

    ENetPacket *packet = enet_packet_create("hello", 5, ENET_PACKET_FLAG_RELIABLE);
    if (packet == NULL) return 1;
    if (enet_peer_send(peer, 0, packet) < 0) {
        enet_packet_destroy(packet);
        return 1;
    }

    enet_peer_disconnect_later(peer, 0);
    enet_uint32 start = enet_time_get();
    for (;;) {
        enet_uint32 elapsed = enet_time_get() - start;
        if (elapsed >= 3000 || enet_host_service(client, &event, 3000 - elapsed) <= 0)
            break;
        if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
        if (event.type == ENET_EVENT_TYPE_DISCONNECT_TIMEOUT) break;
        if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
            puts("Disconnected.");
            return 0;
        }
    }
    fprintf(stderr, "Disconnect failed.\n");
    return 1;
}

int main(int argc, char **argv) {
    if (enet_initialize() != 0) return 1;
    ENetHost *client = enet_host_create(NULL, 1, 1, 0, 0);
    int status = 1;
    if (client != NULL) {
        status = send_hello(client, argc > 1 ? argv[1] : "127.0.0.1");
        enet_host_destroy(client);
    }
    enet_deinitialize();
    return status;
}
```

## Peer timeouts

The wait passed to `enet_host_service` limits a single call.
`enet_peer_timeout(peer, limit, minimum, maximum)` controls when ENet gives
up on unacknowledged reliable traffic. Passing zero for any setting selects
its default.

ENet estimates the retry interval from the round-trip time plus four times
its variance. At a retry check, either condition can disconnect the peer.

* The maximum time has elapsed (default 30,000 ms).
* The minimum time has elapsed (default 5,000 ms) **and**
  `2^(send attempts - 1)` has reached the limit (default 32).

The first send counts as attempt one, so the default limit is reached on
the sixth unanswered send. Even if all six attempts fit into one second,
the minimum still gives the peer five seconds to respond. ENet measures
elapsed time from the earliest timed-out send and clears that timer when
it processes an acknowledgement.

## IPv6 scopes and discovery

Use a unicast address with `enet_host_connect`. ENet checks the reply's
source address and port against the peer you chose. It doesn't search
interfaces for servers or connect to the first reply to an IPv4 broadcast
or IPv6 multicast such as `ff02::1`. Implement discovery separately, then
connect to the server's unicast address. `enet_host_broadcast` sends a
packet to peers that are already connected.

For a link-local IPv6 address, specify the local interface. On systems
whose resolver supports zone identifiers, `enet_address_set_host` accepts
names such as `fe80::1%eth0` or `fe80::1%26` and stores the index in
`address.sin6_scope_id`. Check the return value. For a portable alternative
in dual-stack builds, parse the bare IPv6 address with
`enet_address_set_host` and set `address.sin6_scope_id` to the local
interface index yourself. The numeric-only `enet_address_set_host_ip`
doesn't handle zone suffixes on all platforms.

## Tutorials

More information, examples and tutorials can be found at the official site: http://enet.bespin.org/



