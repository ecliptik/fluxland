/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * session_lock.c - ext-session-lock-v1 protocol support
 *
 * Implements the ext-session-lock-v1 protocol for screen lockers.
 * When a lock is active:
 *  - A dedicated scene tree above everything else holds an opaque
 *    blanking rect and the lock surfaces
 *  - `locked` is only sent once every enabled output has rendered a
 *    blanked frame
 *  - Keyboard and pointer input go exclusively to lock surfaces
 *  - All normal window interaction is blocked
 *  - Only VT switch keybindings are allowed
 *  - If the lock client dies, the outputs stay blanked and the session
 *    stays locked until a new lock client unlocks it
 */

#define _POSIX_C_SOURCE 200809L
#include <stdlib.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_session_lock_v1.h>
#include <wlr/util/log.h>

#include "eis.h"
#include "layer_shell.h"
#include "session_lock.h"
#include "output.h"
#include "protocols.h"
#include "server.h"
#include "text_input.h"
#include "view.h"

static const float blank_color[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

/* Size the blanking rect to cover the whole output layout. */
static void
update_blank(struct wm_session_lock *lock)
{
	if (!lock->blank)
		return;
	struct wlr_box box;
	wlr_output_layout_get_box(lock->server->output_layout, NULL, &box);
	wlr_scene_node_set_position(&lock->blank->node, box.x, box.y);
	wlr_scene_rect_set_size(lock->blank, box.width, box.height);
}

/* Send `locked` once every enabled output has shown a blanked frame. */
static void
maybe_send_locked(struct wm_session_lock *lock)
{
	if (!lock->active_lock || lock->sent_locked)
		return;
	struct wm_output *output;
	wl_list_for_each(output, &lock->server->outputs, link) {
		if (output->wlr_output->enabled && !output->lock_blanked)
			return;
	}
	wlr_session_lock_v1_send_locked(lock->active_lock);
	lock->sent_locked = true;
	wlr_log(WLR_INFO, "%s", "session locked (all outputs blanked)");
}

/*
 * Focus the first mapped lock surface for keyboard input.
 */
static void
focus_lock_surface(struct wm_session_lock *lock)
{
	struct wm_lock_surface *ls;
	wl_list_for_each(ls, &lock->lock_surfaces, link) {
		if (ls->lock_surface->surface->mapped) {
			struct wlr_keyboard *kb =
				wlr_seat_get_keyboard(lock->server->seat);
			if (kb) {
				wlr_seat_keyboard_notify_enter(
					lock->server->seat,
					ls->lock_surface->surface,
					kb->keycodes, kb->num_keycodes,
					&kb->modifiers);
			} else {
				wlr_seat_keyboard_notify_enter(
					lock->server->seat,
					ls->lock_surface->surface,
					NULL, 0, NULL);
			}
			return;
		}
	}
}

/*
 * Configure a lock surface to fill its output.
 */
static void
configure_lock_surface(struct wm_lock_surface *ls)
{
	struct wlr_output *output = ls->lock_surface->output;
	if (!output)
		return;

	int width, height;
	wlr_output_effective_resolution(output, &width, &height);
	wlr_session_lock_surface_v1_configure(
		ls->lock_surface, (uint32_t)width, (uint32_t)height);
}

/* Position the lock surface at the output's layout position */
static void
place_lock_surface(struct wm_session_lock *lock, struct wm_lock_surface *ls)
{
	struct wlr_output *output = ls->lock_surface->output;
	if (!output)
		return;
	struct wlr_box box;
	wlr_output_layout_get_box(lock->server->output_layout, output, &box);
	wlr_scene_node_set_position(&ls->scene_tree->node, box.x, box.y);
}

static void
handle_lock_surface_map(struct wl_listener *listener, void *data)
{
	struct wm_lock_surface *ls =
		wl_container_of(listener, ls, map);
	struct wm_server *server = ls->lock_surface->data;

	wlr_log(WLR_INFO, "lock surface mapped on output %s",
		ls->lock_surface->output ?
		ls->lock_surface->output->name : "(unknown)");

	focus_lock_surface(&server->session_lock);
}

static void
handle_lock_surface_destroy(struct wl_listener *listener, void *data)
{
	struct wm_lock_surface *ls =
		wl_container_of(listener, ls, destroy);

	wlr_log(WLR_INFO, "%s", "lock surface destroyed");

	wl_list_remove(&ls->map.link);
	wl_list_remove(&ls->destroy.link);
	wl_list_remove(&ls->surface_commit.link);
	wl_list_remove(&ls->output_mode.link);
	wl_list_remove(&ls->link);

	/* The scene tree is destroyed automatically by wlroots */
	free(ls);
}

static void
handle_lock_surface_commit(struct wl_listener *listener, void *data)
{
	struct wm_lock_surface *ls =
		wl_container_of(listener, ls, surface_commit);

	/* Reconfigure on initial commit */
	if (ls->lock_surface->surface->mapped)
		return;
}

static void
handle_lock_surface_output_mode(struct wl_listener *listener, void *data)
{
	struct wm_lock_surface *ls =
		wl_container_of(listener, ls, output_mode);
	struct wlr_output_event_commit *event = data;

	/* Every frame is a commit: only when the resolution changed */
	if (event->state->committed & (WLR_OUTPUT_STATE_MODE |
	    WLR_OUTPUT_STATE_SCALE | WLR_OUTPUT_STATE_TRANSFORM))
		configure_lock_surface(ls);
}

/*
 * Handle a new lock surface being created (one per output).
 */
static void
handle_new_lock_surface(struct wl_listener *listener, void *data)
{
	struct wm_session_lock *lock =
		wl_container_of(listener, lock, lock_new_surface);
	struct wlr_session_lock_surface_v1 *lock_surface = data;

	struct wm_lock_surface *ls = calloc(1, sizeof(*ls));
	if (!ls) {
		wlr_log(WLR_ERROR, "%s", "failed to allocate lock surface");
		return;
	}

	ls->lock_surface = lock_surface;

	/* Store server reference for use in callbacks */
	lock_surface->data = lock->server;

	/* Lock surfaces sit in the lock tree, above the blanking rect */
	ls->scene_tree = wlr_scene_subsurface_tree_create(
		lock->tree, lock_surface->surface);
	if (!ls->scene_tree) {
		wlr_log(WLR_ERROR, "%s", "failed to create lock surface scene tree");
		free(ls);
		return;
	}

	struct wlr_output *output = lock_surface->output;
	place_lock_surface(lock, ls);

	/* Set up listeners */
	ls->map.notify = handle_lock_surface_map;
	wl_signal_add(&lock_surface->surface->events.map, &ls->map);

	ls->destroy.notify = handle_lock_surface_destroy;
	wl_signal_add(&lock_surface->events.destroy, &ls->destroy);

	ls->surface_commit.notify = handle_lock_surface_commit;
	wl_signal_add(&lock_surface->surface->events.commit,
		&ls->surface_commit);

	ls->output_mode.notify = handle_lock_surface_output_mode;
	if (output) {
		wl_signal_add(&output->events.commit, &ls->output_mode);
	} else {
		wl_list_init(&ls->output_mode.link);
	}

	wl_list_insert(&lock->lock_surfaces, &ls->link);

	/* Send initial configure with the output's dimensions */
	configure_lock_surface(ls);

	wlr_log(WLR_INFO, "new lock surface on output %s",
		output ? output->name : "(unknown)");
}

/*
 * Handle the lock client requesting unlock.
 */
static void
handle_lock_unlock(struct wl_listener *listener, void *data)
{
	struct wm_session_lock *lock =
		wl_container_of(listener, lock, lock_unlock);

	wlr_log(WLR_INFO, "%s", "session unlocked");

	lock->locked = false;
	lock->active_lock = NULL;
	lock->sent_locked = false;
	wlr_scene_node_set_enabled(&lock->tree->node, false);
	wm_eis_session_lock_changed(lock->server);

	/* Remove per-lock listeners */
	wl_list_remove(&lock->lock_new_surface.link);
	wl_list_remove(&lock->lock_unlock.link);
	wl_list_remove(&lock->lock_destroy.link);
	wl_list_init(&lock->lock_new_surface.link);
	wl_list_init(&lock->lock_unlock.link);
	wl_list_init(&lock->lock_destroy.link);

	/* Restore keyboard focus to the focused view, which may be another
	 * than when it was locked -- or to a layer surface that wants it */
	struct wm_server *server = lock->server;
	struct wlr_surface *surface = server->focused_view ?
		wm_view_surface(server->focused_view) : NULL;
	/* (an internal window, a dialog, has no surface and types by itself) */
	if (surface) {
		struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
		if (kb) {
			wlr_seat_keyboard_notify_enter(server->seat, surface,
				kb->keycodes, kb->num_keycodes,
				&kb->modifiers);
		}
	} else {
		wlr_seat_keyboard_clear_focus(server->seat);
	}
	wm_text_input_focus_change(server, surface);
	wm_protocols_update_pointer_constraint(server, surface);
	wm_protocols_update_kb_shortcuts_inhibitor(server, surface);
	wm_layer_shell_focus_if_requested(server);

	/* Clear pointer focus so it gets re-evaluated on next motion */
	wlr_seat_pointer_clear_focus(lock->server->seat);
}

/*
 * Handle the lock being destroyed (client disconnected).
 */
static void
handle_lock_destroy(struct wl_listener *listener, void *data)
{
	struct wm_session_lock *lock =
		wl_container_of(listener, lock, lock_destroy);

	/*
	 * If the lock client crashes while we're locked, we stay locked
	 * and the blanking rect stays up (security measure). The user can
	 * start a new lock client (e.g. from a VT) to unlock.
	 */
	if (lock->locked) {
		wlr_log(WLR_ERROR, "%s",
			"lock client destroyed while session is locked! "
			"Session remains locked for security.");
	}

	lock->active_lock = NULL;
	lock->sent_locked = false;

	wl_list_remove(&lock->lock_new_surface.link);
	wl_list_remove(&lock->lock_unlock.link);
	wl_list_remove(&lock->lock_destroy.link);
	wl_list_init(&lock->lock_new_surface.link);
	wl_list_init(&lock->lock_unlock.link);
	wl_list_init(&lock->lock_destroy.link);
}

/*
 * Handle a new lock request from a client.
 */
static void
handle_new_lock(struct wl_listener *listener, void *data)
{
	struct wm_session_lock *lock =
		wl_container_of(listener, lock, new_lock);
	struct wlr_session_lock_v1 *wlr_lock = data;

	if (lock->active_lock) {
		wlr_log(WLR_INFO, "%s",
			"rejecting new lock: session already locked");
		wlr_session_lock_v1_destroy(wlr_lock);
		return;
	}

	wlr_log(WLR_INFO, "%s", "new session lock requested");

	/* Already blanked from an abandoned lock: nothing new to render */
	bool was_blanked = lock->locked;

	lock->active_lock = wlr_lock;
	lock->locked = true;
	lock->sent_locked = false;
	wm_eis_session_lock_changed(lock->server);

	/* Blank every output above all other content */
	update_blank(lock);
	wlr_scene_node_raise_to_top(&lock->tree->node);
	wlr_scene_node_set_enabled(&lock->tree->node, true);
	struct wm_output *output;
	wl_list_for_each(output, &lock->server->outputs, link) {
		output->lock_blanked = was_blanked;
		if (output->wlr_output->enabled)
			wlr_output_schedule_frame(output->wlr_output);
	}

	/* Set up per-lock listeners */
	lock->lock_new_surface.notify = handle_new_lock_surface;
	wl_signal_add(&wlr_lock->events.new_surface,
		&lock->lock_new_surface);

	lock->lock_unlock.notify = handle_lock_unlock;
	wl_signal_add(&wlr_lock->events.unlock, &lock->lock_unlock);

	lock->lock_destroy.notify = handle_lock_destroy;
	wl_signal_add(&wlr_lock->events.destroy, &lock->lock_destroy);

	/* Clear keyboard focus from normal views */
	wlr_seat_keyboard_clear_focus(lock->server->seat);
	wlr_seat_pointer_clear_focus(lock->server->seat);
	wm_text_input_focus_change(lock->server, NULL);
	wm_protocols_update_pointer_constraint(lock->server, NULL);
	wm_protocols_update_kb_shortcuts_inhibitor(lock->server, NULL);

	/* Sent now if nothing needs re-rendering (or no outputs) */
	maybe_send_locked(lock);
}

/*
 * Handle the session lock manager being destroyed.
 */
static void
handle_layout_change(struct wl_listener *listener, void *data)
{
	struct wm_session_lock *lock =
		wl_container_of(listener, lock, layout_change);
	/* The lock surfaces go with their outputs */
	struct wm_lock_surface *ls;
	wl_list_for_each(ls, &lock->lock_surfaces, link)
		place_lock_surface(lock, ls);
	wm_session_lock_output_changed(lock->server);
}

static void
handle_manager_destroy(struct wl_listener *listener, void *data)
{
	struct wm_session_lock *lock =
		wl_container_of(listener, lock, manager_destroy);

	wl_list_remove(&lock->new_lock.link);
	wl_list_remove(&lock->manager_destroy.link);
	wl_list_init(&lock->new_lock.link);
	wl_list_init(&lock->manager_destroy.link);

	lock->manager = NULL;
}

void
wm_session_lock_init(struct wm_server *server)
{
	struct wm_session_lock *lock = &server->session_lock;
	lock->server = server;
	lock->locked = false;
	lock->active_lock = NULL;

	wl_list_init(&lock->lock_surfaces);
	wl_list_init(&lock->lock_new_surface.link);
	wl_list_init(&lock->lock_unlock.link);
	wl_list_init(&lock->lock_destroy.link);

	lock->layout_change.notify = handle_layout_change;
	wl_signal_add(&server->output_layout->events.change,
		&lock->layout_change);

	/* Hidden until a lock is requested; raised to the top on lock */
	lock->tree = wlr_scene_tree_create(&server->scene->tree);
	if (lock->tree) {
		lock->blank = wlr_scene_rect_create(lock->tree, 0, 0,
			blank_color);
		wlr_scene_node_set_enabled(&lock->tree->node, false);
	}

	lock->manager = wlr_session_lock_manager_v1_create(
		server->wl_display);
	if (!lock->manager) {
		wlr_log(WLR_ERROR, "%s", "failed to create session lock manager");
		return;
	}

	lock->new_lock.notify = handle_new_lock;
	wl_signal_add(&lock->manager->events.new_lock, &lock->new_lock);

	lock->manager_destroy.notify = handle_manager_destroy;
	wl_signal_add(&lock->manager->events.destroy,
		&lock->manager_destroy);

	wlr_log(WLR_INFO, "%s", "session lock protocol initialized");
}

void
wm_session_lock_finish(struct wm_server *server)
{
	struct wm_session_lock *lock = &server->session_lock;

	wl_list_remove(&lock->new_lock.link);
	wl_list_remove(&lock->manager_destroy.link);
	wl_list_remove(&lock->lock_new_surface.link);
	wl_list_remove(&lock->lock_unlock.link);
	wl_list_remove(&lock->lock_destroy.link);
	wl_list_remove(&lock->layout_change.link);
}

bool
wm_session_is_locked(struct wm_server *server)
{
	return server->session_lock.locked;
}

void
wm_session_lock_output_frame(struct wm_server *server,
	struct wm_output *output)
{
	struct wm_session_lock *lock = &server->session_lock;
	if (!lock->locked || !lock->active_lock || lock->sent_locked)
		return;
	output->lock_blanked = true;
	maybe_send_locked(lock);
}

void
wm_session_lock_output_changed(struct wm_server *server)
{
	struct wm_session_lock *lock = &server->session_lock;
	if (!lock->locked)
		return;
	update_blank(lock);
	/* A removed or disabled output may have been the last holdout */
	maybe_send_locked(lock);
}

struct wlr_surface *
wm_session_lock_surface_at(struct wm_server *server, double lx, double ly,
	double *sx, double *sy)
{
	struct wm_session_lock *lock = &server->session_lock;
	if (!lock->locked || !lock->tree)
		return NULL;
	struct wlr_scene_node *node =
		wlr_scene_node_at(&lock->tree->node, lx, ly, sx, sy);
	if (!node || node->type != WLR_SCENE_NODE_BUFFER)
		return NULL;
	struct wlr_scene_surface *scene_surface =
		wlr_scene_surface_try_from_buffer(
			wlr_scene_buffer_from_node(node));
	return scene_surface ? scene_surface->surface : NULL;
}
