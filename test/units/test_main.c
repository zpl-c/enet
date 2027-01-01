#include <stdio.h>

#include "enet.h"
#include "enet_unit.h"
#include "test_times.c"
#include "test_connect.c"
#include "test_socket_wait.c"
#include "test_checksum.c"
#include "test_fragments.h"
#include "test_throttle.c"

int main(void) {
    if (enet_initialize() != 0) {
        printf("An error occurred while initializing ENet.\n");
        return 1;
    }

    int failed = run_all_tests();

    enet_deinitialize();

    return failed;
}
