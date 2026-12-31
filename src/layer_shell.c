/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * layer_shell.c - wlr-layer-shell-unstable-v1 protocol support
 *
 * Implements the layer shell protocol for external panels, wallpaper
 * setters, screen lockers, and notification daemons. Layer surfaces
 * are arranged into four layers (background, bottom, top, overlay)
 * with support for exclusive zones that reserve screen edge space.
 */

#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

#include "layer_shell.h"
#include "output.h"
#include "view.h"
#include "pseudo_transparency.h"
#include "server.h"

/*
 * Get the scene tree for a given layer shell layer.
 */
static struct wlr_scene_tree *
get_layer_tree(struct wm_server *server,
	enum zwlr_layer_shell_v1_layer layer)
{
	switch (layer) {
	case ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND:
		return server->layer_background;
	case ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM:
		return server->layer_bottom;
	case ZWLR_LAYER_SHELL_V1_LAYER_TOP:
		return server->layer_top;
	case ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY:
		return server->layer_overlay;
	default:
		return server->layer_top;
	}
}

/*
 * Find the wm_output that corresponds to a wlr_output.
 */
static struct wm_output *
output_from_wlr(struct wm_server *server, struct wlr_output *wlr_output)
{
	struct wm_output *output;
	wl_list_for_each(output, &server->outputs, link) {
		if (output->wlr_output == wlr_output)
			return output;
	}
	return NULL;
}

/*
 * Position the layer surfaces on an output (full_area, in layout
 * coordinates) and take their exclusive zones out of usable_area.
 * Surfaces with an exclusive zone go first so the others fit around
 * them. Called by wm_output_arrange().
 */
void
wm_layer_shell_configure(struct wm_output *output,
	const struct wlr_box *full, struct wlr_box *usable)
{
	struct wlr_box full_area = *full;
	struct wlr_box usable_area = *usable;

	struct wm_server *server = output->server;
	static const enum zwlr_layer_shell_v1_layer order[] = {
		ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
		ZWLR_LAYER_SHELL_V1_LAYER_TOP,
		ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM,
		ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND,
	};

	/*
	 * Walk our own list, not the layer scene trees: those also hold
	 * fullscreen windows and popup trees.
	 */
	for (int exclusive = 1; exclusive >= 0; exclusive--) {
		for (size_t i = 0; i < sizeof(order) / sizeof(order[0]); i++) {
			struct wm_layer_surface *ls;
			wl_list_for_each(ls, &server->layer_surfaces, link) {
				struct wlr_layer_surface_v1 *lsurface =
					ls->layer_surface;
				if (lsurface->output != output->wlr_output ||
				    lsurface->current.layer != order[i] ||
				    !lsurface->initialized)
					continue;
				if ((lsurface->current.exclusive_zone > 0) !=
				    (bool)exclusive)
					continue;
				wlr_scene_layer_surface_v1_configure(
					ls->scene, &full_area, &usable_area);
			}
		}
	}

	*usable = usable_area;

	/* Popups are placed relative to their layer surface */
	struct wm_layer_surface *ls;
	wl_list_for_each(ls, &server->layer_surfaces, link) {
		if (ls->layer_surface->output != output->wlr_output)
			continue;
		wlr_scene_node_set_position(&ls->popup_tree->node,
			ls->scene->tree->node.x, ls->scene->tree->node.y);
	}
}

void
wm_layer_shell_output_destroyed(struct wm_server *server,
	struct wlr_output *wlr_output)
{
	struct wm_layer_surface *ls, *tmp;
	wl_list_for_each_safe(ls, tmp, &server->layer_surfaces, link) {
		if (ls->layer_surface->output != wlr_output)
			continue;
		/* The client gets "closed" and may ask for a new surface */
		ls->layer_surface->output = NULL;
		wlr_layer_surface_v1_destroy(ls->layer_surface);
	}
}

/*
 * The layer surface whose scene tree this is, or NULL: a layer's tree also
 * holds fullscreen windows (whose data is their wm_view), popups, icons.
 */
static struct wlr_layer_surface_v1 *
layer_surface_from_node(struct wm_server *server, struct wlr_scene_node *node)
{
	struct wm_layer_surface *ls;
	wl_list_for_each(ls, &server->layer_surfaces, link) {
		if (ls->scene && &ls->scene->tree->node == node)
			return ls->layer_surface;
	}
	return NULL;
}

/*
 * Focus the topmost layer surface that wants keyboard interactivity.
 * Overlay and top layers are checked first (lock screens, panels).
 */
bool
wm_layer_shell_focus_if_requested(struct wm_server *server)
{
	/* The lock surface has the keyboard; asked again when unlocked */
	if (wm_session_is_locked(server))
		return false;

	struct wlr_scene_tree *layers[] = {
		server->layer_overlay,
		server->layer_top,
	};

	for (int i = 0; i < 2; i++) {
		struct wlr_scene_node *node;
		wl_list_for_each_reverse(node, &layers[i]->children, link) {
			struct wlr_layer_surface_v1 *lsurface =
				layer_surface_from_node(server, node);
			if (!lsurface || !lsurface->surface->mapped)
				continue;

			enum zwlr_layer_surface_v1_keyboard_interactivity ki =
				lsurface->current.keyboard_interactive;
			if (ki == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE)
				continue;

			/* Exclusive takes focus unconditionally */
			if (ki == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE) {
				wlr_seat_keyboard_notify_enter(
					server->seat, lsurface->surface,
					NULL, 0, NULL);
				return true;
			}

			/* On-demand: only focus if no toplevel is focused */
			if (ki == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND) {
				if (!server->focused_view) {
					wlr_seat_keyboard_notify_enter(
						server->seat,
						lsurface->surface,
						NULL, 0, NULL);
					return true;
				}
			}
		}
	}

	return false;
}

struct wlr_surface *
wm_layer_shell_exclusive_surface(struct wm_server *server)
{
	struct wlr_scene_tree *layers[] = {
		server->layer_overlay,
		server->layer_top,
	};
	for (int i = 0; i < 2; i++) {
		struct wlr_scene_node *node;
		wl_list_for_each_reverse(node, &layers[i]->children, link) {
			struct wlr_layer_surface_v1 *ls =
				layer_surface_from_node(server, node);
			if (ls && ls->surface->mapped &&
			    ls->current.keyboard_interactive ==
			    ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE)
				return ls->surface;
		}
	}
	return NULL;
}

/* The keyboard back to the focused window (or nobody) */
static void
restore_window_focus(struct wm_server *server)
{
	if (wm_session_is_locked(server))
		return;
	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(server->seat);
	struct wlr_surface *surface = server->focused_view ?
		wm_view_surface(server->focused_view) : NULL;
	if (surface && keyboard)
		wlr_seat_keyboard_notify_enter(server->seat, surface,
			keyboard->keycodes, keyboard->num_keycodes,
			&keyboard->modifiers);
	else if (surface)
		wlr_seat_keyboard_notify_enter(server->seat, surface, NULL, 0,
			NULL);
	else
		wlr_seat_keyboard_clear_focus(server->seat);
}

void
wm_layer_shell_focus_on_click(struct wm_server *server,
	struct wlr_surface *surface)
{
	if (!surface || wm_session_is_locked(server))
		return;
	struct wlr_layer_surface_v1 *ls =
		wlr_layer_surface_v1_try_from_wlr_surface(
			wlr_surface_get_root_surface(surface));
	if (!ls || ls->current.keyboard_interactive ==
	    ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE)
		return;
	/* An exclusive one elsewhere keeps it */
	struct wlr_surface *exclusive =
		wm_layer_shell_exclusive_surface(server);
	if (exclusive && exclusive != ls->surface)
		return;
	wlr_seat_keyboard_notify_enter(server->seat, ls->surface, NULL, 0,
		NULL);
}

static void
handle_layer_surface_commit(struct wl_listener *listener, void *data)
{
	struct wm_layer_surface *ls =
		wl_container_of(listener, ls, commit);
	struct wlr_layer_surface_v1 *layer_surface = ls->layer_surface;

	if (!layer_surface->initialized)
		return;

	/*
	 * On initial commit, the layer surface is not yet configured:
	 * arranging its output configures it as it will be laid out
	 * (anchors, margins, the others' exclusive zones).
	 */
	if (layer_surface->initial_commit) {
		struct wm_output *output = layer_surface->output ?
			output_from_wlr(ls->server, layer_surface->output) :
			NULL;
		if (output)
			wm_output_arrange(output);
		else
			wlr_layer_surface_v1_configure(layer_surface,
				layer_surface->current.desired_width,
				layer_surface->current.desired_height);
		return;
	}

	/* Its keyboard interactivity changed: exclusive takes the
	 * keyboard, none gives it back */
	if (layer_surface->current.committed &
	    WLR_LAYER_SURFACE_V1_STATE_KEYBOARD_INTERACTIVITY) {
		bool has = ls->server->seat->keyboard_state.focused_surface ==
			layer_surface->surface;
		enum zwlr_layer_surface_v1_keyboard_interactivity ki =
			layer_surface->current.keyboard_interactive;
		if (has && ki ==
		    ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE &&
		    !wm_layer_shell_focus_if_requested(ls->server))
			restore_window_focus(ls->server);
	}

	/* Moved to another layer: move its scene tree with it */
	if (layer_surface->current.committed &
	    WLR_LAYER_SURFACE_V1_STATE_LAYER) {
		wlr_scene_node_reparent(&ls->scene->tree->node,
			get_layer_tree(ls->server,
				layer_surface->current.layer));
	}

	/*
	 * Re-arrange layers when what decides the layout changes (size,
	 * anchor, exclusive zone, margin, layer).  Not for every commit: an
	 * arrangement configures the surface, and a client that draws again
	 * on each configure (swaybg does) would commit, be configured, and
	 * commit, without end.
	 */
	const uint32_t layout_fields =
		WLR_LAYER_SURFACE_V1_STATE_DESIRED_SIZE |
		WLR_LAYER_SURFACE_V1_STATE_ANCHOR |
		WLR_LAYER_SURFACE_V1_STATE_EXCLUSIVE_ZONE |
		WLR_LAYER_SURFACE_V1_STATE_MARGIN |
		WLR_LAYER_SURFACE_V1_STATE_LAYER |
		WLR_LAYER_SURFACE_V1_STATE_EXCLUSIVE_EDGE;
	if (layer_surface->output &&
	    (layer_surface->current.committed & layout_fields)) {
		struct wm_output *output = output_from_wlr(
			ls->server, layer_surface->output);
		if (output) {
			wm_output_arrange(output);
		}
	}

	/* Handle focus changes */
	wm_layer_shell_focus_if_requested(ls->server);

	/* A wallpaper drew something new: windows that show it do too */
	if (layer_surface->current.layer ==
	    ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND)
		wm_pseudo_update_all(ls->server);
}

static void
handle_layer_surface_map(struct wl_listener *listener, void *data)
{
	struct wm_layer_surface *ls =
		wl_container_of(listener, ls, map);

	wlr_log(WLR_INFO, "layer surface mapped: %s (layer %d)",
		ls->layer_surface->namespace,
		ls->layer_surface->current.layer);

	/* Arrange to account for new exclusive zones */
	if (ls->layer_surface->output) {
		struct wm_output *output = output_from_wlr(
			ls->server, ls->layer_surface->output);
		if (output)
			wm_output_arrange(output);
	}

	/* Check if this surface wants keyboard focus */
	wm_layer_shell_focus_if_requested(ls->server);
	wm_pseudo_update_all(ls->server);
}

static void
handle_layer_surface_unmap(struct wl_listener *listener, void *data)
{
	struct wm_layer_surface *ls =
		wl_container_of(listener, ls, unmap);

	wlr_log(WLR_INFO, "layer surface unmapped: %s",
		ls->layer_surface->namespace);

	/* Re-arrange to reclaim exclusive zone space */
	if (ls->layer_surface->output) {
		struct wm_output *output = output_from_wlr(
			ls->server, ls->layer_surface->output);
		if (output)
			wm_output_arrange(output);
	}
	wm_pseudo_update_all(ls->server);

	/* If this surface had keyboard focus, try to re-focus */
	struct wlr_surface *focused =
		ls->server->seat->keyboard_state.focused_surface;
	if (focused == ls->layer_surface->surface) {
		/* Try to focus another layer surface first, then fall back */
		if (!wm_layer_shell_focus_if_requested(ls->server))
			restore_window_focus(ls->server);
	}
}

static void
handle_layer_surface_destroy(struct wl_listener *listener, void *data)
{
	struct wm_layer_surface *ls =
		wl_container_of(listener, ls, destroy);

	wl_list_remove(&ls->map.link);
	wl_list_remove(&ls->unmap.link);
	wl_list_remove(&ls->destroy.link);
	wl_list_remove(&ls->new_popup.link);
	wl_list_remove(&ls->commit.link);
	wl_list_remove(&ls->link);
	wlr_scene_node_destroy(&ls->popup_tree->node);

	free(ls);
}


/*
 * Handle a new popup created by a layer surface (e.g., a panel menu).
 */
static void
handle_layer_new_popup(struct wl_listener *listener, void *data)
{
	struct wm_layer_surface *ls =
		wl_container_of(listener, ls, new_popup);
	struct wlr_xdg_popup *popup = data;

	/*
	 * The popup's scene tree goes under the layer surface's popup tree
	 * (which follows the surface); xdg places it relative to that.
	 * Setting base->data lets submenus nest under it.
	 */
	struct wlr_scene_tree *popup_tree =
		wlr_scene_xdg_surface_create(ls->popup_tree,
			popup->base);
	if (!popup_tree) {
		wlr_log(WLR_ERROR, "%s", "failed to create popup scene tree");
		return;
	}
	popup->base->data = popup_tree;
	wm_xdg_popup_track(ls->server, popup);

	wlr_log(WLR_DEBUG, "new layer popup for %s",
		ls->layer_surface->namespace);
}

/*
 * Handle a new layer surface being created.
 * Assigns it to an output, creates the scene node, and sets up listeners.
 */
static void
handle_new_layer_surface(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, new_layer_surface);
	struct wlr_layer_surface_v1 *layer_surface = data;

	/*
	 * If the client didn't specify an output, assign the first
	 * available one (typically the focused output).
	 */
	if (!layer_surface->output) {
		struct wm_output *output;
		wl_list_for_each(output, &server->outputs, link) {
			layer_surface->output = output->wlr_output;
			break;
		}
		if (!layer_surface->output) {
			wlr_log(WLR_ERROR,
				"no output for layer surface %s",
				layer_surface->namespace);
			wlr_layer_surface_v1_destroy(layer_surface);
			return;
		}
	}

	struct wm_layer_surface *ls = calloc(1, sizeof(*ls));
	if (!ls) {
		wlr_log(WLR_ERROR,
			"%s", "failed to allocate layer surface");
		wlr_layer_surface_v1_destroy(layer_surface);
		return;
	}

	ls->server = server;
	ls->layer_surface = layer_surface;

	/* Determine which scene tree layer to place this in */
	struct wlr_scene_tree *parent_tree =
		get_layer_tree(server, layer_surface->pending.layer);

	/* Create the scene layer surface node */
	ls->scene = wlr_scene_layer_surface_v1_create(
		parent_tree, layer_surface);
	if (!ls->scene) {
		wlr_log(WLR_ERROR,
			"%s", "failed to create scene layer surface");
		free(ls);
		wlr_layer_surface_v1_destroy(layer_surface);
		return;
	}

	/* Store back-reference for hit testing */
	ls->scene->tree->node.data = ls->scene;

	/*
	 * Popups (panel menus) open above windows, even for panels in the
	 * background and bottom layers.
	 */
	ls->popup_tree = wlr_scene_tree_create(
		layer_surface->pending.layer ==
			ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY ?
		server->layer_overlay : server->layer_top);

	/* Set up event listeners */
	ls->map.notify = handle_layer_surface_map;
	wl_signal_add(&layer_surface->surface->events.map, &ls->map);

	ls->unmap.notify = handle_layer_surface_unmap;
	wl_signal_add(&layer_surface->surface->events.unmap, &ls->unmap);

	ls->destroy.notify = handle_layer_surface_destroy;
	wl_signal_add(&layer_surface->events.destroy, &ls->destroy);

	ls->new_popup.notify = handle_layer_new_popup;
	wl_signal_add(&layer_surface->events.new_popup, &ls->new_popup);

	ls->commit.notify = handle_layer_surface_commit;
	wl_signal_add(&layer_surface->surface->events.commit, &ls->commit);

	wl_list_insert(&server->layer_surfaces, &ls->link);

	wlr_log(WLR_INFO,
		"new layer surface: %s (layer %d, output %s)",
		layer_surface->namespace,
		layer_surface->pending.layer,
		layer_surface->output->name);
}

void
wm_layer_shell_init(struct wm_server *server)
{
	wl_list_init(&server->layer_surfaces);

	/* Create the layer shell protocol global (version 4) */
	server->layer_shell = wlr_layer_shell_v1_create(
		server->wl_display, 4);
	if (!server->layer_shell) {
		wlr_log(WLR_ERROR, "%s", "failed to create layer shell");
		return;
	}

	server->new_layer_surface.notify = handle_new_layer_surface;
	wl_signal_add(&server->layer_shell->events.new_surface,
		&server->new_layer_surface);

	wlr_log(WLR_INFO, "%s", "layer shell protocol initialized");
}

void
wm_layer_shell_finish(struct wm_server *server)
{
	wl_list_remove(&server->new_layer_surface.link);
}
