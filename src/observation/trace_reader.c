/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "stabilizer.h"

#ifdef __QNX__
#include <sys/neutrino.h>
#include <sys/trace.h>
#endif

/* Insert a user string event into the QNX kernel trace stream (visible with tracelogger). */
static int trace(const char *msg)
{
#ifdef __QNX__
    return TraceEvent(_NTO_TRACE_INSERTUSRSTREVENT, 1, msg);
#else
    (void)msg;
    return 0;
#endif
}

static void heartbeat(void)
{
    static unsigned n;
    char msg[64];
    snprintf(msg, sizeof msg, "stabilizer: observation heartbeat %u", n++);
    trace(msg);
}

int main(int argc, char **argv)
{
#ifdef __QNX__
    if (trace("stabilizer: observation online") == -1)
        fprintf(stderr, "TraceEvent failed: %s\n", strerror(errno));
    else
        printf("QNX TraceEvent monitoring initialized\n");
#else
    printf("TraceEvent unavailable on host build; skipping kernel trace\n");
#endif
    return stabilizer_layer_main(argc, argv, 1, "Observation", heartbeat);
}
