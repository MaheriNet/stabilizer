/* Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT */
/* Minimal stand-in for QNX <screen/screen.h> so the demo logic can be tested on the host. */
#include "../stub_call.h"
#ifndef STUB_SCREEN_H
#define STUB_SCREEN_H
typedef void *screen_context_t, *screen_window_t, *screen_buffer_t, *screen_event_t;
enum {
    SCREEN_APPLICATION_CONTEXT, SCREEN_PROPERTY_SIZE, SCREEN_PROPERTY_USAGE, SCREEN_PROPERTY_FORMAT,
    SCREEN_PROPERTY_SENSITIVITY, SCREEN_PROPERTY_POSITION, SCREEN_PROPERTY_BUFFER_SIZE,
    SCREEN_PROPERTY_RENDER_BUFFERS, SCREEN_PROPERTY_POINTER, SCREEN_PROPERTY_STRIDE,
    SCREEN_PROPERTY_TYPE, SCREEN_PROPERTY_WINDOW, SCREEN_PROPERTY_SOURCE_POSITION, SCREEN_PROPERTY_BUTTONS,
    SCREEN_EVENT_NONE, SCREEN_EVENT_POINTER, SCREEN_LEFT_MOUSE_BUTTON = 1,
    SCREEN_USAGE_WRITE = 1, SCREEN_USAGE_NATIVE = 2, SCREEN_FORMAT_RGBX8888, SCREEN_SENSITIVITY_NEVER,
    SCREEN_SENSITIVITY_MASK_NO_FOCUS = 8, SCREEN_PROPERTY_VISIBLE, SCREEN_PROPERTY_ZORDER
};
#define screen_create_context(...) stub_call(-1, __VA_ARGS__)
#define screen_create_event(...) stub_call(-1, __VA_ARGS__)
#define screen_destroy_event(...) stub_call(-1, __VA_ARGS__)
#define screen_get_event(...) stub_call(-1, __VA_ARGS__)
#define screen_get_event_property_iv(...) stub_call(-1, __VA_ARGS__)
#define screen_get_event_property_pv(...) stub_call(-1, __VA_ARGS__)
#define screen_create_window(...) stub_call(-1, __VA_ARGS__)
#define screen_get_window_property_iv(...) stub_call(-1, __VA_ARGS__)
#define screen_set_window_property_iv(...) stub_call(-1, __VA_ARGS__)
#define screen_create_window_buffers(...) stub_call(-1, __VA_ARGS__)
#define screen_get_window_property_pv(...) stub_call(-1, __VA_ARGS__)
#define screen_get_buffer_property_pv(...) stub_call(-1, __VA_ARGS__)
#define screen_get_buffer_property_iv(...) stub_call(-1, __VA_ARGS__)
#define screen_post_window(...) stub_call(-1, __VA_ARGS__)
#define screen_destroy_window(...) stub_call(-1, __VA_ARGS__)
#define screen_destroy_context(...) stub_call(-1, __VA_ARGS__)
#endif
