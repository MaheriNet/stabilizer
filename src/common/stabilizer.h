/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
#ifndef STABILIZER_H
#define STABILIZER_H

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define STABILIZER_VERSION "0.1.0"

#ifdef __QNX__
#define STABILIZER_PLATFORM "QNX Neutrino"
#else
#define STABILIZER_PLATFORM "host (non-QNX)"
#endif

static inline void stabilizer_banner(int layer, const char *name)
{
    printf("Stabilizer v%s: Layer %d - %s [%s]\n",
           STABILIZER_VERSION, layer, name, STABILIZER_PLATFORM);
}

static volatile sig_atomic_t stabilizer_running = 1;
static inline void stabilizer_stop(int sig) { (void)sig; stabilizer_running = 0; }

/*
 * Layer process main loop. Without -r the layer starts, identifies itself and exits.
 * With -r it stays resident (loaded as a QNX process) and calls tick() once per second
 * until SIGTERM/SIGINT. Layer logic beyond tick() is not implemented yet.
 */
static inline int stabilizer_layer_main(int argc, char **argv, int layer, const char *name, void (*tick)(void))
{
    int resident = argc > 1 && strcmp(argv[1], "-r") == 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    stabilizer_banner(layer, name);
    if (!resident) return 0;
    signal(SIGTERM, stabilizer_stop);
    signal(SIGINT, stabilizer_stop);
    printf("resident (pid %d)\n", (int)getpid());
    while (stabilizer_running) {
        if (tick) tick();
        sleep(1);
    }
    return 0;
}

#endif
