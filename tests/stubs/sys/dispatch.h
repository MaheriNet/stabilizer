/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/* Host stand-in for QNX <sys/dispatch.h> (tests only). */
#include "../stub_call.h"
typedef struct { int chid; } name_attach_t;
#define name_attach(...) ((name_attach_t *)(stub_call(0, __VA_ARGS__) ? (void *)0 : (void *)0))
#define name_detach(...) stub_call(0, __VA_ARGS__)
#define name_open(...) stub_call(-1, __VA_ARGS__)
#define name_close(...) stub_call(0, __VA_ARGS__)
