/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/* Host test stubs: every stubbed QNX call evaluates its arguments and returns a fixed value. */
#ifndef STUB_CALL_H
#define STUB_CALL_H
static inline int stub_call(int ret, ...) { return ret; }
#endif
