/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * input_config.h - Apply session.input.* settings to libinput devices
 */

#ifndef WM_INPUT_CONFIG_H
#define WM_INPUT_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct libinput_device;
struct wm_input_rule;

/*
 * The name used in session.input.device.<Name>.*: the device name with
 * every non-alphanumeric character replaced by '_'.
 */
void wm_input_device_key(const char *name, char *out, size_t len);

/*
 * tapFingers: numbers of fingers from 1 to 3, with spaces or commas
 * between them, as bits (1 is bit 0). -1 if it isn't that.
 */
static inline int
wm_tap_fingers_parse(const char *val)
{
	int fingers = 0;
	bool in_number = false;
	for (; *val; val++) {
		if (*val == ' ' || *val == '\t' || *val == ',') {
			in_number = false;
			continue;
		}
		if (*val < '1' || *val > '3' || in_number)
			return -1;
		fingers |= 1 << (*val - '1');
		in_number = true;
	}
	return fingers ? fingers : -1;
}

/* Touchpads are devices that support tapping */
bool wm_input_device_is_touchpad(struct libinput_device *d);

/* Apply every rule that matches this device, general to specific */
void wm_input_config_apply(struct libinput_device *d, const char *name,
	const struct wm_input_rule *rules, int count);

/*
 * Whether this device's horizontal scrolling is used (horizontalScroll).
 * libinput can't turn it off, so fluxland drops the events instead.
 */
bool wm_input_config_horizontal_scroll(struct libinput_device *d,
	const char *name, const struct wm_input_rule *rules, int count);

/*
 * How many fingers a tap that makes this button is of, when tapFingers
 * leaves such taps out for this device; 0 if they are to click. libinput
 * has tapping on or off for all of them, so fluxland drops their events.
 */
int wm_input_config_tap_dropped(struct libinput_device *d, const char *name,
	const struct wm_input_rule *rules, int count, uint32_t button);

/*
 * Whether a press and a release that came together are a tap with this many
 * fingers. The times are in ms, now being when the release was handled.
 *
 * libinput doesn't tell the clicks it makes of taps from those of the
 * button, but it reports a tap once the last finger is up: the press late,
 * and the release right after it. (With tapDrag the release would wait.)
 * A click of the button comes in two parts, unless fluxland was too busy to
 * look in between: then the release is late too.
 */
bool wm_input_is_tap(int fingers, uint32_t press, uint32_t release,
	uint32_t now);

#endif /* WM_INPUT_CONFIG_H */
