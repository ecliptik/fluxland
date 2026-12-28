/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * view.c - Window/view lifecycle, focus, and XDG shell handling
 */

#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include <assert.h>
#include <signal.h>
#include <cairo.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

#include "cursor.h"
#include "animation.h"
#include "config.h"
#include "decoration.h"
#include "foreign_toplevel.h"
#include "menu.h"
#include "ipc.h"
#include "output.h"
#include "placement.h"
#include "rules.h"
#include "pseudo_transparency.h"
#include "server.h"
#include "slit.h"
#include "tabgroup.h"
#include "text_input.h"
#include "toolbar.h"
#include "util.h"
#include "icon.h"
#include "fbcompat.h"
#include "tooltip.h"
#include "view.h"
#include "dialog.h"
#include "view_focus.h"
#include "view_geometry.h"
#include "workspace.h"

/* --- Opacity helpers --- */

static void
set_buffer_opacity_iter(struct wlr_scene_buffer *buffer, int sx, int sy,
	void *user_data)
{
	float *opacity = user_data;
	wlr_scene_buffer_set_opacity(buffer, *opacity);
}

void
wm_view_set_opacity(struct wm_view *view, int alpha)
{
	if (!view || !view->scene_tree) {
		return;
	}

	/* Clamp to 0-255 */
	if (alpha < 0) alpha = 0;
	if (alpha > 255) alpha = 255;

	float opacity = (float)alpha / 255.0f;
	wlr_scene_node_for_each_buffer(&view->scene_tree->node,
		set_buffer_opacity_iter, &opacity);
}

/* --- View lookup --- */

struct wm_view *
wm_view_at(struct wm_server *server, double lx, double ly,
	struct wlr_surface **surface, double *sx, double *sy)
{
	struct wlr_scene_node *node =
		wlr_scene_node_at(&server->view_tree->node, lx, ly, sx, sy);
	if (!node || node->type != WLR_SCENE_NODE_BUFFER) {
		return NULL;
	}

	struct wlr_scene_buffer *scene_buffer =
		wlr_scene_buffer_from_node(node);
	struct wlr_scene_surface *scene_surface =
		wlr_scene_surface_try_from_buffer(scene_buffer);
	if (!scene_surface) {
		return NULL;
	}

	*surface = scene_surface->surface;

	/*
	 * Walk up the scene tree to the first node with data set. Only
	 * xdg views live in server->views; XWayland views and other
	 * scene users also set node.data, so validate before returning.
	 */
	struct wlr_scene_tree *tree = node->parent;
	while (tree && &tree->node != &server->view_tree->node) {
		if (tree->node.data) {
			struct wm_view *v;
			wl_list_for_each(v, &server->views, link) {
				if (v == tree->node.data)
					return v;
			}
			return NULL;
		}
		tree = tree->node.parent;
	}

	return NULL;
}

/* --- Backend-neutral accessors --- */

static const struct wm_view_impl *
impl_of(struct wm_view *view)
{
	return view->impl ? view->impl : &wm_xdg_view_impl;
}

struct wlr_surface *
wm_view_surface(struct wm_view *view)
{
	return view ? impl_of(view)->surface(view) : NULL;
}

void
wm_view_content_geometry(struct wm_view *view, struct wlr_box *geo)
{
	impl_of(view)->content_geometry(view, geo);
}

void
wm_view_set_size(struct wm_view *view, int width, int height)
{
	impl_of(view)->set_size(view, width, height);
}

void
wm_view_set_activated(struct wm_view *view, bool activated)
{
	impl_of(view)->set_activated(view, activated);
}

void
wm_view_set_maximized_state(struct wm_view *view, bool maximized)
{
	impl_of(view)->set_maximized(view, maximized);
}

void
wm_view_set_fullscreen_state(struct wm_view *view, bool fullscreen)
{
	impl_of(view)->set_fullscreen(view, fullscreen);
}

void
wm_view_set_tiled_state(struct wm_view *view, uint32_t edges)
{
	impl_of(view)->set_tiled(view, edges);
}

void
wm_view_set_minimized_state(struct wm_view *view, bool minimized)
{
	if (impl_of(view)->set_minimized)
		impl_of(view)->set_minimized(view, minimized);
}

void
wm_view_set_xprop(struct wm_view *view, const char *name, const char *value)
{
	if (impl_of(view)->set_xprop) {
		impl_of(view)->set_xprop(view, name, value);
		return;
	}
	for (struct wm_view_prop *p = view->props; p; p = p->next) {
		if (strcmp(p->name, name) == 0) {
			char *v = strdup(value);
			if (v) {
				free(p->value);
				p->value = v;
			}
			return;
		}
	}
	struct wm_view_prop *p = calloc(1, sizeof(*p));
	if (!p)
		return;
	p->name = strdup(name);
	p->value = strdup(value);
	if (!p->name || !p->value) {
		free(p->name);
		free(p->value);
		free(p);
		return;
	}
	p->next = view->props;
	view->props = p;
}

void
wm_view_free_props(struct wm_view *view)
{
	while (view->props) {
		struct wm_view_prop *p = view->props;
		view->props = p->next;
		free(p->name);
		free(p->value);
		free(p);
	}
}

void
wm_view_close(struct wm_view *view)
{
	impl_of(view)->close(view);
}

struct wl_client *
wm_view_client(struct wm_view *view)
{
	return impl_of(view)->client(view);
}

pid_t
wm_view_pid(struct wm_view *view)
{
	return impl_of(view)->pid(view);
}

void
wm_view_kill(struct wm_view *view)
{
	/* Wayland: drop the connection. X11 windows share Xwayland's
	 * connection, so kill the owning process instead (like xkill). */
	struct wl_client *client = wm_view_client(view);
	if (client) {
		wl_client_destroy(client);
		return;
	}
	pid_t pid = wm_view_pid(view);
	if (pid > 0)
		kill(pid, SIGKILL);
	else
		wm_view_close(view);
}

struct wm_view *
wm_view_parent(struct wm_view *view)
{
	return impl_of(view)->parent(view);
}

struct wm_view *
wm_view_from_surface(struct wm_server *server, struct wlr_surface *surface)
{
	if (!surface)
		return NULL;
	struct wm_view *v;
	wl_list_for_each(v, &server->views, link) {
		if (wm_view_surface(v) == surface)
			return v;
	}
	return NULL;
}

void
wm_view_move(struct wm_view *view, int x, int y)
{
	view->x = x;
	view->y = y;
	wlr_scene_node_set_position(&view->scene_tree->node, x, y);
	wm_pseudo_update(view);
	if (impl_of(view)->moved)
		impl_of(view)->moved(view);
	/* Its tabs share the frame */
	if (view->tab_group) {
		struct wm_view *tab;
		wl_list_for_each(tab, &view->tab_group->views, tab_link) {
			if (tab == view)
				continue;
			tab->x = x;
			tab->y = y;
			wlr_scene_node_set_position(&tab->scene_tree->node,
				x, y);
		}
	}
	wm_cursor_rebase(view->server);
}

/* --- Geometry helpers --- */

void
wm_view_get_geometry(struct wm_view *view, struct wlr_box *box)
{
	struct wlr_box geo;
	wm_view_content_geometry(view, &geo);
	box->x = view->x;
	box->y = view->y;
	box->width = geo.width;
	box->height = geo.height;
}

/* --- Interactive move/resize --- */

void
wm_view_begin_interactive(struct wm_view *view,
	enum wm_cursor_mode mode, uint32_t edges)
{
	struct wm_server *server = view->server;
	struct wlr_surface *focused =
		server->seat->pointer_state.focused_surface;

	/*
	 * Only the focused view may be interactively moved/resized.
	 * When the pointer is on a decoration (titlebar, handle, grip),
	 * pointer focus is NULL because decorations are scene buffers,
	 * not wl_surfaces. Allow interactive mode in that case.
	 */
	if (focused && wm_view_surface(view) !=
			wlr_surface_get_root_surface(focused)) {
		return;
	}

	/* maxDisableMove, maxDisableResize: as Fluxbox, a maximized or
	 * fullscreen window then can't be moved or resized by hand */
	if ((view->maximized || view->fullscreen) && server->config &&
	    ((mode == WM_CURSOR_MOVE && server->config->max_disable_move) ||
	     (mode == WM_CURSOR_RESIZE &&
	      server->config->max_disable_resize)))
		return;

	server->grabbed_view = view;
	server->cursor_mode = mode;

	/* A hand-made size is not maximized: kept as it is, from here
	 * (Fluxbox's startResizing disables maximization) */
	if (mode == WM_CURSOR_RESIZE)
		wm_view_clear_maximized(view);

	if (mode == WM_CURSOR_MOVE) {
		struct wm_output *head = wm_output_for_view(view);
		struct wlr_box head_box = { 0 };
		if (head)
			wm_output_layout_box(head, &head_box);
		server->grab_head_x = head_box.x;
		server->grab_head_y = head_box.y;
		server->grab_pointer_x = server->cursor->x;
		server->grab_pointer_y = server->cursor->y;
		server->grab_pulled = false;
		server->grab_start_plain = !view->maximized &&
			!view->fullscreen && !view->maximized_vert &&
			!view->maximized_horiz && !view->lhalf &&
			!view->rhalf && !view->tile.active;
		struct wlr_box start_geo;
		wm_view_get_geometry(view, &start_geo);
		server->grab_start = (struct wlr_box){ view->x, view->y,
			start_geo.width, start_geo.height };
		server->grab_x = server->cursor->x - view->x;
		server->grab_y = server->cursor->y - view->y;
		/* Reset grab_geobox so stale resize values don't affect move */
		memset(&server->grab_geobox, 0, sizeof(server->grab_geobox));
	} else if (mode == WM_CURSOR_TABBING) {
		server->grab_x = server->cursor->x - view->x;
		server->grab_y = server->cursor->y - view->y;
		/* Save original position for cancel/restore */
		server->grab_geobox.x = view->x;
		server->grab_geobox.y = view->y;
		server->grab_geobox.width = 0;
		server->grab_geobox.height = 0;
	} else {
		struct wlr_box geo;
		wm_view_content_geometry(view, &geo);

		/* Where the pointer started: process_cursor_resize moves the
		 * dragged edges by how far it has gone since */
		server->grab_x = server->cursor->x;
		server->grab_y = server->cursor->y;

		/* The window as it was: its position (view->x/y, which the
		 * resize sets) and its size */
		server->grab_geobox = (struct wlr_box){
			.x = view->x, .y = view->y,
			.width = geo.width, .height = geo.height,
		};

		server->resize_edges = edges;
	}
	wm_cursor_show_grab(server);
}

/* --- Shared lifecycle (xdg-shell and XWayland) --- */

bool
wm_view_init_common(struct wm_view *view, struct wm_server *server)
{
	view->server = server;

	/* Assign unique view ID for IPC */
	static uint32_t next_view_id = 1;
	view->id = next_view_id++;
	if (next_view_id == 0)
		next_view_id = 1;

	/* Default opacity from config or fully opaque */
	view->focus_alpha = 255;
	view->unfocus_alpha = 255;
	if (server->config) {
		view->focus_alpha = server->config->window_focus_alpha;
		view->unfocus_alpha = server->config->window_unfocus_alpha;
	}

	/* Decorations shown by default */
	view->show_decoration = true;

	/* Default layer: normal */
	view->layer = WM_LAYER_NORMAL;

	/* Initialize tab group link (not in any group yet) */
	wl_list_init(&view->tab_link);

	/* Assign to active workspace (per-output aware) */
	view->workspace = wm_workspace_get_active(server);

	/*
	 * Create scene tree for this view under its workspace's tree.
	 * If workspaces aren't initialized yet, fall back to view_tree.
	 */
	struct wlr_scene_tree *parent = view->workspace ?
		view->workspace->tree : server->view_tree;
	view->scene_tree = wlr_scene_tree_create(parent);
	if (!view->scene_tree)
		return false;

	/* Initially hidden until map */
	wlr_scene_node_set_enabled(&view->scene_tree->node, false);

	/* Back-pointer for wm_view_at lookups */
	view->scene_tree->node.data = view;

	wl_list_insert(&server->views, &view->link);
	return true;
}

/* Position the client surface tree inside the decoration frame */
static void
offset_surface_tree(struct wm_view *view)
{
	int top, bottom, left, right;
	wm_decoration_get_extents(view->decoration,
		&top, &bottom, &left, &right);

	/*
	 * The surface tree is the child of view->scene_tree that isn't
	 * the decoration tree.
	 */
	struct wlr_scene_node *child;
	wl_list_for_each(child, &view->scene_tree->children, link) {
		if (child != &view->decoration->tree->node) {
			wlr_scene_node_set_position(child, left, top);
			break;
		}
	}
}

/* The window's server-side decoration, made once: session.screen0.
 * defaultDeco, which [Deco] overrides at map */
void
wm_view_ensure_decoration(struct wm_view *view)
{
	if (view->decoration || !view->server->style || view->no_decoration)
		return;
	view->decoration = wm_decoration_create(view, view->server->style);
	enum wm_decor_preset preset;
	if (view->decoration && view->server->config &&
	    wm_decor_parse(view->server->config->default_deco, &preset) &&
	    preset != WM_DECOR_NORMAL)
		wm_decoration_set_preset(view->decoration, preset,
			view->server->style);
	/* what the window asked for beats the default */
	if (view->decoration && view->deco_hint != WM_DECOR_NORMAL)
		wm_decoration_set_preset(view->decoration,
			(enum wm_decor_preset)view->deco_hint,
			view->server->style);
	if (view->decoration)
		offset_surface_tree(view);
}

void
wm_view_map_common(struct wm_view *view, bool want_maximized,
	bool want_fullscreen)
{
	/* Mapped again: it was left as it was, to fade out */
	if (view->fullscreen) {
		view->fullscreen = view->fullscreen_shaded = false;
		wm_view_update_fullscreen_frame(view);
	}
	view->mapped = true;
	wm_pseudo_update(view);
	view->app_id_at_map = view->app_id && *view->app_id;
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	view->mapped_ms = (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;

	/* Server-side decorations (made already if it asked to start
	 * maximized) */
	wm_view_ensure_decoration(view);

	/* Apply per-window rules; like Fluxbox, re-read a changed apps file */
	wm_server_check_rules_reload(view->server);
	wm_rules_apply(&view->server->rules, view);

	/* [group]: tab with an open window of the same group */
	struct wm_view *group_peer = wm_rules_find_group(
		&view->server->rules, view, view->server);
	if (group_peer) {
		struct wm_tab_group *tg = group_peer->tab_group ?
			group_peer->tab_group : wm_tab_group_create(group_peer);
		if (tg)
			wm_tab_group_add(tg, view);
	}

	/* AutotabPlacement: a tab of the focused window (BScreen::createWindow) */
	struct wm_view *focused = view->server->focused_view;
	if (!view->tab_group && view->server->config &&
	    view->server->config->placement_policy == WM_PLACEMENT_AUTOTAB &&
	    focused && focused != view && focused->mapped) {
		struct wm_tab_group *tg = focused->tab_group ?
			focused->tab_group : wm_tab_group_create(focused);
		if (tg)
			wm_tab_group_add(tg, view);
	}

	/* Auto-tab placement: group new windows with matching app_id */
	if (!view->tab_group && view->app_id && *view->app_id &&
	    view->server->config &&
	    view->server->config->auto_tab_placement) {
		struct wm_view *peer;
		wl_list_for_each(peer, &view->server->views, link) {
			if (peer == view || !peer->app_id || !peer->mapped)
				continue;
			if (peer->workspace != view->workspace &&
			    !peer->sticky)
				continue;
			if (strcmp(peer->app_id, view->app_id) != 0)
				continue;
			/* Found a matching peer */
			if (peer->tab_group) {
				wm_tab_group_add(peer->tab_group, view);
			} else {
				struct wm_tab_group *tg =
					wm_tab_group_create(peer);
				if (tg)
					wm_tab_group_add(tg, view);
			}
			break;
		}
	}

	/* A new tab takes its group's frame and stays hidden behind the
	 * active tab (focusing it below brings it to the front) */
	bool new_tab = view->tab_group &&
		view->tab_group->active_view != view;

	/* Apply automatic window placement */
	if (!new_tab)
		wm_placement_apply(view->server, view);
	wm_view_move(view, view->x, view->y);
	if (view->pending_head > 0) {
		wm_view_set_head(view, view->pending_head);
		view->pending_head = 0;
	}

	/*
	 * Then the states that fill an output, on the output it was placed
	 * on: from window rules, or asked for by the client before mapping.
	 */
	if (view->refuse_maximize)
		want_maximized = false;
	if (view->refuse_fullscreen)
		want_fullscreen = false;
	if ((want_maximized || view->pending_maximize) && !view->maximized)
		wm_view_toggle_maximize(view);
	if ((want_fullscreen || view->pending_fullscreen) && !view->fullscreen)
		wm_view_toggle_fullscreen(view);
	view->pending_maximize = view->pending_fullscreen = false;

	view->minimized = false;
	if (!new_tab)
		wlr_scene_node_set_enabled(&view->scene_tree->node, true);
	/* [Maximized] {horz|vert} (these need the window shown) */
	if (view->pending_maximize_horiz && !view->maximized_horiz)
		wm_view_maximize_horiz(view);
	if (view->pending_maximize_vert && !view->maximized_vert)
		wm_view_maximize_vert(view);
	view->pending_maximize_horiz = view->pending_maximize_vert = false;

	if (view->pending_minimize) {
		view->pending_minimize = false;
		wm_view_minimize(view);
	} else if (!view->no_focus) {
		/* focusNewWindows, [FocusNewWindow], [FocusProtection] */
		wm_view_focus_new(view);
	}

	/* Broadcast window open event via IPC */
	{
		char esc_app[256], esc_title[256], buf[1024];
		wm_json_escape(esc_app, sizeof(esc_app),
			view->app_id);
		wm_json_escape(esc_title, sizeof(esc_title),
			view->title);
		snprintf(buf, sizeof(buf),
			"{\"event\":\"window_open\","
			"\"id\":%u,"
			"\"app_id\":\"%s\","
			"\"title\":\"%s\"}",
			view->id,
			esc_app, esc_title);
		wm_ipc_broadcast_event(&view->server->ipc,
			WM_IPC_EVENT_WINDOW_OPEN, buf);
	}

	/* Create foreign toplevel handle for taskbar clients */
	wm_foreign_toplevel_handle_create(view);

	/* Taskbar and iconbar entries */
	wm_toolbar_update_iconbar(view->server->toolbar);

	/* Animate fade-in if configured */
	if (view->server->config &&
	    view->server->config->animate_window_map) {
		wm_animation_start(view, WM_ANIM_FADE_IN,
			0, view->focus_alpha,
			view->server->config->animation_duration_ms,
			NULL, NULL);
	}
	/* Under the pointer? It gets enter */
	wm_cursor_rebase(view->server);
}

static void
unmap_fade_done(struct wm_view *view, bool completed, void *data)
{
	(void)completed;
	(void)data;
	if (!view)
		return;
	wlr_scene_node_set_enabled(&view->scene_tree->node, false);
	wm_toolbar_update_iconbar(view->server->toolbar);
}

void
wm_view_unmap_common(struct wm_view *view)
{
	view->mapped = false;
	wm_dialog_view_destroyed(view->server, view);
	wm_tooltip_view_destroyed(view->server, view);
	wm_view_set_urgent(view, false);
	for (int i = 0; i < 64; i++) {
		if (view->server->marks[i].view == view)
			view->server->marks[i].view = NULL;
	}
	/* The pointer's window for MouseOut, the pressed one for the
	 * release: gone */
	struct wm_mouse_state *ms = &view->server->mouse_state;
	if (ms->over_view == view) {
		ms->over_view = NULL;
		ms->over_context = 0;
	}
	if (ms->pressed_view == view) {
		ms->pressed_view = NULL;
		ms->pressed_decor_button = -1;
	}
	/* Uncount it for {N}; [Close] {yes} saves its state */
	wm_rules_release(&view->server->rules, view,
		view->server->config ? view->server->config->apps_file : NULL);
	if (view->server->focus_cycle.restore_minimized == view)
		view->server->focus_cycle.restore_minimized = NULL;
	if (view->server->snap_step.view == view)
		wm_snap_step_forget(view->server);

	/* No tab without a window: the next one takes the frame */
	struct wm_view *heir = view->tab_group ?
		wm_tab_group_remove(view) : NULL;

	/* Cancel any running fade-in animation */
	if (view->animation)
		wm_animation_cancel(view->animation);

	/* Destroy foreign toplevel handle (sends closed to taskbars) */
	wm_foreign_toplevel_handle_destroy(view);

	/* Broadcast window close event via IPC */
	{
		char buf[256];
		snprintf(buf, sizeof(buf),
			"{\"event\":\"window_close\","
			"\"id\":%u}",
			view->id);
		wm_ipc_broadcast_event(&view->server->ipc,
			WM_IPC_EVENT_WINDOW_CLOSE, buf);
	}

	/* If this was the grabbed view, cancel the grab */
	if (view == view->server->grabbed_view) {
		view->server->cursor_mode = WM_CURSOR_PASSTHROUGH;
		view->server->grabbed_view = NULL;
	}

	/* Cancel pending auto-raise if this view was the target */
	if (view == view->server->auto_raise_view) {
		if (view->server->auto_raise_timer)
			wl_event_source_timer_update(
				view->server->auto_raise_timer, 0);
		view->server->auto_raise_view = NULL;
	}

	/* If this was the focused view, focus the next one */
	if (view == view->server->focused_view) {
		if (heir && !heir->minimized && !heir->focus_hidden)
			wm_focus_view(heir, wm_view_surface(heir));
		else
			wm_focus_fallback(view->server, view);
	}

	/* Animate fade-out if configured, otherwise hide immediately */
	if (view->server->config &&
	    view->server->config->animate_window_unmap) {
		int current_alpha = view->focus_alpha;
		wm_animation_start(view, WM_ANIM_FADE_OUT,
			current_alpha, 0,
			view->server->config->animation_duration_ms,
			unmap_fade_done, NULL);
	} else {
		wlr_scene_node_set_enabled(&view->scene_tree->node, false);
		wm_toolbar_update_iconbar(view->server->toolbar);
	}
	/* Mapped again it is a new window: placed, and in none of the states
	 * it had (the client was told of them, and is again) */
	view->maximized = view->maximized_vert = view->maximized_horiz = false;
	view->lhalf = view->rhalf = false;
	view->tile.active = view->snap_return.active = false;
	view->minimized = false;
	view->x = view->y = 0;
	/* What was under it gets the pointer */
	wm_cursor_rebase(view->server);
}

void
wm_view_destroy_common(struct wm_view *view)
{
	if (!view->docked) {
		/* Cancel any running animation before destroying */
		if (view->animation) {
			/* Prevent done callback from using the view
			 * after free */
			struct wm_animation *anim = view->animation;
			anim->done_fn = NULL;
			wm_animation_cancel(anim);
		}

		/* Destroy foreign toplevel handle if still alive */
		wm_foreign_toplevel_handle_destroy(view);

		/* Destroy decorations */
		if (view->decoration) {
			wm_decoration_destroy(view->decoration);
			view->decoration = NULL;
		}

		/* Remove from tab group if grouped */
		if (view->tab_group) {
			wm_tab_group_remove(view);
		}
	}

	wm_view_set_icon(view, NULL, false);
	free(view->tag);
	view->tag = NULL;
	view->capture_source = NULL; /* destroyed with the scene tree */
	if (view == view->server->focused_view)
		view->server->focused_view = NULL;
	if (view == view->server->grabbed_view) {
		view->server->cursor_mode = WM_CURSOR_PASSTHROUGH;
		view->server->grabbed_view = NULL;
	}
	if (view->server->focus_cycle.restore_minimized == view)
		view->server->focus_cycle.restore_minimized = NULL;
	if (view->server->snap_step.view == view)
		wm_snap_step_forget(view->server);
	if (view->server->menu_view == view)
		view->server->menu_view = NULL;

	wl_list_remove(&view->link);

	/* Clear ShowDesktop saved view if this view is being destroyed */
	if (view->server->show_desktop_saved_view == view)
		view->server->show_desktop_saved_view = NULL;

	/* Update toolbar icon bar (view removed from list) */
	if (!view->docked) {
		wm_toolbar_update_iconbar(view->server->toolbar);
	}

	free(view->title);
	free(view->app_id);
	free(view->instance);
	free(view->role);
	view->title = view->app_id = view->instance = view->role = NULL;
	wm_view_free_props(view);

	/* The frame tree (the client's surface tree goes with it) */
	wlr_scene_node_destroy(&view->scene_tree->node);
	view->scene_tree = NULL;
	view->pseudo_tree = NULL;
}

static void
minimize_fade_done(struct wm_view *view, bool completed, void *data)
{
	(void)completed;
	(void)data;
	if (!view)
		return;
	wlr_scene_node_set_enabled(&view->scene_tree->node, false);
	wm_toolbar_update_iconbar(view->server->toolbar);
}

void
wm_view_minimize(struct wm_view *view)
{
	if (view->minimized || !view->scene_tree->node.enabled)
		return; /* already minimized */

	/* Cancel any running animation */
	if (view->animation)
		wm_animation_cancel(view->animation);

	wm_foreign_toplevel_set_minimized(view, true);
	if (impl_of(view)->set_minimized)
		impl_of(view)->set_minimized(view, true);
	view->iconify_seq = ++view->server->focus_seq_counter;
	view->minimized = true;

	if (view == view->server->focused_view)
		wm_focus_fallback(view->server, view);

	/* Animate fade-out on minimize if configured */
	if (view->server->config &&
	    view->server->config->animate_minimize) {
		int current_alpha = view->unfocus_alpha;
		wm_animation_start(view, WM_ANIM_FADE_OUT,
			current_alpha, 0,
			view->server->config->animation_duration_ms,
			minimize_fade_done, NULL);
	} else {
		wlr_scene_node_set_enabled(&view->scene_tree->node, false);
		wm_toolbar_update_iconbar(view->server->toolbar);
	}
	wm_cursor_rebase(view->server);
}

void
wm_view_unminimize(struct wm_view *view)
{
	if (view->animation)
		wm_animation_cancel(view->animation);
	if (impl_of(view)->set_minimized)
		impl_of(view)->set_minimized(view, false);
	deiconify_view(view);
	wm_cursor_rebase(view->server);
}

void
wm_view_set_title(struct wm_view *view, const char *title)
{
	if (view->title_override)
		return;
	if (view->title && title && strcmp(view->title, title) == 0)
		return;
	free(view->title);
	view->title = title ? strdup(title) : NULL;

	/* Re-render decoration to update title text */
	if (view->decoration && view->server->style) {
		wm_decoration_update(view->decoration, view->server->style);
	}

	/* Update foreign toplevel handle */
	wm_foreign_toplevel_update_title(view);

	/* Broadcast title change event via IPC */
	{
		char esc_title[256], buf[512];
		wm_json_escape(esc_title, sizeof(esc_title), view->title);
		snprintf(buf, sizeof(buf),
			"{\"event\":\"window_title\","
			"\"id\":%u,"
			"\"title\":\"%s\"}",
			view->id,
			esc_title);
		wm_ipc_broadcast_event(&view->server->ipc,
			WM_IPC_EVENT_WINDOW_TITLE, buf);
	}

	/* Update toolbar icon bar to reflect title change */
	wm_toolbar_update_iconbar(view->server->toolbar);
}

void
wm_view_set_app_id(struct wm_view *view, const char *app_id)
{
	if (view->app_id && app_id && strcmp(view->app_id, app_id) == 0)
		return;
	free(view->app_id);
	view->app_id = app_id ? strdup(app_id) : NULL;

	/* Update foreign toplevel handle */
	wm_foreign_toplevel_update_app_id(view);
	wm_view_update_icon(view);

	/*
	 * Some clients only set their app_id after mapping. Rules are
	 * matched at map time, so match again the first time a mapped
	 * window gets an app_id.
	 */
	if (view->mapped && !view->app_id_at_map &&
	    view->app_id && *view->app_id) {
		view->app_id_at_map = true;
		wm_rules_apply(&view->server->rules, view);
		wm_view_move(view, view->x, view->y);
	}
	wm_toolbar_update_iconbar(view->server->toolbar);
}

/* --- Icon --- */

void
wm_view_set_icon(struct wm_view *view, cairo_surface_t *icon,
	bool from_client)
{
	if (icon)
		cairo_surface_reference(icon);
	if (view->icon)
		cairo_surface_destroy(view->icon);
	view->icon = icon;
	view->icon_from_client = icon && from_client;
	if (view->mapped)
		wm_toolbar_update_iconbar(view->server->toolbar);
}

void
wm_view_update_icon(struct wm_view *view)
{
	if (view->icon_from_client)
		return;
	cairo_surface_t *icon = wm_icon_for_app_id(view->app_id,
		WM_ICON_SIZE);
	wm_view_set_icon(view, icon, false);
	if (icon)
		cairo_surface_destroy(icon);
}

/* --- Toggle decoration --- */

void wm_view_force_decoration(struct wm_view *view);

void
wm_view_toggle_decoration(struct wm_view *view)
{
	if (!view) {
		return;
	}
	if (!view->decoration) {
		/* one that draws its own: asked for, it gets ours too */
		if (view->no_decoration)
			wm_view_force_decoration(view);
		return;
	}

	view->show_decoration = !view->show_decoration;

	if (view->show_decoration) {
		/* Show decoration and adjust view position for border */
		wlr_scene_node_set_enabled(
			&view->decoration->tree->node, true);

		int top, bottom, left, right;
		wm_decoration_get_extents(view->decoration,
			&top, &bottom, &left, &right);

		/* Offset the client surface tree within the decoration frame */
		struct wlr_scene_node *child;
		wl_list_for_each(child,
			&view->scene_tree->children, link) {
			if (child != &view->decoration->tree->node) {
				wlr_scene_node_set_position(child,
					left, top);
				break;
			}
		}
	} else {
		/* Hide decoration and reset client surface offset */
		wlr_scene_node_set_enabled(
			&view->decoration->tree->node, false);

		/* Move client surface back to origin of scene tree */
		struct wlr_scene_node *child;
		wl_list_for_each(child,
			&view->scene_tree->children, link) {
			if (child != &view->decoration->tree->node) {
				wlr_scene_node_set_position(child, 0, 0);
				break;
			}
		}
	}
}

/*
 * An explicit wish for a frame (a [Deco] rule, ToggleDecor) beats what the
 * window asked for: it gets one, and shown
 */
void
wm_view_force_decoration(struct wm_view *view)
{
	if (!view)
		return;
	view->no_decoration = false;
	if (view->decoration) {
		if (!view->show_decoration)
			wm_view_toggle_decoration(view);
		return;
	}
	wm_view_ensure_decoration(view);
	if (view->decoration && view == view->server->focused_view &&
	    view->server->style)
		wm_decoration_set_focused(view->decoration, true,
			view->server->style);
}

/*
 * A window that draws its own decorations (it asked for client-side ones
 * through xdg-decoration: Electron's frameless windows, Discord's among
 * them) gets none of ours; one that gives that up gets them.  What
 * _MOTIF_WM_HINTS does for an X11 window.  Mostly this is before the map,
 * which only sets the flag; a window already shown has its frame hidden or
 * shown.
 */
void
wm_view_set_client_decorated(struct wm_view *view, bool client_side)
{
	if (!view || view->no_decoration == client_side)
		return;
	view->no_decoration = client_side;

	if (view->decoration) {
		/* shown when it should hide, or hidden when it should show */
		if (view->show_decoration == client_side)
			wm_view_toggle_decoration(view);
	} else if (!client_side && view->mapped) {
		wm_view_ensure_decoration(view);
	}
}

/* --- Activate tab by index --- */

void
wm_view_activate_tab(struct wm_view *view, int index)
{
	if (!view || !view->tab_group || index < 0) {
		return;
	}

	struct wm_tab_group *group = view->tab_group;
	if (index >= group->count) {
		return;
	}

	int i = 0;
	struct wm_view *tab_view;
	wl_list_for_each(tab_view, &group->views, tab_link) {
		if (i == index) {
			wm_tab_group_activate(group, tab_view);
			return;
		}
		i++;
	}
}

/* --- Close all windows on current workspace --- */

void
wm_view_close_all(struct wm_server *server)
{
	struct wm_view *v;
	struct wm_workspace *active = wm_workspace_get_active(server);
	wl_list_for_each(v, &server->views, link) {
		if (v->workspace == active && v->mapped)
			wm_view_close(v);
	}
}
