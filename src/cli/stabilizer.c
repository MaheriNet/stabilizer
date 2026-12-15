/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/*
 * stabilizer: command-line control for the Stabilizer demo over QNX message passing.
 *
 *   stabilizer help
 *   stabilizer list                     devices and their state
 *   stabilizer global                   show all devices connected to the hub
 *   stabilizer filter <device>          show one device
 *   stabilizer start <device|all>       start the fault scenario
 *   stabilizer status [device]          layers and live part values
 *   stabilizer confirm [device]         operator presence + confirmation (local console)
 *   stabilizer reset <device|all>       back to NORMAL
 *   stabilizer incidents [domain]       real incidents analyzed
 *
 * Devices: aircraft, train, car, drone, space
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include "stabilizer_ipc.h"

int main(int argc, char **argv)
{
    stabilizer_msg_t msg = { .type = STABILIZER_MSG_CMD };
    char reply[STABILIZER_REPLY_MAX];

    if (argc < 2) {
        snprintf(msg.cmd, sizeof msg.cmd, "help");
    } else {
        size_t len = 0;
        for (int i = 1; i < argc && len < sizeof msg.cmd - 1; i++)
            len += (size_t)snprintf(msg.cmd + len, sizeof msg.cmd - len, "%s%s", i > 1 ? " " : "", argv[i]);
    }

    int coid = name_open(STABILIZER_IPC_NAME, 0);
    if (coid == -1) {
        fprintf(stderr, "stabilizer: cannot reach the Stabilizer service (%s). Is stabilizer-demo running?\n",
                strerror(errno));
        return 1;
    }
    memset(reply, 0, sizeof reply);
    long status = MsgSend(coid, &msg, sizeof msg, reply, sizeof reply - 1);
    name_close(coid);
    if (status == -1) {
        fprintf(stderr, "stabilizer: %s\n", strerror(errno));
        return 1;
    }
    fputs(reply, stdout);
    return (int)status;
}
