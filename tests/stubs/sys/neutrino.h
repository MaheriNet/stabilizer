/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/* Host stand-in for QNX <sys/neutrino.h> (tests only). */
#include "../stub_call.h"
#include <stdint.h>
struct _pulse { uint16_t type, subtype; int8_t code; uint8_t zero[3]; int value; int32_t scoid; };
#define _PULSE_CODE_DISCONNECT (-33)
#define MsgReceive(...) stub_call(-1, __VA_ARGS__)
#define MsgSend(...) stub_call(-1, __VA_ARGS__)
#define MsgReply(...) stub_call(0, __VA_ARGS__)
#define MsgError(...) stub_call(0, __VA_ARGS__)
#define ConnectDetach(...) stub_call(0, __VA_ARGS__)
#ifndef EOK
#define EOK 0
#endif
