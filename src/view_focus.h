/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * view_focus.h - Internal focus management helpers
 */

#ifndef WM_VIEW_FOCUS_H
#define WM_VIEW_FOCUS_H

#include "view.h"

struct wlr_scene_tree;

/* De-iconify (restore) a minimized view: re-enable, focus, raise. */
void deiconify_view(struct wm_view *view);

/* Put a view in the scene tree it belongs in by its state: fullscreen,
 * sticky, its layer and its workspace. On top there, if it was elsewhere. */
void wm_view_rehome(struct wm_view *view);

/* The current workspace changed: the sticky views go to its trees, where the
 * stacking order has them */
void wm_view_rehome_sticky(struct wm_server *server);

/* Look up the scene tree for a given layer. */
struct wlr_scene_tree *get_layer_tree(struct wm_server *server,
	enum wm_view_layer layer);

#endif /* WM_VIEW_FOCUS_H */
