/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * view_focus.c - Focus management, layer stacking, view cycling
 */

#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

#include "layer_shell.h"
#include "animation.h"
#include "client_pattern.h"
#include "tabgroup.h"
#include "tray_grant.h"
#include "atspi_bridge.h"
#include "config.h"
#include "decoration.h"
#include "foreign_toplevel.h"
#include "ipc.h"
#include "output.h"
#include "rules.h"
#include "ext_workspace.h"
#include "server.h"
#include "text_input.h"
#include "toolbar.h"
#include "util.h"
#include "cursor.h"
#include "mousebind.h"
#include "view.h"
#include "view_focus.h"
#include "xwayland.h"
#include "workspace.h"

/* --- Focus Management --- */

/* A mapped modal dialog (xdg-dialog) of this window, innermost first */
static struct wm_view *
modal_child(struct wm_view *view, int depth)
{
	if (depth > 8)
		return NULL;
	struct wm_view *v;
	wl_list_for_each(v, &view->server->views, link) {
		if (v != view && v->modal && v->mapped &&
		    wm_view_parent(v) == view) {
			struct wm_view *inner = modal_child(v, depth + 1);
			return inner ? inner : v;
		}
	}
	return NULL;
}

/*
 * The workspace whose trees a window is in. A sticky one goes from workspace
 * to workspace with the current one, to be stacked among its windows; it
 * waits outside of them (NULL) while they slide. With a workspace for each
 * output there is no one it is with: it stays outside too.
 */
static struct wm_workspace *
home_workspace(struct wm_view *view)
{
	struct wm_server *server = view->server;
	if (!view->sticky)
		return view->workspace;
	if (server->ws_transition || (server->config &&
	    server->config->workspace_mode == WM_WORKSPACE_PER_OUTPUT))
		return NULL;
	return server->current_workspace;
}

/* Raise a view's node in its tree; a fullscreen one over everything else in
 * the overlay too */
static void
raise_node(struct wm_view *view)
{
	wlr_scene_node_raise_to_top(&view->scene_tree->node);
	struct wm_workspace *ws = home_workspace(view);
	if (view->fullscreen && ws)
		wlr_scene_node_raise_to_top(&ws->fullscreen_tree->node);
}

static void
focus_view(struct wm_view *view, struct wlr_surface *surface, bool raise)
{
	if (!view) {
		return;
	}
	/* The modal dialog keeps the focus while it is open */
	struct wm_view *modal = modal_child(view, 0);
	if (modal) {
		if (raise)
			wm_view_raise(view);
		view = modal;
		surface = NULL;
	}
	/* It is fading out to be minimized: it comes back instead */
	if (view->minimized && view->animation &&
	    view->scene_tree->node.enabled) {
		wm_view_unminimize(view);
		return;
	}
	struct wm_server *server = view->server;
	struct wlr_seat *seat = server->seat;
	struct wlr_surface *prev_surface =
		seat->keyboard_state.focused_surface;

	/* Callers may pass NULL for "the view's own surface" */
	if (!surface)
		surface = wm_view_surface(view);
	/* (Two windows with no surface, an internal one, are told apart by
	 * which has the focus) */
	if (prev_surface == surface &&
	    (surface || server->focused_view == view)) {
		server->focus_user_initiated = false;
		return;
	}
	struct wm_view *was_focused = server->focused_view;

	/* It has the user's attention now */
	if (view->urgent)
		wm_view_set_urgent(view, false);

	/* Deactivate the previously focused toplevel */
	if (prev_surface || server->focused_view) {
		struct wm_view *prev_view = prev_surface ?
			wm_view_from_surface(server, prev_surface) : NULL;
		/* The keyboard is on no window (a lock surface, a layer
		 * surface): the active one is still the last focused */
		if (!prev_view)
			prev_view = server->focused_view;
		if (prev_view && prev_view != view)
			wm_view_set_activated(prev_view, false);
		/* Update decoration on previously focused view */
		if (server->focused_view && server->focused_view->decoration) {
			wm_decoration_set_focused(
				server->focused_view->decoration, false,
				server->style);
		}
		/* Apply unfocus opacity to previous view */
		if (server->focused_view) {
			wm_view_set_opacity(server->focused_view,
				server->focused_view->unfocus_alpha);
			wm_foreign_toplevel_set_activated(
				server->focused_view, false);
		}
	}

	if (raise) {
		/* Move view to front of the views list (stacking order) */
		wl_list_remove(&view->link);
		wl_list_insert(&server->views, &view->link);

		/* Raise in the scene graph */
		raise_node(view);
		wm_xwayland_view_raised(view);
	}

	/* Focus order stays frozen while NextWindow cycling is active */
	if (!server->focus_cycle.active)
		view->focus_seq = ++server->focus_seq_counter;

	/* Activate the new toplevel */
	wm_view_set_activated(view, true);

	/* Track focused view */
	server->focused_view = view;

	/* Notify foreign toplevel (taskbar) of activation */
	wm_foreign_toplevel_set_activated(view, true);

	/* Broadcast focus event via IPC */
	{
		char esc_app[256], esc_title[256], buf[1024];
		wm_json_escape(esc_app, sizeof(esc_app),
			view->app_id);
		wm_json_escape(esc_title, sizeof(esc_title),
			view->title);
		struct wlr_box geo;
		wm_view_get_geometry(view, &geo);
		snprintf(buf, sizeof(buf),
			"{\"event\":\"window_focus\","
			"\"id\":%u,"
			"\"app_id\":\"%s\","
			"\"title\":\"%s\","
			"\"x\":%d,\"y\":%d,"
			"\"width\":%d,\"height\":%d}",
			view->id,
			esc_app, esc_title,
			geo.x, geo.y, geo.width, geo.height);
		wm_ipc_broadcast_event(&server->ipc,
			WM_IPC_EVENT_WINDOW_FOCUS, buf);
		/* Also broadcast on focus_changed for screen readers */
		snprintf(buf, sizeof(buf),
			"{\"event\":\"focus_changed\","
			"\"target\":\"window\","
			"\"id\":%u,"
			"\"app_id\":\"%s\","
			"\"title\":\"%s\","
			"\"x\":%d,\"y\":%d,"
			"\"width\":%d,\"height\":%d}",
			view->id,
			esc_app, esc_title,
			geo.x, geo.y, geo.width, geo.height);
		wm_ipc_broadcast_event(&server->ipc,
			WM_IPC_EVENT_FOCUS_CHANGED, buf);
	}

	/* Announce to AT-SPI for screen readers */
	wm_atspi_announce_focus(server->atspi_bridge,
		"window", view->title ? view->title : view->app_id);

	/* Update decoration on newly focused view */
	if (view->decoration) {
		wm_decoration_set_focused(view->decoration, true,
			server->style);
	}

	/* Apply focus opacity to newly focused view */
	wm_view_set_opacity(view, view->focus_alpha);

	/* Send keyboard focus -- unless the session is locked (the lock
	 * surface has it, and what is typed is a password; the window gets
	 * it when unlocked), or a layer surface (a launcher) holds it
	 * exclusively */
	bool locked = wm_session_is_locked(server);
	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(seat);
	if (!locked && !wm_layer_shell_exclusive_surface(server)) {
		/* With no keyboard yet too: the focus is the window's, and
		 * a keyboard plugged in later types into it (wlroots sends
		 * it the enter); the input method relay looks it up */
		struct wlr_surface *ksurface = wm_view_surface(view);
		if (!ksurface)	/* an internal window types by itself */
			wlr_seat_keyboard_notify_clear_focus(seat);
		else if (keyboard)
			wlr_seat_keyboard_notify_enter(seat, ksurface,
				keyboard->keycodes, keyboard->num_keycodes,
				&keyboard->modifiers);
		else
			wlr_seat_keyboard_notify_enter(seat, ksurface, NULL,
				0, NULL);
	}

	if (!locked) {
		/* Notify text input relay of focus change for IME */
		wm_text_input_focus_change(server,
			wm_view_surface(view));

		/* Update pointer constraint for the newly focused surface */
		wm_protocols_update_pointer_constraint(server,
			wm_view_surface(view));

		/* Update keyboard shortcuts inhibitor for the newly focused
		 * surface */
		wm_protocols_update_kb_shortcuts_inhibitor(server,
			wm_view_surface(view));
	}

	/* Update toolbar icon bar to reflect focus change */
	wm_toolbar_update_iconbar(server->toolbar);

	/* Clear the user-initiated flag after focus change completes */
	server->focus_user_initiated = false;

	/* The keys file's FocusOut and FocusIn (Window.cc setFocusFlag) */
	if (was_focused != view) {
		if (was_focused && was_focused->mapped)
			wm_cursor_run_event(server, WM_MOUSE_CTX_WINDOW,
				WM_MOUSE_FOCUS_OUT, was_focused);
		if (server->focused_view == view && view->mapped)
			wm_cursor_run_event(server, WM_MOUSE_CTX_WINDOW,
				WM_MOUSE_FOCUS_IN, view);
	}
}

void
wm_focus_view(struct wm_view *view, struct wlr_surface *surface)
{
	focus_view(view, surface, true);
}

void
wm_focus_view_noraise(struct wm_view *view)
{
	focus_view(view, NULL, false);
}

void
wm_unfocus_current(struct wm_server *server)
{
	struct wm_view *was_focused = server->focused_view;
	struct wlr_surface *prev_surface =
		server->seat->keyboard_state.focused_surface;
	if (prev_surface) {
		struct wm_view *prev_view =
			wm_view_from_surface(server, prev_surface);
		if (prev_view)
			wm_view_set_activated(prev_view, false);
	}
	/* Notify text input relay of focus loss for IME */
	wm_text_input_focus_change(server, NULL);
	/* Deactivate pointer constraint when unfocusing */
	wm_protocols_update_pointer_constraint(server, NULL);
	/* Deactivate keyboard shortcuts inhibitor when unfocusing */
	wm_protocols_update_kb_shortcuts_inhibitor(server, NULL);
	server->focused_view = NULL;
	/* The lock surface keeps the keyboard */
	if (!wm_session_is_locked(server))
		wlr_seat_keyboard_notify_clear_focus(server->seat);
	if (was_focused && was_focused->mapped)
		wm_cursor_run_event(server, WM_MOUSE_CTX_WINDOW,
			WM_MOUSE_FOCUS_OUT, was_focused);
}

void
wm_focus_fallback(struct wm_server *server, struct wm_view *except)
{
	struct wm_workspace *ws = wm_workspace_get_active(server);
	struct wm_view *v, *best = NULL;

	/* focusSameHead: the pointer's head only, unless a window is being
	 * moved (FocusControl::lastFocusedWindow) */
	struct wm_output *head = NULL;
	if (server->config && server->config->focus_same_head &&
	    server->cursor_mode != WM_CURSOR_MOVE) {
		struct wlr_output *o = wlr_output_layout_output_at(
			server->output_layout, server->cursor->x,
			server->cursor->y);
		head = o ? wm_output_from_wlr(server, o) : NULL;
	}

	/* Most recently focused; ties keep stacking (list) order */
	wl_list_for_each(v, &server->views, link) {
		/* Disabled scene node: unmapped or minimized */
		if (v == except || v->minimized ||
		    !v->scene_tree->node.enabled)
			continue;
		if (v->workspace != ws && !v->sticky)
			continue;
		if (head && wm_output_for_view(v) != head)
			continue;
		if (v->focus_hidden)
			continue;
		if (!best || v->focus_seq > best->focus_seq)
			best = v;
	}
	if (best)
		wm_focus_view(best, wm_view_surface(best));
	else
		wm_unfocus_current(server);
}

/* A window that is on the screen now, and takes the focus */
static bool
can_focus_here(struct wm_view *view)
{
	return view->mapped && !view->docked && !view->focus_hidden &&
		!view->minimized && view->scene_tree->node.enabled &&
		(view->sticky || view->workspace ==
			wm_workspace_get_active(view->server));
}

void
wm_focus_next_view(struct wm_server *server)
{
	/* The last entry in the list is the bottom of the stack */
	struct wm_view *view, *next = NULL;
	wl_list_for_each(view, &server->views, link) {
		if (view != server->focused_view && can_focus_here(view))
			next = view;
	}
	if (next)
		wm_focus_view(next, wm_view_surface(next));
}

void
wm_focus_prev_view(struct wm_server *server)
{
	/* The current view is at the front: the one under it */
	struct wm_view *view, *prev = NULL;
	int n = 0;
	wl_list_for_each(view, &server->views, link) {
		if (!can_focus_here(view))
			continue;
		prev = view;
		if (++n == 2)
			break;
	}
	if (prev && prev != server->focused_view)
		wm_focus_view(prev, wm_view_surface(prev));
}

void
wm_view_raise(struct wm_view *view)
{
	wl_list_remove(&view->link);
	wl_list_insert(&view->server->views, &view->link);
	raise_node(view);
	wm_xwayland_view_raised(view);
	wm_cursor_rebase(view->server);
}

void
wm_view_lower(struct wm_view *view)
{
	/* Move to bottom of the views list */
	wl_list_remove(&view->link);
	wl_list_insert(view->server->views.prev, &view->link);
	wlr_scene_node_lower_to_bottom(&view->scene_tree->node);
	wm_cursor_rebase(view->server);
}

struct wlr_scene_tree *
get_layer_tree(struct wm_server *server, enum wm_view_layer layer)
{
	switch (layer) {
	case WM_LAYER_DESKTOP:
		return server->view_layer_desktop;
	case WM_LAYER_BELOW:
		return server->view_layer_below;
	case WM_LAYER_ABOVE:
		return server->view_layer_above;
	case WM_LAYER_NORMAL:
	default:
		return server->view_layer_normal;
	}
}

static struct wlr_scene_tree *
home_tree(struct wm_view *view)
{
	struct wm_server *server = view->server;
	struct wm_workspace *ws = home_workspace(view);
	if (view->fullscreen)
		return ws ? ws->fullscreen_tree : server->layer_overlay;
	if (ws)
		return ws->layer_trees[view->layer];
	if (view->sticky && view->layer == WM_LAYER_NORMAL)
		return server->sticky_tree;
	return get_layer_tree(server, view->layer);
}

void
wm_view_rehome(struct wm_view *view)
{
	/* A docked one is in the slit's */
	if (view->docked)
		return;
	struct wlr_scene_tree *home = home_tree(view);
	if (view->scene_tree->node.parent == home)
		return;
	wlr_scene_node_reparent(&view->scene_tree->node, home);
	raise_node(view);
}

void
wm_view_rehome_sticky(struct wm_server *server)
{
	struct wm_view *view;
	bool any = false;
	wl_list_for_each(view, &server->views, link) {
		if (view->sticky && !view->docked) {
			wm_view_rehome(view);
			any = true;
		}
	}
	if (!any)
		return;
	/* The list has the stacking order: from the bottom up, each over
	 * the ones before */
	for (struct wl_list *pos = server->views.prev; pos != &server->views;
	     pos = pos->prev) {
		view = wl_container_of(pos, view, link);
		if (view->docked || (!view->sticky &&
		    view->workspace != server->current_workspace))
			continue;
		wlr_scene_node_raise_to_top(&view->scene_tree->node);
		if (view->sticky)
			wm_xwayland_view_raised(view);
	}
}

void
wm_view_set_layer(struct wm_view *view, enum wm_view_layer layer)
{
	if (layer < 0 || layer >= WM_VIEW_LAYER_COUNT) {
		return;
	}
	if (view->layer == layer) {
		return;
	}

	view->layer = layer;

	wm_view_rehome(view);
	wlr_scene_node_raise_to_top(&view->scene_tree->node);
	wm_xwayland_view_raised(view);
}

void
wm_view_raise_layer(struct wm_view *view)
{
	if (view->layer < WM_LAYER_ABOVE) {
		wm_view_set_layer(view, view->layer + 1);
	}
}

void
wm_view_lower_layer(struct wm_view *view)
{
	if (view->layer > WM_LAYER_DESKTOP) {
		wm_view_set_layer(view, view->layer - 1);
	}
}

enum wm_view_layer
wm_view_layer_from_name(const char *name)
{
	if (!name) {
		return WM_LAYER_NORMAL;
	}
	if (strcasecmp(name, "Desktop") == 0) {
		return WM_LAYER_DESKTOP;
	} else if (strcasecmp(name, "Bottom") == 0 ||
		   strcasecmp(name, "Below") == 0) {
		return WM_LAYER_BELOW;
	} else if (strcasecmp(name, "Top") == 0 ||
		   strcasecmp(name, "Above") == 0 ||
		   strcasecmp(name, "AboveDock") == 0 ||
		   strcasecmp(name, "Dock") == 0) {
		return WM_LAYER_ABOVE;
	}
	return WM_LAYER_NORMAL;
}

void
wm_focus_update_for_cursor(struct wm_server *server,
	double cursor_x, double cursor_y)
{
	/* Only apply focus-follows-mouse policies (sloppy or strict) */
	if (server->focus_policy != WM_FOCUS_SLOPPY &&
	    server->focus_policy != WM_FOCUS_STRICT_MOUSE) {
		return;
	}

	/* Don't change focus during interactive move/resize */
	if (server->cursor_mode != WM_CURSOR_PASSTHROUGH) {
		return;
	}

	double sx, sy;
	struct wlr_surface *surface = NULL;
	struct wm_view *view = wm_view_at(server, cursor_x, cursor_y,
		&surface, &sx, &sy);

	if (view && view != server->focused_view) {
		/*
		 * Sloppy focus: focus the view under the pointer but
		 * do NOT raise it. Only raising happens on click.
		 */
		server->focus_user_initiated = true;
		wm_focus_view_noraise(view);
	}
}

/* --- Deiconify helper --- */

void
deiconify_view(struct wm_view *view)
{
	/* A window behind another tab is shown in its place */
	if (view->tab_group && view->tab_group->active_view != view)
		wm_tab_group_activate(view->tab_group, view);
	/* Ends hidden, when it is being minimized */
	if (view->minimized && view->animation)
		wm_animation_cancel(view->animation);
	view->minimized = false;
	wlr_scene_node_set_enabled(&view->scene_tree->node, true);
	wm_foreign_toplevel_set_minimized(view, false);
	wm_view_set_minimized_state(view, false);
	wm_focus_view(view, wm_view_surface(view));
	wm_view_raise(view);
	wm_toolbar_update_iconbar(view->server->toolbar);

	/* Animate fade-in on restore if configured */
	if (view->server->config &&
	    view->server->config->animate_minimize) {
		wm_animation_start(view, WM_ANIM_FADE_IN,
			0, view->focus_alpha,
			view->server->config->animation_duration_ms,
			NULL, NULL);
	}
}

/* --- Window cycling (Fluxbox FocusControl::cycleFocus) --- */

static bool
cycle_eligible(struct wm_server *server, struct wm_view *v,
	const struct wm_window_list_spec *spec)
{
	if (!v->mapped || v->docked || v->focus_hidden)
		return false;
	if (spec && spec->groups && v->tab_group &&
	    v->tab_group->active_view != v)
		return false;
	if (spec && spec->pattern &&
	    !wm_client_pattern_match(server, spec->pattern, v))
		return false;
	return true;
}

/* True if a sorts before b: most recently focused first */
static bool
before_focus_order(const struct wm_view *a, const struct wm_view *b)
{
	return a->focus_seq > b->focus_seq;
}

static bool
before_creation_order(const struct wm_view *a, const struct wm_view *b)
{
	return a->id < b->id;
}

/* Stable insertion sort: ties keep stacking (list) order */
static void
sort_views(struct wm_view **list, int count,
	bool (*before)(const struct wm_view *, const struct wm_view *))
{
	for (int i = 1; i < count; i++) {
		struct wm_view *v = list[i];
		int j = i - 1;
		while (j >= 0 && before(v, list[j])) {
			list[j + 1] = list[j];
			j--;
		}
		list[j + 1] = v;
	}
}

static bool
modifiers_held(struct wm_server *server)
{
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
	if (!kb)
		return false;
	/* Lock modifiers don't count as "held" */
	return (wlr_keyboard_get_modifiers(kb) &
		~(WLR_MODIFIER_CAPS | WLR_MODIFIER_MOD2)) != 0;
}

/* The modifiers held, not counting the locks */
static uint32_t
held_modifiers(struct wm_server *server)
{
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(server->seat);
	if (!kb)
		return 0;
	return wlr_keyboard_get_modifiers(kb) &
		~(WLR_MODIFIER_CAPS | WLR_MODIFIER_MOD2);
}

void
wm_snap_step_minimized(struct wm_view *view)
{
	struct wm_server *server = view->server;
	uint32_t mods = held_modifiers(server);
	/* Nothing held, nothing to undo it while */
	server->snap_step.view = mods ? view : NULL;
	server->snap_step.mods = mods;
}

void wm_snap_step_forget(struct wm_server *server);

bool
wm_snap_step_pending(struct wm_server *server)
{
	struct wm_view *view = server->snap_step.view;
	if (!view)
		return false;
	if (!view->mapped || !view->scene_tree ||
	    view->scene_tree->node.enabled ||
	    (held_modifiers(server) & server->snap_step.mods) !=
	    server->snap_step.mods) {
		wm_snap_step_forget(server);
		return false;
	}
	return true;
}

bool
wm_snap_step_restore(struct wm_server *server)
{
	struct wm_view *view = server->snap_step.view;
	if (!view)
		return false;
	uint32_t mods = server->snap_step.mods;
	server->snap_step.view = NULL;
	server->snap_step.mods = 0;
	/* Still minimized, and the keys that were down still are */
	if (!view->mapped || !view->scene_tree ||
	    view->scene_tree->node.enabled ||
	    (held_modifiers(server) & mods) != mods)
		return false;

	server->focus_user_initiated = true;
	if (!view->sticky && view->workspace &&
	    view->workspace != wm_workspace_get_active(server))
		wm_workspace_switch(server, view->workspace->index);
	deiconify_view(view);
	return true;
}

void
wm_snap_step_forget(struct wm_server *server)
{
	server->snap_step.view = NULL;
	server->snap_step.mods = 0;
}

void
wm_snap_step_modifiers_changed(struct wm_server *server, uint32_t held)
{
	if (server->snap_step.view &&
	    (held & server->snap_step.mods) != server->snap_step.mods)
		wm_snap_step_forget(server);
}

void
wm_focus_cycle_end(struct wm_server *server)
{
	server->focus_cycle.active = false;
	server->focus_cycle.restore_minimized = NULL;
	if (server->focused_view)
		server->focused_view->focus_seq =
			++server->focus_seq_counter;
}

/*
 * The windows a window list goes through (FocusableList): those spec
 * allows, most recently focused first, or in creation order with
 * {static}. The caller frees *out; returns the count (-1 on error).
 */
static int
focus_list(struct wm_server *server, const struct wm_window_list_spec *spec,
	struct wm_view ***out)
{
	*out = NULL;
	int n = wl_list_length(&server->views);
	if (n <= 0)
		return 0;
	struct wm_view **list = calloc((size_t)n, sizeof(*list));
	if (!list)
		return -1;

	int count = 0;
	struct wm_view *v;
	wl_list_for_each(v, &server->views, link) {
		if (count < n && cycle_eligible(server, v, spec))
			list[count++] = v;
	}
	sort_views(list, count, spec && spec->static_order ?
		before_creation_order : before_focus_order);
	*out = list;
	return count;
}

/* Bring a window forward: its workspace, deiconified, focused, raised */
static void
focus_raise(struct wm_server *server, struct wm_view *cand)
{
	if (!cand->sticky && cand->workspace &&
	    cand->workspace != wm_workspace_get_active(server))
		wm_workspace_switch(server, cand->workspace->index);
	server->focus_user_initiated = true;
	if (!cand->scene_tree->node.enabled) {
		deiconify_view(cand);
	} else {
		wm_focus_view(cand, NULL);
		wm_view_raise(cand);
	}
}

void
wm_focus_goto_window(struct wm_server *server,
	const struct wm_window_list_spec *spec, int num)
{
	/* FocusControl::goToWindowNumber: from the end when negative, the
	 * last there is when there are fewer */
	struct wm_view **list;
	int count = focus_list(server, spec, &list);
	if (count <= 0 || num == 0) {
		free(list);
		return;
	}
	int i = num > 0 ? num - 1 : count + num;
	if (i >= count)
		i = count - 1;
	if (i < 0)
		i = 0;
	struct wm_view *cand = list[i];
	free(list);
	focus_raise(server, cand);
}

void
wm_focus_cycle(struct wm_server *server,
	const struct wm_window_list_spec *spec, bool reverse)
{
	struct wm_view **list;
	int count = focus_list(server, spec, &list);
	if (count < 0)
		return;

	struct wm_view *focused = server->focused_view;
	int cur = -1;
	for (int i = 0; i < count; i++) {
		if (list[i] == focused ||
		    (focused && focused->tab_group &&
		     list[i]->tab_group == focused->tab_group))
			cur = i;
	}

	struct wm_view *cand = NULL;
	if (count > 0) {
		if (cur < 0)
			cand = list[reverse ? count - 1 : 0];
		else if (count > 1)
			cand = list[(cur + (reverse ? count - 1 : 1)) % count];
	}
	free(list);
	if (!cand)
		return;

	bool held = modifiers_held(server);
	struct wm_view *prev_restored = server->focus_cycle.restore_minimized;
	server->focus_cycle.restore_minimized = NULL;
	server->focus_cycle.active = held;

	/* Focusing a window on another workspace switches to it */
	if (!cand->sticky && cand->workspace &&
	    cand->workspace != wm_workspace_get_active(server))
		wm_workspace_switch(server, cand->workspace->index);

	server->focus_user_initiated = true;
	bool minimized = cand->minimized;
	if (!cand->scene_tree->node.enabled || minimized) {
		deiconify_view(cand);
		/* Re-iconified if the cycle moves past it */
		if (held && minimized)
			server->focus_cycle.restore_minimized = cand;
	} else {
		wm_focus_view(cand, NULL);
		wm_view_raise(cand);
	}

	if (prev_restored && prev_restored != cand && prev_restored->mapped)
		wm_view_minimize(prev_restored);

	if (!held)
		wm_focus_cycle_end(server);
}

/* demandsAttentionTimeout: its frame and iconbar button flash focused
 * (AttentionNoticeHandler's ToggleFrameFocusCmd) */
static int
attention_flash(void *data)
{
	struct wm_view *view = data;
	struct wm_server *server = view->server;
	view->attention_state = !view->attention_state;
	if (view->decoration)
		wm_decoration_set_focused(view->decoration,
			view->attention_state || view == server->focused_view,
			server->style);
	wm_toolbar_update_iconbar(server->toolbar);
	int ms = server->config ? server->config->demands_attention_ms : 0;
	if (ms > 0)
		wl_event_source_timer_update(view->attention_timer, ms);
	return 0;
}

void
wm_view_set_urgent(struct wm_view *view, bool urgent)
{
	if (view->urgent == urgent)
		return;
	struct wm_server *server = view->server;
	view->urgent = urgent;

	int ms = server->config ? server->config->demands_attention_ms : 0;
	if (urgent && ms > 0 && view != server->focused_view) {
		if (!view->attention_timer)
			view->attention_timer = wl_event_loop_add_timer(
				server->wl_event_loop, attention_flash, view);
		if (view->attention_timer)
			wl_event_source_timer_update(view->attention_timer, ms);
	} else if (!urgent) {
		if (view->attention_timer) {
			wl_event_source_remove(view->attention_timer);
			view->attention_timer = NULL;
		}
		if (view->attention_state) {
			view->attention_state = false;
			if (view->decoration)
				wm_decoration_set_focused(view->decoration,
					view == server->focused_view,
					server->style);
		}
	}
	wm_toolbar_update_iconbar(server->toolbar);
	wm_ext_workspace_schedule(server);
}

void
wm_view_present(struct wm_view *view)
{
	struct wm_server *server = view->server;

	/* On another workspace: go there */
	if (!view->sticky && view->workspace &&
	    view->workspace != wm_workspace_get_active(server))
		wm_workspace_switch(server, view->workspace->index);

	/* A background tab becomes the visible one */
	if (view->tab_group && view->tab_group->active_view != view)
		wm_tab_group_activate(view->tab_group, view);

	server->focus_user_initiated = true;
	if (!view->scene_tree->node.enabled) {
		wm_view_unminimize(view);
	} else {
		wm_focus_view(view, NULL);
		wm_view_raise(view);
	}
}

static struct wm_view *
root_transient(struct wm_view *view)
{
	for (int depth = 0; depth < 32; depth++) {
		struct wm_view *parent = wm_view_parent(view);
		if (!parent || parent == view)
			break;
		view = parent;
	}
	return view;
}

/*
 * A key the focused window got: noFocusWhileTypingDelay keeps new
 * windows from taking the focus while its user types (Return isn't
 * typing: the window it starts is expected).  FluxboxWindow::keyPressEvent
 */
void
wm_view_note_key(struct wm_view *view, uint32_t sym)
{
	/* X's IsModifierKey */
	if ((sym >= XKB_KEY_Shift_L && sym <= XKB_KEY_Hyper_R) ||
	    (sym >= XKB_KEY_ISO_Lock && sym <= XKB_KEY_ISO_Level5_Lock) ||
	    sym == XKB_KEY_Mode_switch || sym == XKB_KEY_Num_Lock)
		return;
	if (sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter) {
		view->last_key_ms = 0;
		return;
	}
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	view->last_key_ms = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static bool
is_typing(struct wm_view *view)
{
	int delay = view->server->config ?
		view->server->config->no_focus_while_typing_ms : 0;
	if (delay <= 0 || view->last_key_ms == 0)
		return false;
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	int64_t now = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
	return now - view->last_key_ms < delay;
}

/*
 * May a window take the focus by itself? Fluxbox's
 * FluxboxWindow::focusRequestFromClient: not with [FocusProtection]
 * Deny, not from a focused Lock window, and not from a fullscreen window
 * on the same head, or while the focused window's user is typing,
 * unless it is a dialog of that window.
 */
static bool
focus_request_allowed(struct wm_view *view, bool check_deny)
{
	struct wm_view *focused = view->server->focused_view;
	if (check_deny && (view->focus_protection & WM_FOCUS_PROT_DENY))
		return false;
	if (!focused || focused == view || !focused->mapped)
		return true;
	if (focused->focus_protection & WM_FOCUS_PROT_LOCK)
		return false;
	if (root_transient(view) != root_transient(focused) &&
	    ((focused->fullscreen &&
	      wm_output_for_view(focused) == wm_output_for_view(view)) ||
	     is_typing(focused)))
		return false;
	return true;
}

void
wm_view_focus_new(struct wm_view *view)
{
	/* FluxboxWindow::isFocusNew */
	bool focus_new = view->server->config ?
		view->server->config->focus_new_windows : true;
	if (view->focus_protection & WM_FOCUS_PROT_GAIN)
		focus_new = true;
	else if (view->focus_protection & WM_FOCUS_PROT_REFUSE)
		focus_new = false;
	if (!focus_new)
		return;
	/* A new window is not held back by its own Deny */
	if (focus_request_allowed(view, false)) {
		/* A new tab that gets the focus is the one shown
		 * (FluxboxWindow::setCurrentClient) */
		if (view->tab_group && view->tab_group->active_view != view)
			wm_tab_group_activate(view->tab_group, view);
		wm_focus_view(view, wm_view_surface(view));
	} else {
		wm_view_lower(view);
		wm_view_set_urgent(view, true);
	}
}

bool
wm_view_request_activate(struct wm_view *view, bool allowed)
{
	if (!view || !view->mapped || view->docked || view->no_focus)
		return false;
	struct wm_view *focused = view->server->focused_view;

	/* [FocusProtection] {Gain}: this window may ask for the focus */
	if (view->focus_protection & WM_FOCUS_PROT_GAIN)
		allowed = true;
	/* Or it is the answer to a click in the tray menu of its program
	 * (systray.activationGrace) */
	if (!allowed && wm_tray_grant_allows(wm_view_pid(view),
			wm_tray_grant_now_ms()))
		allowed = true;

	if (!focus_request_allowed(view, true))
		allowed = false;

	if (!allowed) {
		/* Not now: the iconbar shows it wants attention */
		if (focused != view)
			wm_view_set_urgent(view, true);
		return false;
	}
	wm_view_present(view);
	return true;
}

/*
 * DeiconifyCmd: the icons newest first; with Last only the first that
 * qualifies.  Current brings it to the current workspace, Origin goes to
 * its own, OriginQuiet leaves it there.
 */
void
wm_view_deiconify(struct wm_server *server, bool all, bool any_workspace,
	enum wm_deiconify_dest dest)
{
	struct wm_workspace *ws = wm_workspace_get_active(server);
	struct wm_view *icons[256];
	int n = 0;
	struct wm_view *view;
	wl_list_for_each(view, &server->views, link) {
		/* (Not one behind a tab or on another output's workspace,
		 * which is hidden as well) */
		if (!view->mapped || view->docked || !view->minimized)
			continue;
		if (!any_workspace && view->workspace != ws && !view->sticky)
			continue;
		/* Newest first; the same age keeps stacking order */
		int at = n < 256 ? n : 255;
		while (at > 0 && icons[at - 1]->iconify_seq <
		       view->iconify_seq) {
			if (at < 256)
				icons[at] = icons[at - 1];
			at--;
		}
		if (at < 256)
			icons[at] = view;
		if (n < 256)
			n++;
	}
	for (int k = 0; k < n && (all || k == 0); k++) {
		struct wm_view *next = icons[k];
		if (dest == WM_DEICONIFY_CURRENT && !next->sticky &&
		    next->workspace != ws)
			wm_view_move_to_workspace(next, ws);
		if (dest == WM_DEICONIFY_ORIGIN && next->workspace &&
		    next->workspace != ws && !next->sticky)
			wm_workspace_switch(server, next->workspace->index);
		next->minimized = false;
		wlr_scene_node_set_enabled(&next->scene_tree->node, true);
		wm_foreign_toplevel_set_minimized(next, false);
		wm_view_set_minimized_state(next, false);
		wm_workspace_update_visibility(server);
		/* Shown here: focused and raised */
		struct wm_workspace *now = wm_workspace_get_active(server);
		if (next->sticky || next->workspace == now) {
			wm_view_raise(next);
			wm_focus_view(next, wm_view_surface(next));
		}
	}
	wm_toolbar_update_iconbar(server->toolbar);
}

void
wm_view_deiconify_last(struct wm_server *server)
{
	wm_view_deiconify(server, false, false, WM_DEICONIFY_CURRENT);
}

void
wm_view_deiconify_all(struct wm_server *server)
{
	wm_view_deiconify(server, true, true, WM_DEICONIFY_CURRENT);
}

void
wm_view_deiconify_all_workspace(struct wm_server *server)
{
	wm_view_deiconify(server, true, false, WM_DEICONIFY_CURRENT);
}

/* --- Directional focus --- */

void
wm_view_focus_direction(struct wm_server *server, int dx, int dy)
{
	struct wm_view *focused = server->focused_view;
	if (!focused)
		return;

	struct wlr_box fgeo;
	wm_view_get_geometry(focused, &fgeo);
	int fx = fgeo.x + fgeo.width / 2;
	int fy = fgeo.y + fgeo.height / 2;

	struct wm_view *best = NULL;
	double best_score = 1e18;

	struct wm_view *v;
	wl_list_for_each(v, &server->views, link) {
		if (v == focused)
			continue;
		if (v->workspace != wm_workspace_get_active(server) &&
		    !v->sticky)
			continue;
		if (!v->scene_tree->node.enabled)
			continue;

		struct wlr_box vgeo;
		wm_view_get_geometry(v, &vgeo);
		int vx = vgeo.x + vgeo.width / 2;
		int vy = vgeo.y + vgeo.height / 2;

		int ddx = vx - fx;
		int ddy = vy - fy;

		/* Filter: view must be in the requested direction */
		if (dx > 0 && ddx <= 0)
			continue;
		if (dx < 0 && ddx >= 0)
			continue;
		if (dy > 0 && ddy <= 0)
			continue;
		if (dy < 0 && ddy >= 0)
			continue;

		/* Weighted distance: penalize off-axis deviation */
		double primary = (dx != 0) ? abs(ddx) : abs(ddy);
		double secondary = (dx != 0) ? abs(ddy) : abs(ddx);
		double score = primary + secondary * 2.0;

		if (score < best_score) {
			best_score = score;
			best = v;
		}
	}

	if (best)
		wm_focus_view(best, wm_view_surface(best));
}
