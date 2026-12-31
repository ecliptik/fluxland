/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * gamma_control.c - Gamma control protocol for color temperature tools
 *
 * Enables tools like gammastep, wlsunset, and redshift-wayland to
 * adjust display color temperature via wlr-gamma-control-unstable-v1.
 *
 * wlroots does it all: the scene keeps the ramps and commits them with an
 * output's next frame. Committed on their own they would fail whenever a
 * page-flip is pending, and the client would lose its control.
 */

#include <wlr/types/wlr_gamma_control_v1.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/util/log.h>

#include "gamma_control.h"
#include "server.h"

void
wm_gamma_control_init(struct wm_server *server)
{
	struct wlr_gamma_control_manager_v1 *manager =
		wlr_gamma_control_manager_v1_create(server->wl_display);
	if (!manager) {
		wlr_log(WLR_ERROR, "%s", "failed to create gamma control manager");
		return;
	}
	wlr_scene_set_gamma_control_manager_v1(server->scene, manager);

	wlr_log(WLR_INFO, "%s", "gamma control protocol enabled");
}
