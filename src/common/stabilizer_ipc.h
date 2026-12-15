/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/*
 * Stabilizer control protocol (QNX native message passing).
 *
 * The demo registers the name STABILIZER_IPC_NAME with name_attach(); clients find it
 * with name_open() and send one text command per MsgSend(). The reply is plain text.
 */
#ifndef STABILIZER_IPC_H
#define STABILIZER_IPC_H

#include <stdint.h>

#define STABILIZER_IPC_NAME   "stabilizer"
#define STABILIZER_TERM_IPC_NAME "stabilizer-term"   /* the command line: "type <lines>", "zoom X Y W H|off" */
#define STABILIZER_MSG_CMD    0x2000      /* above _IO_MAX so it never clashes with resmgr messages */
#define STABILIZER_CMD_MAX    1100      /* fits a RUN player script */
#define STABILIZER_REPLY_MAX  2048

typedef struct {
    uint16_t type;                        /* STABILIZER_MSG_CMD */
    uint16_t subtype;                     /* reserved, 0 */
    char     cmd[STABILIZER_CMD_MAX];     /* NUL-terminated, e.g. "start train" */
} stabilizer_msg_t;

#endif
