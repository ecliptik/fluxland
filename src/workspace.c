/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * workspace.c - Virtual desktop / workspace management
 */

#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/util/log.h>

#include "config.h"
#include "ipc.h"
#include "output.h"
#include "ext_workspace.h"
#include "server.h"
#include "tabgroup.h"
#include "toolbar.h"
#include "util.h"
#include "cursor.h"
#include "mousebind.h"
#include "view.h"
#include "view_focus.h"
#include "wallpaper.h"
#include "workspace.h"

#define WS_ANIM_FRAME_MS 16 /* ~60fps */

/* Forward declarations for workspace transition */
static void ws_transition_cancel(struct wm_server *server);
static void ws_transition_finish(struct wm_ws_transition *trans);

/* Check if per-output workspace mode is active */
static bool
is_per_output_mode(struct wm_server *server)
{
	return server->config &&
		server->config->workspace_mode == WM_WORKSPACE_PER_OUTPUT;
}

/* Find which output a view is positioned on */
static struct wm_output *
get_view_output(struct wm_view *view)
{
	struct wlr_output *wlr_output = wlr_output_layout_output_at(
		view->server->output_layout,
		view->x + 1, view->y + 1);
	if (!wlr_output)
		return NULL;
	return wm_output_from_wlr(view->server, wlr_output);
}

/*
 * Update visibility of all views based on per-output workspace state.
 * In per-output mode, a view is visible if its workspace matches the
 * active workspace of the output it's positioned on, unless it is
 * minimized or behind another tab.
 */
static void
update_views_per_output(struct wm_server *server)
{
	struct wm_view *view;
	wl_list_for_each(view, &server->views, link) {
		if (!view->mapped || view->docked)
			continue;
		bool visible = !view->minimized && (!view->tab_group ||
			view->tab_group->active_view == view);
		if (visible && !view->sticky) {
			/* One that is on no output stays visible */
			struct wm_output *output = get_view_output(view);
			visible = !output ||
				view->workspace == output->active_workspace;
		}
		wlr_scene_node_set_enabled(
			&view->scene_tree->node, visible);
	}
}

void
wm_workspace_update_visibility(struct wm_server *server)
{
	if (is_per_output_mode(server))
		update_views_per_output(server);
}

/* All of a workspace's trees, by number; false when i is past the last */
static bool
workspace_tree(struct wm_workspace *ws, int i, struct wlr_scene_tree **tree)
{
	if (i > WM_VIEW_LAYER_COUNT)
		return false;
	*tree = i < WM_VIEW_LAYER_COUNT ? ws->layer_trees[i] :
		ws->fullscreen_tree;
	return true;
}

void
wm_workspace_set_shown(struct wm_workspace *ws, bool shown)
{
	struct wlr_scene_tree *tree;
	for (int i = 0; workspace_tree(ws, i, &tree); i++)
		wlr_scene_node_set_enabled(&tree->node, shown);
}

/* Shift it sideways, for the slide */
static void
workspace_set_x(struct wm_workspace *ws, int x)
{
	struct wlr_scene_tree *tree;
	for (int i = 0; workspace_tree(ws, i, &tree); i++)
		wlr_scene_node_set_position(&tree->node, x, 0);
}

static void
workspace_free(struct wm_workspace *ws)
{
	struct wlr_scene_tree *tree;
	for (int i = 0; workspace_tree(ws, i, &tree); i++) {
		if (tree)
			wlr_scene_node_destroy(&tree->node);
	}
	free(ws->name);
	free(ws);
}

static struct wm_workspace *
workspace_create(struct wm_server *server, const char *name, int index)
{
	struct wm_workspace *ws = calloc(1, sizeof(*ws));
	if (!ws) {
		return NULL;
	}

	ws->server = server;
	ws->name = strdup(name);
	if (!ws->name) {
		free(ws);
		return NULL;
	}
	ws->index = index;

	/*
	 * Each workspace gets a scene tree of its own in each of the
	 * server's layers. Switching workspaces means enabling/disabling
	 * these subtrees.
	 */
	bool ok = true;
	for (int i = 0; i < WM_VIEW_LAYER_COUNT; i++) {
		ws->layer_trees[i] = wlr_scene_tree_create(
			get_layer_tree(server, i));
		ok = ok && ws->layer_trees[i];
	}
	ws->tree = ws->layer_trees[WM_LAYER_NORMAL];
	ws->fullscreen_tree = wlr_scene_tree_create(server->layer_overlay);
	if (!ok || !ws->fullscreen_tree) {
		workspace_free(ws);
		return NULL;
	}

	/* Only the first workspace starts enabled; with a workspace per
	 * output all are, as each window is shown or hidden by itself */
	wm_workspace_set_shown(ws, index == 0 || is_per_output_mode(server));

	wl_list_insert(server->workspaces.prev, &ws->link);
	return ws;
}

/*
 * Move everything on a workspace to another, keeping the stacking: its
 * windows, and with them the XWayland menus and overlays that were put
 * among them (wm_xwayland_view_raised), which are no views.
 */
static void
workspace_merge(struct wm_workspace *from, struct wm_workspace *into)
{
	struct wlr_scene_tree *tree, *dest;
	for (int i = 0; workspace_tree(from, i, &tree) &&
			workspace_tree(into, i, &dest); i++) {
		struct wlr_scene_node *node, *next;
		wl_list_for_each_safe(node, next, &tree->children, link)
			wlr_scene_node_reparent(node, dest);
	}

	struct wm_view *view, *tmp;
	wl_list_for_each_safe(view, tmp, &from->server->views, link) {
		if (view->workspace == from)
			wm_view_move_to_workspace(view, into);
	}
}

static void
workspace_destroy(struct wm_workspace *ws)
{
	wl_list_remove(&ws->link);
	workspace_free(ws);
}

void
wm_workspaces_init(struct wm_server *server, int count)
{
	wl_list_init(&server->workspaces);
	server->workspace_count = count;

	/* Create the sticky tree (always visible, above all workspaces) */
	server->sticky_tree = wlr_scene_tree_create(server->view_layer_normal);
	wlr_scene_node_raise_to_top(&server->sticky_tree->node);

	/* Create workspaces, using config names when available */
	struct wm_config *config = server->config;
	for (int i = 0; i < count; i++) {
		const char *name;
		char default_name[32];
		if (config && i < config->workspace_name_count &&
		    config->workspace_names[i]) {
			name = config->workspace_names[i];
		} else {
			snprintf(default_name, sizeof(default_name),
				"Workspace %d", i + 1);
			name = default_name;
		}
		struct wm_workspace *ws = workspace_create(server, name, i);
		if (!ws) {
			wlr_log(WLR_ERROR, "failed to create workspace %d", i);
			continue;
		}
	}

	/* Set the first workspace as current */
	server->current_workspace = wm_workspace_get(server, 0);
	server->former_workspace = -1;

}

void
wm_workspaces_finish(struct wm_server *server)
{
	ws_transition_cancel(server);

	struct wm_workspace *ws, *tmp;
	wl_list_for_each_safe(ws, tmp, &server->workspaces, link) {
		workspace_destroy(ws);
	}
	server->current_workspace = NULL;
}

struct wm_workspace *
wm_workspace_get(struct wm_server *server, int index)
{
	struct wm_workspace *ws;
	wl_list_for_each(ws, &server->workspaces, link) {
		if (ws->index == index) {
			return ws;
		}
	}
	return NULL;
}

/* Ease-in-out cubic for smooth animation */
static float
ease_in_out_cubic(float t)
{
	if (t < 0.5f)
		return 4.0f * t * t * t;
	float f = 2.0f * t - 2.0f;
	return 0.5f * f * f * f + 1.0f;
}

static void
ws_transition_finish(struct wm_ws_transition *trans)
{
	/* Snap to final positions */
	workspace_set_x(trans->new_ws, 0);
	wm_workspace_set_shown(trans->old_ws, false);
	workspace_set_x(trans->old_ws, 0);

	wl_event_source_remove(trans->timer);
	struct wm_server *server = trans->server;
	server->ws_transition = NULL;
	free(trans);
	wm_view_rehome_sticky(server);
}

static int
ws_transition_timer_callback(void *data)
{
	struct wm_ws_transition *trans = data;

	trans->elapsed_ms += WS_ANIM_FRAME_MS;

	if (trans->elapsed_ms >= trans->duration_ms) {
		ws_transition_finish(trans);
		return 0;
	}

	float t = (float)trans->elapsed_ms / (float)trans->duration_ms;
	float eased = ease_in_out_cubic(t);

	/* Old workspace slides out, new workspace slides in */
	int offset = (int)((float)trans->output_width * eased);
	int old_x = -trans->direction * offset;
	int new_x = trans->direction * (trans->output_width - offset);

	workspace_set_x(trans->old_ws, old_x);
	workspace_set_x(trans->new_ws, new_x);

	wl_event_source_timer_update(trans->timer, WS_ANIM_FRAME_MS);
	return 0;
}

/* Cancel any in-progress workspace transition immediately */
static void
ws_transition_cancel(struct wm_server *server)
{
	struct wm_ws_transition *trans = server->ws_transition;
	if (!trans)
		return;
	ws_transition_finish(trans);
}

static void
ws_transition_start_slide(struct wm_server *server,
	struct wm_workspace *old_ws, struct wm_workspace *new_ws)
{
	/* Cancel any existing transition */
	ws_transition_cancel(server);

	int duration = server->config->workspace_transition_duration_ms;
	if (duration <= 0) {
		/* No animation, instant switch */
		wm_workspace_set_shown(old_ws, false);
		wm_workspace_set_shown(new_ws, true);
		return;
	}

	/* Determine slide direction based on workspace index */
	int direction = (new_ws->index > old_ws->index) ? 1 : -1;

	/* Get output width for slide distance */
	struct wm_output *output = wm_server_get_focused_output(server);
	int output_width = 1920; /* fallback */
	if (output) {
		struct wlr_box box;
		wlr_output_layout_get_box(server->output_layout,
			output->wlr_output, &box);
		if (box.width > 0)
			output_width = box.width;
	}

	struct wm_ws_transition *trans = calloc(1, sizeof(*trans));
	if (!trans) {
		/* Fallback to instant switch */
		wm_workspace_set_shown(old_ws, false);
		wm_workspace_set_shown(new_ws, true);
		return;
	}

	trans->server = server;
	trans->old_ws = old_ws;
	trans->new_ws = new_ws;
	trans->direction = direction;
	trans->output_width = output_width;
	trans->duration_ms = duration;
	trans->elapsed_ms = 0;

	trans->timer = wl_event_loop_add_timer(server->wl_event_loop,
		ws_transition_timer_callback, trans);
	if (!trans->timer) {
		free(trans);
		wm_workspace_set_shown(old_ws, false);
		wm_workspace_set_shown(new_ws, true);
		return;
	}

	server->ws_transition = trans;

	/* Enable both trees for the duration of the transition */
	wm_workspace_set_shown(old_ws, true);
	wm_workspace_set_shown(new_ws, true);

	/* Position new workspace off-screen */
	workspace_set_x(new_ws, direction * output_width);

	/* Start animation */
	wl_event_source_timer_update(trans->timer, WS_ANIM_FRAME_MS);
}

void
wm_workspace_switch(struct wm_server *server, int index)
{
	struct wm_workspace *target = wm_workspace_get(server, index);
	if (!target) {
		return;
	}
	/* For NextWorkspace 0: back to the one before */
	struct wm_workspace *before = wm_workspace_get_active(server);
	if (before && before != target)
		server->former_workspace = before->index;

	if (is_per_output_mode(server)) {
		/*
		 * Per-output mode: switch only the focused output's
		 * active workspace. All workspace trees stay enabled;
		 * individual view visibility is managed per-view.
		 */
		struct wm_output *focused = wm_server_get_focused_output(
			server);
		if (!focused || target == focused->active_workspace)
			return;

		struct wm_workspace *old = focused->active_workspace;
		focused->active_workspace = target;

		/* Track as the server-wide current workspace too */
		server->current_workspace = target;

		/* Update per-view visibility */
		update_views_per_output(server);

		wlr_log(WLR_DEBUG,
			"workspace switch (output %s): %s -> %s",
			focused->wlr_output->name,
			old->name, target->name);
	} else {
		/* Global mode */
		if (target == server->current_workspace)
			return;

		struct wm_workspace *old = server->current_workspace;
		server->current_workspace = target;

		/* Check for animated transition */
		if (server->config &&
		    server->config->workspace_transition ==
		    WM_TRANSITION_SLIDE) {
			ws_transition_start_slide(server, old, target);
		} else {
			/* Cancel any in-progress transition first */
			ws_transition_cancel(server);
			/* Instant switch */
			wm_workspace_set_shown(old, false);
			wm_workspace_set_shown(target, true);
		}
		wm_view_rehome_sticky(server);

		wlr_log(WLR_DEBUG, "workspace switch: %s -> %s",
			old->name, target->name);
	}

	/* Update toolbar workspace buttons and icon bar */
	wm_toolbar_update_workspace(server->toolbar);

	/* Switch wallpaper for the new workspace */
	wm_wallpaper_switch(server->wallpaper, target->index);

	/* Broadcast workspace switch event via IPC */
	{
		char esc_name[128], buf[256];
		wm_json_escape(esc_name, sizeof(esc_name), target->name);
		snprintf(buf, sizeof(buf),
			"{\"event\":\"workspace\","
			"\"index\":%d,"
			"\"name\":\"%s\"}",
			target->index, esc_name);
		wm_ipc_broadcast_event(&server->ipc,
			WM_IPC_EVENT_WORKSPACE, buf);
	}
	wm_ext_workspace_schedule(server);

	/* Its most recently focused window (FocusControl::revertFocus) */
	wm_focus_fallback(server, NULL);

	/* The keys file's ChangeWorkspace, once the switch is done
	 * (BScreen::changeWorkspaceID) */
	wm_cursor_run_event(server, WM_MOUSE_CTX_DESKTOP, WM_MOUSE_FOCUS_IN,
		NULL);
	wm_cursor_rebase(server);
}

void
wm_workspace_switch_next(struct wm_server *server)
{
	struct wm_workspace *current = wm_workspace_get_active(server);
	int next = (current->index + 1) % server->workspace_count;
	wm_workspace_switch(server, next);
}

void
wm_workspace_switch_prev(struct wm_server *server)
{
	struct wm_workspace *current = wm_workspace_get_active(server);
	int prev = (current->index - 1 + server->workspace_count) %
		server->workspace_count;
	wm_workspace_switch(server, prev);
}

void
wm_view_move_to_workspace(struct wm_view *view,
	struct wm_workspace *workspace)
{
	assert(view);
	/* An urgent window may change which workspace is urgent */
	if (view->urgent)
		wm_ext_workspace_schedule(view->server);
	assert(workspace);

	if (view->workspace == workspace) {
		return;
	}

	/* (A sticky, fullscreen or layered one stays in the tree it has) */
	view->workspace = workspace;
	wm_view_rehome(view);

	/* Its tabs share its frame: they go too */
	struct wm_view *tab;
	if (view->tab_group) {
		wl_list_for_each(tab, &view->tab_group->views, tab_link)
			wm_view_move_to_workspace(tab, workspace);
	}

	/* Update toolbar icon bar (view changed workspace) */
	wm_toolbar_update_iconbar(view->server->toolbar);
}

void
wm_view_send_to_workspace(struct wm_server *server, struct wm_view *view,
	int index)
{
	if (!view) {
		return;
	}

	struct wm_workspace *target = wm_workspace_get(server, index);
	if (!target || target == view->workspace) {
		return;
	}

	/*
	 * If the view is sticky, un-stick it first since we're
	 * explicitly moving it to a workspace.
	 */
	if (view->sticky) {
		wm_view_set_sticky(view, false);
	}

	wm_view_move_to_workspace(view, target);

	/*
	 * The view is now on a different workspace that may not be
	 * visible. If the target workspace is not the current one,
	 * hide the view and focus the next view on the current workspace.
	 */
	struct wm_workspace *active = wm_workspace_get_active(server);

	if (is_per_output_mode(server)) {
		/* Update per-view visibility */
		update_views_per_output(server);
	}

	if (target != active && view == server->focused_view) {
		/* View will be hidden because its workspace tree is disabled
		 * (global mode) or per-view visibility toggled it off
		 * (per-output mode) */
		wm_focus_fallback(server, view);
	}
}

void
wm_view_take_to_workspace(struct wm_server *server, struct wm_view *view,
	int index)
{
	if (!view) {
		return;
	}

	struct wm_workspace *target = wm_workspace_get(server, index);
	if (!target) {
		return;
	}

	if (view->sticky) {
		wm_view_set_sticky(view, false);
	}

	if (view->workspace != target) {
		wm_view_move_to_workspace(view, target);
	}

	wm_workspace_switch(server, index);
	wm_focus_view(view, wm_view_surface(view));
}

void
wm_view_send_to_next_workspace(struct wm_server *server,
	struct wm_view *view)
{
	struct wm_workspace *current = wm_workspace_get_active(server);
	int next = (current->index + 1) % server->workspace_count;
	wm_view_send_to_workspace(server, view, next);
}

void
wm_view_send_to_prev_workspace(struct wm_server *server,
	struct wm_view *view)
{
	struct wm_workspace *current = wm_workspace_get_active(server);
	int prev = (current->index - 1 + server->workspace_count) %
		server->workspace_count;
	wm_view_send_to_workspace(server, view, prev);
}

void
wm_view_take_to_next_workspace(struct wm_server *server,
	struct wm_view *view)
{
	struct wm_workspace *current = wm_workspace_get_active(server);
	int next = (current->index + 1) % server->workspace_count;
	wm_view_take_to_workspace(server, view, next);
}

void
wm_view_take_to_prev_workspace(struct wm_server *server,
	struct wm_view *view)
{
	struct wm_workspace *current = wm_workspace_get_active(server);
	int prev = (current->index - 1 + server->workspace_count) %
		server->workspace_count;
	wm_view_take_to_workspace(server, view, prev);
}

void
wm_workspace_add(struct wm_server *server)
{
	int new_index = server->workspace_count;
	char name[32];
	snprintf(name, sizeof(name), "Workspace %d", new_index + 1);

	struct wm_workspace *ws = workspace_create(server, name, new_index);
	if (!ws) {
		wlr_log(WLR_ERROR, "%s", "failed to add workspace");
		return;
	}

	server->workspace_count++;
	wm_toolbar_update_workspace(server->toolbar);
	wm_ext_workspace_schedule(server);
}

void
wm_workspace_remove_last(struct wm_server *server)
{
	if (server->workspace_count <= 1) {
		return;
	}

	int last_index = server->workspace_count - 1;
	struct wm_workspace *last = wm_workspace_get(server, last_index);
	if (!last) {
		return;
	}

	/* Move all views from the last workspace to the previous one */
	struct wm_workspace *prev_ws = wm_workspace_get(server,
		last_index - 1);
	if (!prev_ws) {
		return;
	}

	workspace_merge(last, prev_ws);

	/* If current workspace is the last one, switch to previous */
	if (server->current_workspace == last) {
		wm_workspace_switch(server, last_index - 1);
	}

	/*
	 * In per-output mode, reset any output whose active workspace
	 * points to the removed workspace.
	 */
	if (is_per_output_mode(server)) {
		struct wm_output *output;
		wl_list_for_each(output, &server->outputs, link) {
			if (output->active_workspace == last)
				output->active_workspace = prev_ws;
		}
		update_views_per_output(server);
	}

	/* A slide from or to it would go on with a freed workspace */
	ws_transition_cancel(server);
	workspace_destroy(last);
	server->workspace_count--;
	wm_toolbar_update_workspace(server->toolbar);
	wm_ext_workspace_schedule(server);
}

void
wm_workspace_remove(struct wm_server *server, int index)
{
	int count = server->workspace_count;
	if (count <= 1 || index < 0 || index >= count)
		return;
	if (index == count - 1) {
		wm_workspace_remove_last(server);
		return;
	}

	int cur = server->current_workspace ?
		server->current_workspace->index : 0;
	struct wm_workspace *gone = wm_workspace_get(server, index);
	struct wm_workspace *into = wm_workspace_get(server,
		index > 0 ? index - 1 : index + 1);
	if (!gone || !into)
		return;

	/* Its windows join the neighbouring workspace */
	workspace_merge(gone, into);

	/* The later workspaces move down a place, windows and names */
	for (int j = index; j < count - 1; j++) {
		struct wm_workspace *ws = wm_workspace_get(server, j);
		struct wm_workspace *next = wm_workspace_get(server, j + 1);
		if (!ws || !next)
			break;
		workspace_merge(next, ws);
		free(ws->name);
		ws->name = next->name;
		next->name = NULL;
	}

	/* The last one is empty now */
	wm_workspace_remove_last(server);

	/* Keep showing what was shown */
	int shown = cur > index ? cur - 1 :
		(cur == index && index > 0 ? index - 1 : cur);
	wm_workspace_switch(server, shown);
	wm_toolbar_update_workspace(server->toolbar);
	wm_ext_workspace_schedule(server);
}

void
wm_workspace_switch_right(struct wm_server *server)
{
	struct wm_workspace *current = wm_workspace_get_active(server);
	int next = current->index + 1;
	if (next >= server->workspace_count)
		return;
	wm_workspace_switch(server, next);
}

void
wm_workspace_switch_left(struct wm_server *server)
{
	struct wm_workspace *current = wm_workspace_get_active(server);
	int prev = current->index - 1;
	if (prev < 0)
		return;
	wm_workspace_switch(server, prev);
}

void
wm_workspace_set_name(struct wm_server *server, const char *name)
{
	struct wm_workspace *ws = wm_workspace_get_active(server);
	if (!ws || !name)
		return;

	free(ws->name);
	ws->name = strdup(name);

	wm_toolbar_update_workspace(server->toolbar);
	wm_ext_workspace_schedule(server);
}

void
wm_view_set_sticky(struct wm_view *view, bool sticky)
{
	if (view->sticky == sticky) {
		return;
	}

	view->sticky = sticky;

	/* To the sticky tree (always visible), or back to its workspace's */
	wm_view_rehome(view);

	/* With its tabs */
	struct wm_view *tab;
	if (view->tab_group) {
		wl_list_for_each(tab, &view->tab_group->views, tab_link)
			wm_view_set_sticky(tab, sticky);
	}

	/* In per-output mode, refresh visibility */
	if (is_per_output_mode(view->server))
		update_views_per_output(view->server);
}

void
wm_workspace_mode_changed(struct wm_server *server)
{
	bool per_output = is_per_output_mode(server);
	ws_transition_cancel(server);

	/* The trees tell the workspaces apart in one mode, the windows'
	 * own nodes in the other */
	struct wm_workspace *ws;
	wl_list_for_each(ws, &server->workspaces, link)
		wm_workspace_set_shown(ws,
			per_output || ws == server->current_workspace);
	struct wm_output *output;
	wl_list_for_each(output, &server->outputs, link)
		output->active_workspace = server->current_workspace;
	wm_view_rehome_sticky(server);
	if (per_output) {
		update_views_per_output(server);
	} else {
		struct wm_view *view;
		wl_list_for_each(view, &server->views, link) {
			if (!view->mapped || view->docked)
				continue;
			wlr_scene_node_set_enabled(&view->scene_tree->node,
				!view->minimized && (!view->tab_group ||
				view->tab_group->active_view == view));
		}
	}

	struct wm_view *focused = server->focused_view;
	if (focused && focused->workspace != server->current_workspace &&
	    !focused->sticky)
		wm_focus_fallback(server, NULL);
	wm_toolbar_update_workspace(server->toolbar);
	wm_toolbar_update_iconbar(server->toolbar);
	wm_ext_workspace_schedule(server);
}

struct wm_workspace *
wm_workspace_get_active(struct wm_server *server)
{
	if (is_per_output_mode(server)) {
		struct wm_output *output =
			wm_server_get_focused_output(server);
		if (output && output->active_workspace)
			return output->active_workspace;
	}
	return server->current_workspace;
}

