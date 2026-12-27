/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * input.h - Input device management
 */

#ifndef WM_INPUT_H
#define WM_INPUT_H

#include <stdbool.h>

#include <wlr/types/wlr_switch.h>

#include "config.h"

struct wlr_input_device;
struct wm_server;

/* Register input handlers (new_input, seat request_cursor, etc.) */
/* The seat's capabilities from the devices there are (touch: one has
 * just come) */
void wm_input_update_capabilities(struct wm_server *server, bool touch);

void wm_input_init(struct wm_server *server);

/* Remove input listeners */
void wm_input_finish(struct wm_server *server);

/* Re-apply session.input.* settings to every pointer (reconfigure) */
void wm_input_apply_config(struct wm_server *server);

/* Whether horizontal scrolling from this device is used
 * (session.input.*.horizontalScroll) */
bool wm_input_horizontal_scroll(struct wm_server *server,
	struct wlr_input_device *device);

/* The fingers of a tap that makes this button, if such taps of the device
 * are left out (session.input.*.tapFingers); 0 if not */
int wm_input_tap_dropped(struct wm_server *server,
	struct wlr_input_device *device, uint32_t button);

/* Which session.switch.* command a switch flip runs */
enum wm_switch_event wm_switch_event_for(enum wlr_switch_type type,
	enum wlr_switch_state state);

#endif /* WM_INPUT_H */
