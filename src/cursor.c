/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * cursor.c - Pointer/cursor input handling
 *
 * Handles mouse events with context-sensitive binding dispatch.
 * Determines click context from decoration hit-testing, looks up
 * mouse bindings, and dispatches actions.
 */

#define _GNU_SOURCE
#include <time.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <strings.h>
#include <linux/input-event-codes.h>
#include <wlr/util/region.h>
#include <wlr/types/wlr_pointer_constraints_v1.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_touch.h>
#include <wlr/types/wlr_pointer_gestures_v1.h>
#include <wlr/types/wlr_relative_pointer_v1.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/interfaces/wlr_buffer.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/util/edges.h>
#include <wlr/util/log.h>
#include <wlr/xcursor.h>
#include <cairo.h>
#include <drm_fourcc.h>

#include "layer_shell.h"
#include "config.h"
#include "cursor.h"
#include "command.h"
#include "cursor_actions.h"
#include "cursor_snap.h"
#include "server.h"
#include "decoration.h"
#include "render.h"
#include "idle.h"
#include "input.h"
#include "input_config.h"
#include "menu.h"
#include "mousebind.h"
#include "output.h"
#include "placement.h"
#include "session_lock.h"
#include "slit.h"
#ifdef WM_HAS_SYSTRAY
#include "systray.h"
#endif
#include "tabgroup.h"
#include "toolbar.h"
#include "util.h"
#include "view.h"
#include "view_geometry.h"
#include "tooltip.h"
#include "workspace.h"

/*
 * Workspace warping as Fluxbox's moveResize: a window dragged within the
 * edge snap threshold of the layout's edge, moving towards it, goes to
 * the workspace offset that way (wrapping), the pointer to the other
 * edge.  An opaque move takes the window along; a wireframe one only
 * changes the workspace and sends it there when it ends.
 */
static bool
warp_workspace(struct wm_server *server, struct wm_view *view)
{
	static struct wm_view *last_view;
	static double last_x, last_y;
	double cx = server->cursor->x, cy = server->cursor->y;
	double moved_x = last_view == view ? cx - last_x : 0;
	double moved_y = last_view == view ? cy - last_y : 0;
	last_view = view;
	last_x = cx;
	last_y = cy;

	struct wm_config *cfg = server->config;
	int count = server->workspace_count;
	if (!cfg || !cfg->workspace_warping || count < 2 ||
	    (moved_x == 0 && moved_y == 0))
		return false;
	struct wlr_box box;
	wlr_output_layout_get_box(server->output_layout, NULL, &box);
	if (wlr_box_empty(&box))
		return false;
	struct wm_workspace *ws = wm_workspace_get_active(server);
	if (!ws)
		return false;

	int pad = cfg->edge_snap_threshold;
	int cur = ws->index, id = cur;
	double to_x = cx, to_y = cy;
	if (moved_x != 0 && cfg->workspace_warping_horizontal) {
		int off = cfg->workspace_warping_horizontal_offset;
		if (cx >= box.x + box.width - pad - 1 && moved_x > 0) {
			id = ((cur + off) % count + count) % count;
			to_x = box.x;
		} else if (cx <= box.x + pad && moved_x < 0) {
			id = ((cur - off) % count + count) % count;
			to_x = box.x + box.width - 1;
		}
	}
	if (moved_y != 0 && cfg->workspace_warping_vertical) {
		int off = cfg->workspace_warping_vertical_offset;
		if (cy >= box.y + box.height - pad - 1 && moved_y > 0) {
			id = ((cur + off) % count + count) % count;
			to_y = box.y;
		} else if (cy <= box.y + pad && moved_y < 0) {
			id = ((cur - off) % count + count) % count;
			to_y = box.y + box.height - 1;
		}
	}
	if (id == cur)
		return false;

	wlr_cursor_warp(server->cursor, NULL, to_x, to_y);
	last_x = server->cursor->x;
	last_y = server->cursor->y;
	if (cfg->opaque_move)
		wm_view_take_to_workspace(server, view, id);
	else
		wm_workspace_switch(server, id);
	return true;
}

static void
process_cursor_move(struct wm_server *server, uint32_t time)
{
	(void)time;
	if (!server->grabbed_view) {
		return;
	}

	struct wm_view *view = server->grabbed_view;

	/*
	 * A maximized window pulled down, more than sideways (a window
	 * thrown to another head goes with it there instead), comes off its
	 * maximize: back to the size it had, under the pointer
	 */
	if (!server->grab_pulled && view->maximized && server->config &&
	    server->config->max_pull_threshold > 0) {
		double dy = server->cursor->y - server->grab_pointer_y;
		double dx = server->cursor->x - server->grab_pointer_x;
		if (dy >= server->config->max_pull_threshold &&
		    dy > fabs(dx)) {
			server->grab_pulled = wm_view_pull_restore(view,
				server->cursor->x, server->cursor->y,
				&server->grab_x, &server->grab_y);
			/* The origin of the grab is the window's own now */
			memset(&server->grab_geobox, 0,
				sizeof(server->grab_geobox));
		}
	}

	double new_x = server->cursor->x - server->grab_x +
		server->grab_geobox.x;
	double new_y = server->cursor->y - server->grab_y +
		server->grab_geobox.y;

	if (warp_workspace(server, view)) {
		new_x = server->cursor->x - server->grab_x +
			server->grab_geobox.x;
		new_y = server->cursor->y - server->grab_y +
			server->grab_geobox.y;
	}

	int snap_x = (int)new_x;
	int snap_y = (int)new_y;
	wm_snap_edges(server, view, &snap_x, &snap_y);

	if (server->config && !server->config->opaque_move) {
		/* Wireframe mode: show outline instead of moving view */
		struct wlr_box geo;
		wm_view_get_geometry(view, &geo);
		wireframe_show(server, snap_x, snap_y,
			geo.width, geo.height);
	} else {
		/* Opaque mode: move the actual view */
		view->x = snap_x;
		view->y = snap_y;
		wlr_scene_node_set_position(&view->scene_tree->node,
			view->x, view->y);
	}

	/* Update position overlay */
	if (server->show_position) {
		char buf[64];
		int pos_x = server->wireframe_active ?
			server->wireframe_x : view->x;
		int pos_y = server->wireframe_active ?
			server->wireframe_y : view->y;
		snprintf(buf, sizeof(buf), "%d, %d", pos_x, pos_y);
		position_overlay_update(server, buf);
	}

	/* Check for window snap zones */
	snap_zone_check(server);
}

static void
process_cursor_resize(struct wm_server *server, uint32_t time)
{
	(void)time;
	if (!server->grabbed_view) {
		return;
	}

	struct wm_view *view = server->grabbed_view;
	double dx = server->cursor->x - server->grab_x;
	double dy = server->cursor->y - server->grab_y;

	int new_x = server->grab_geobox.x;
	int new_y = server->grab_geobox.y;
	int new_w = server->grab_geobox.width;
	int new_h = server->grab_geobox.height;

	if (server->resize_edges & WLR_EDGE_RIGHT) {
		new_w = (int)(server->grab_geobox.width + dx);
	} else if (server->resize_edges & WLR_EDGE_LEFT) {
		new_x = (int)(server->grab_geobox.x + dx);
		new_w = (int)(server->grab_geobox.width - dx);
	}

	if (server->resize_edges & WLR_EDGE_BOTTOM) {
		new_h = (int)(server->grab_geobox.height + dy);
	} else if (server->resize_edges & WLR_EDGE_TOP) {
		new_y = (int)(server->grab_geobox.y + dy);
		new_h = (int)(server->grab_geobox.height - dy);
	}

	/* The client's size hints (FluxboxWindow::fixSize), the edge
	 * across from the one dragged staying where it is */
	struct wm_size_hints hints;
	wm_view_size_hints(view, &hints);
	int fit_w = new_w, fit_h = new_h;
	wm_size_hints_apply(&hints, &fit_w, &fit_h, false);
	if (server->resize_edges & WLR_EDGE_LEFT)
		new_x += new_w - fit_w;
	if (server->resize_edges & WLR_EDGE_TOP)
		new_y += new_h - fit_h;
	new_w = fit_w;
	new_h = fit_h;

	/* edgeResizeSnapThreshold */
	wm_snap_resize(server, view, server->resize_edges, &new_x, &new_y,
		&new_w, &new_h);

	if (new_w < 1) new_w = 1;
	if (new_h < 1) new_h = 1;

	if (server->config && !server->config->opaque_resize) {
		/* Wireframe mode: show outline instead of resizing view */
		wireframe_show(server, new_x, new_y, new_w, new_h);
	} else {
		/* Opaque mode: resize the actual view */
		view->x = new_x;
		view->y = new_y;
		wlr_scene_node_set_position(&view->scene_tree->node,
			new_x, new_y);
		wm_view_set_size(view, new_w, new_h);
	}

	if (server->show_position) {
		char buf[64];
		int disp_w = server->wireframe_active ?
			server->wireframe_w : new_w;
		int disp_h = server->wireframe_active ?
			server->wireframe_h : new_h;
		/* In its increments (FbWinFrame::displaySize) */
		wm_size_hints_display(&hints, disp_w, disp_h, &disp_w,
			&disp_h);
		snprintf(buf, sizeof(buf), "%d x %d", disp_w, disp_h);
		position_overlay_update(server, buf);
	}
}

/*
 * The window a tab dropped at the pointer goes to (FluxboxWindow::attachTo):
 * the window under it, or with tabsAttachArea Titlebar only when on its
 * titlebar; *in_titlebar says whether it was.
 */
static struct wm_view *
tab_drop_target(struct wm_server *server, bool *in_titlebar)
{
	double sx, sy;
	struct wlr_surface *surface = NULL;
	struct wm_view *target = view_at(server, server->cursor->x,
		server->cursor->y, &surface, &sx, &sy);
	*in_titlebar = false;
	if (!target)
		return NULL;
	if (target->decoration) {
		double dx = server->cursor->x - target->x;
		double dy = server->cursor->y - target->y;
		enum wm_decor_region region = wm_decoration_region_at(
			target->decoration, dx, dy);
		*in_titlebar = region == WM_DECOR_REGION_TITLEBAR ||
			region == WM_DECOR_REGION_LABEL ||
			region == WM_DECOR_REGION_BUTTON ||
			wm_decoration_tab_at(target->decoration, dx, dy) >= 0;
	}
	if (server->config && server->config->tabs_attach_titlebar &&
	    !*in_titlebar)
		return NULL;
	return target;
}

static bool
same_frame(struct wm_view *a, struct wm_view *b)
{
	return a == b || (a->tab_group && a->tab_group == b->tab_group);
}

static void
process_cursor_tabbing(struct wm_server *server, uint32_t time)
{
	(void)time;
	if (!server->grabbed_view) {
		return;
	}

	struct wm_view *view = server->grabbed_view;

	/*
	 * An outline is dragged, the window stays (FluxboxWindow::
	 * startTabbing): a tab's size from a tab, the frame's from
	 * elsewhere, where the pointer took it.
	 */
	if (server->grab_geobox.width == 0) {
		int w = 0, h = 0;
		int top = 0, bottom = 0, left = 0, right = 0;
		struct wlr_box geo;
		if (view->decoration &&
		    wm_decoration_tab_at(view->decoration, server->grab_x,
			server->grab_y) >= 0 &&
		    wm_decoration_tab_size(view->decoration, &w, &h)) {
			server->grab_x = w / 2;
			server->grab_y = h / 2;
		} else {
			wm_view_get_geometry(view, &geo);
			if (view->decoration)
				wm_decoration_get_extents(view->decoration,
					&top, &bottom, &left, &right);
			w = geo.width + left + right;
			h = geo.height + top + bottom;
		}
		server->grab_geobox.width = w > 0 ? w : 1;
		server->grab_geobox.height = h > 0 ? h : 1;
	}
	wireframe_show(server, (int)(server->cursor->x - server->grab_x),
		(int)(server->cursor->y - server->grab_y),
		server->grab_geobox.width, server->grab_geobox.height);

	bool in_titlebar;
	struct wm_view *target = tab_drop_target(server, &in_titlebar);
	wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr,
		target && !same_frame(target, view) ? "dnd-link" : "dnd-none");
}

/* Its tab to the one under the pointer in target's frame (moveClientTo) */
static void
move_tab_to_pointer(struct wm_server *server, struct wm_view *target,
	struct wm_view *dragged)
{
	struct wm_tab_group *group = target->tab_group;
	if (!group || !target->decoration || dragged->tab_group != group)
		return;
	int to = wm_decoration_tab_at(target->decoration,
		server->cursor->x - target->x, server->cursor->y - target->y);
	for (int n = 0; to >= 0 && n < group->count; n++) {
		int at = 0;
		struct wm_view *v;
		wl_list_for_each(v, &group->views, tab_link) {
			if (v == dragged)
				break;
			at++;
		}
		if (at == to)
			break;
		if (at < to)
			wm_tab_group_move_right(group, dragged);
		else
			wm_tab_group_move_left(group, dragged);
	}
}

/*
 * The tab dropped (FluxboxWindow::attachTo): into the window there, moved
 * within its own titlebar, or out of its frame to where the outline is.
 */
static void
drop_tab(struct wm_server *server)
{
	struct wm_view *dragged = server->grabbed_view;
	int ox = server->wireframe_x, oy = server->wireframe_y;
	bool moved = server->wireframe_active;
	if (server->wireframe_active)
		wireframe_hide(server);
	if (!dragged || !moved) {
		wlr_log(WLR_DEBUG, "%s", "tab drop: nothing dragged");
		return;
	}

	bool in_titlebar;
	struct wm_view *target = tab_drop_target(server, &in_titlebar);
	wlr_log(WLR_DEBUG, "tab drop at %.0f,%.0f: on %u%s",
		server->cursor->x, server->cursor->y, target ? target->id : 0,
		in_titlebar ? " (titlebar)" : "");
	if (target && !same_frame(target, dragged)) {
		if (!target->tab_group)
			wm_tab_group_create(target);
		if (target->tab_group) {
			wm_tab_group_add(target->tab_group, dragged);
			move_tab_to_pointer(server, target, dragged);
		}
	} else if (!target || !in_titlebar) {
		if (dragged->tab_group && dragged->tab_group->count > 1)
			wm_tab_group_remove(dragged);
		dragged->x = ox;
		dragged->y = oy;
		wlr_scene_node_set_position(&dragged->scene_tree->node,
			dragged->x, dragged->y);
	} else {
		move_tab_to_pointer(server, target, dragged);
	}
}

/*
 * Cancel any pending auto-raise timer.
 */
static void
cancel_auto_raise(struct wm_server *server)
{
	if (server->auto_raise_timer) {
		wl_event_source_timer_update(server->auto_raise_timer, 0);
	}
	server->auto_raise_view = NULL;
}

/*
 * Timer callback: raise the view that was pending auto-raise,
 * but only if it's still the focused view.
 */
static int
auto_raise_timer_callback(void *data)
{
	struct wm_server *server = data;
	struct wm_view *view = server->auto_raise_view;
	server->auto_raise_view = NULL;

	if (view && view == server->focused_view) {
		wm_view_raise(view);
	}
	return 0;
}

/*
 * Schedule or perform an auto-raise for the given view.
 * Uses the configured delay; if 0, raises immediately.
 */
static void
schedule_auto_raise(struct wm_server *server, struct wm_view *view)
{
	if (!server->config || !server->config->raise_on_focus) {
		return;
	}

	int delay = server->config->auto_raise_delay_ms;

	if (delay <= 0) {
		wm_view_raise(view);
		return;
	}

	/* Create the timer lazily on first use */
	if (!server->auto_raise_timer) {
		server->auto_raise_timer = wl_event_loop_add_timer(
			server->wl_event_loop, auto_raise_timer_callback,
			server);
		if (!server->auto_raise_timer) {
			/* Fallback: raise immediately */
			wm_view_raise(view);
			return;
		}
	}

	server->auto_raise_view = view;
	wl_event_source_timer_update(server->auto_raise_timer, delay);
}

/* Where a surface's top left is on screen, from the scene */
struct surface_origin_find {
	struct wlr_surface *surface;
	int x, y;
	bool found;
};

static void
surface_origin_iter(struct wlr_scene_buffer *buffer, int sx, int sy,
	void *data)
{
	struct surface_origin_find *f = data;
	struct wlr_scene_surface *ss =
		wlr_scene_surface_try_from_buffer(buffer);
	if (!f->found && ss && ss->surface == f->surface) {
		f->x = sx;
		f->y = sy;
		f->found = true;
	}
}

static bool
surface_origin(struct wm_server *server, struct wlr_surface *surface,
	double *x, double *y)
{
	struct surface_origin_find f = { .surface = surface };
	if (surface)
		wlr_scene_node_for_each_buffer(&server->scene->tree.node,
			surface_origin_iter, &f);
	*x = f.x;
	*y = f.y;
	return f.found;
}

/* --- The cursor's image --- */

/*
 * Over a frame, the desktop or the toolbar the cursor is ours: a corner
 * on the grips (FbWinFrame's lowerLeftAngleCursor), else the arrow. A
 * surface sets its own once it has the pointer; until then, the arrow
 * rather than the grip it came from.
 */
static void
show_cursor_over(struct wm_server *server, struct wm_view *view,
	struct wlr_surface *surface)
{
	const char *name = "default";
	if (surface) {
		if (server->seat->pointer_state.focused_surface)
			return;
	} else if (view && view->decoration) {
		enum wm_decor_region region = wm_decoration_region_at(
			view->decoration, server->cursor->x - view->x,
			server->cursor->y - view->y);
		if (region == WM_DECOR_REGION_GRIP_LEFT)
			name = "sw-resize";
		else if (region == WM_DECOR_REGION_GRIP_RIGHT)
			name = "se-resize";
	}
	wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr, name);
}

void
wm_cursor_show_grab(struct wm_server *server)
{
	/* Four arrows (Fluxbox's XC_fleur): "move" is an arrow in many
	 * themes */
	if (server->cursor_mode == WM_CURSOR_MOVE)
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr,
			"all-scroll");
	else if (server->cursor_mode == WM_CURSOR_RESIZE)
		wlr_cursor_set_xcursor(server->cursor, server->cursor_mgr,
			wlr_xcursor_get_resize_name(server->resize_edges));
}

/*
 * A move, resize or tab drag is over: the cursor goes back to what is
 * under it. A client only sets its own when the pointer enters, so it
 * enters again.
 */
static void
grab_ended(struct wm_server *server)
{
	if (server->seat->pointer_state.button_count > 0)
		return;
	wlr_seat_pointer_clear_focus(server->seat);
	wm_cursor_rebase(server);
}

static void
process_cursor_motion(struct wm_server *server, uint32_t time)
{
	/* Update drag icon position if a drag is active */
	if (server->drag_icon_tree) {
		wlr_scene_node_set_position(
			&server->drag_icon_tree->node,
			(int)server->cursor->x,
			(int)server->cursor->y);
	}

	/*
	 * When locked, don't interact with normal views. Lock surfaces
	 * (e.g. gtklock's buttons) still get pointer input.
	 */
	if (wm_session_is_locked(server)) {
		double sx, sy;
		struct wlr_surface *ls = wm_session_lock_surface_at(server,
			server->cursor->x, server->cursor->y, &sx, &sy);
		if (ls) {
			wlr_seat_pointer_notify_enter(server->seat, ls, sx, sy);
			wlr_seat_pointer_notify_motion(server->seat, time,
				sx, sy);
		} else {
			wlr_seat_pointer_clear_focus(server->seat);
		}
		return;
	}

	if (server->cursor_mode == WM_CURSOR_MOVE) {
		process_cursor_move(server, time);
		return;
	}
	if (server->cursor_mode == WM_CURSOR_RESIZE) {
		process_cursor_resize(server, time);
		return;
	}
	if (server->cursor_mode == WM_CURSOR_TABBING) {
		process_cursor_tabbing(server, time);
		return;
	}

	/* Notify toolbar and slit of pointer motion for auto-hide */
	wm_toolbar_notify_pointer_motion(server->toolbar,
		server->cursor->x, server->cursor->y);
	wm_slit_notify_pointer_motion(server->slit,
		server->cursor->x, server->cursor->y);

	/* Dispatch motion to any open menus */
	if (wm_menu_handle_motion(server, server->cursor->x,
		server->cursor->y)) {
		return;
	}

	/* Check for drag (Move) mouse bindings */
	struct wm_mouse_state *ms = &server->mouse_state;
	if (ms->button_pressed) {
		double dx = server->cursor->x - ms->press_x;
		double dy = server->cursor->y - ms->press_y;
		double dist = sqrt(dx * dx + dy * dy);

		/* session.ignoreBorder: no drags from the border
		 * (FluxboxWindow::motionNotifyEvent) */
		bool ignored = server->config &&
			server->config->ignore_border &&
			(ms->press_context & WM_MOUSE_CTX_WINDOW_BORDER);
		if (dist > WM_CLICK_MOVE_THRESHOLD && !ignored) {
			/* A drag: Move bindings of where it started */
			struct wm_view *view = ms->pressed_view;
			uint32_t mods = get_keyboard_modifiers(server);

			struct wm_mousebind *bind = mousebind_find(
				&server->mousebindings, ms->press_context,
				WM_MOUSE_MOVE, ms->pressed_button, mods);
			if (bind) {
				execute_mousebind(server, bind, view);
				/* Clear pressed state to avoid re-triggering */
				ms->button_pressed = false;
				return;
			}
		}
	}

	/*
	 * A button held since a press on a surface: it keeps the pointer
	 * (the implicit grab -- a text selection dragged past its edge),
	 * unless a drag and drop is choosing where it goes
	 */
	struct wlr_seat_pointer_state *ps = &server->seat->pointer_state;
	double ox, oy;
	if (ps->button_count > 0 && ps->focused_surface &&
	    !server->seat->drag &&
	    surface_origin(server, ps->focused_surface, &ox, &oy)) {
		wlr_seat_pointer_notify_motion(server->seat, time,
			server->cursor->x - ox, server->cursor->y - oy);
		return;
	}

	/* Default: passthrough - find the surface under cursor */
	double sx, sy;
	struct wlr_surface *surface = NULL;
	struct wm_view *view = view_at(server,
		server->cursor->x, server->cursor->y, &surface, &sx, &sy);

	update_pointer_crossing(server, view);
	wm_tooltip_update(server);
	/* A MouseOver command may have closed or moved it */
	if (view && server->mouse_state.over_view != view)
		view = view_at(server, server->cursor->x, server->cursor->y,
			&surface, &sx, &sy);

	if (!view) {
		/* Pointer moved to empty space — cancel auto-raise */
		cancel_auto_raise(server);
	}

	/* Focus-follows-mouse: focus the view under the pointer */
	if (server->config &&
	    server->config->focus_policy != WM_FOCUS_CLICK &&
	    server->cursor_mode == WM_CURSOR_PASSTHROUGH) {
		if (view && view != server->focused_view) {
			wm_focus_update_for_cursor(server,
				server->cursor->x, server->cursor->y);
			schedule_auto_raise(server, view);
		} else if (!view && server->focused_view) {
			/*
			 * Strict mouse focus: unfocus when pointer moves
			 * to empty desktop area.
			 */
			if (server->config->focus_policy ==
			    WM_FOCUS_STRICT_MOUSE) {
				wm_unfocus_current(server);
			}
			cancel_auto_raise(server);
		}
	}

	/* MouseTabFocus: hover over a tab to activate it */
	if (view && view->decoration && view->tab_group &&
	    view->tab_group->count > 1 &&
	    server->config && server->config->tab_focus_model == 1) {
		double dx = server->cursor->x - view->x;
		double dy = server->cursor->y - view->y;
		int tab_idx = wm_decoration_tab_at(view->decoration, dx, dy);
		if (tab_idx >= 0) {
			int i = 0;
			struct wm_view *tab_view;
			wl_list_for_each(tab_view, &view->tab_group->views,
					tab_link) {
				if (i == tab_idx) {
					if (tab_view !=
					    view->tab_group->active_view) {
						wm_tab_group_activate(
							view->tab_group,
							tab_view);
					}
					break;
				}
				i++;
			}
		}
	}

	show_cursor_over(server, view, surface);
	if (surface) {
		wlr_seat_pointer_notify_enter(server->seat,
			surface, sx, sy);
		wlr_seat_pointer_notify_motion(server->seat,
			time, sx, sy);
	} else {
		wlr_seat_pointer_clear_focus(server->seat);
	}
}

static void
rebase_now(void *data)
{
	struct wm_server *server = data;
	server->cursor_rebase_idle = NULL;

	/* Not mid-drag, nor with a button held (the implicit grab keeps
	 * its surface), nor where motion has its own rules */
	if (!server->cursor || !server->seat ||
	    server->cursor_mode != WM_CURSOR_PASSTHROUGH ||
	    server->seat->pointer_state.button_count > 0 ||
	    wm_session_is_locked(server))
		return;

	double sx, sy;
	struct wlr_surface *surface = NULL;
	struct wm_view *view = view_at(server, server->cursor->x,
		server->cursor->y, &surface,
		&sx, &sy);
	show_cursor_over(server, view, surface);
	struct wlr_seat_pointer_state *ps = &server->seat->pointer_state;
	if (surface == ps->focused_surface &&
	    (!surface || (sx == ps->sx && sy == ps->sy)))
		return;		/* nothing changed under it */

	if (surface) {
		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		wlr_seat_pointer_notify_enter(server->seat, surface, sx, sy);
		wlr_seat_pointer_notify_motion(server->seat,
			(uint32_t)(now.tv_sec * 1000 + now.tv_nsec / 1000000),
			sx, sy);
	} else {
		wlr_seat_pointer_clear_focus(server->seat);
	}
	/* Clients take pointer events a frame at a time */
	wlr_seat_pointer_notify_frame(server->seat);
}

/* Once the scene has settled (subsurfaces move after the commit that
 * moves them), before anything goes out to clients */
void
wm_cursor_rebase(struct wm_server *server)
{
	if (!server->cursor_rebase_idle && server->wl_event_loop)
		server->cursor_rebase_idle = wl_event_loop_add_idle(
			server->wl_event_loop, rebase_now, server);
}

static void process_cursor_button(struct wm_server *server,
	struct wlr_pointer_button_event *event);

/* The press kept by hold_tap() was a click: it goes on its way */
static void
held_press_idle(void *data)
{
	struct wm_server *server = data;
	server->held_tap.idle = NULL;
	struct wlr_pointer_button_event press = server->held_tap.press;
	process_cursor_button(server, &press);
	wlr_seat_pointer_notify_frame(server->seat);
}

static void
release_held_press(struct wm_server *server)
{
	if (!server->held_tap.idle)
		return;
	wl_event_source_remove(server->held_tap.idle);
	held_press_idle(server);
}

/*
 * Leave out the taps that tapFingers doesn't list. Whether a press is of a
 * tap shows only by its release coming along with it, so a press that may
 * be is kept until the events that are there have been handled: no time
 * that can be noticed. Returns true if the event is dealt with.
 */
static bool
hold_tap(struct wm_server *server, struct wlr_pointer_button_event *event)
{
	if (event->state == WL_POINTER_BUTTON_STATE_RELEASED &&
	    server->held_tap.idle &&
	    server->held_tap.press.pointer == event->pointer &&
	    server->held_tap.press.button == event->button) {
		struct timespec ts;
		clock_gettime(CLOCK_MONOTONIC, &ts);
		uint32_t now = (uint32_t)((uint64_t)ts.tv_sec * 1000 +
			(uint64_t)ts.tv_nsec / 1000000);
		if (wm_input_is_tap(server->held_tap.fingers,
				server->held_tap.press.time_msec,
				event->time_msec, now)) {
			wl_event_source_remove(server->held_tap.idle);
			server->held_tap.idle = NULL;
			return true;
		}
	}
	release_held_press(server);

	if (event->state != WL_POINTER_BUTTON_STATE_PRESSED ||
	    !event->pointer || !server->wl_event_loop)
		return false;
	int fingers = wm_input_tap_dropped(server, &event->pointer->base,
		event->button);
	if (fingers == 0)
		return false;
	server->held_tap.idle = wl_event_loop_add_idle(server->wl_event_loop,
		held_press_idle, server);
	if (!server->held_tap.idle)
		return false;
	server->held_tap.fingers = fingers;
	server->held_tap.press = *event;
	return true;
}

static void
handle_cursor_motion(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_motion);
	struct wlr_pointer_motion_event *event = data;

	release_held_press(server);
	wm_idle_notify_activity(server);

	/* Pointer constraints of the surface under it: locked stays put,
	 * confined stays in its region (relative motion still goes out) */
	double dx = event->delta_x, dy = event->delta_y;
	struct wlr_pointer_constraint_v1 *constraint =
		server->active_constraint;
	bool locked = false;
	if (constraint && server->seat->pointer_state.focused_surface ==
	    constraint->surface) {
		if (constraint->type == WLR_POINTER_CONSTRAINT_V1_LOCKED) {
			dx = dy = 0;
			locked = true;
		} else {
			double sx = server->seat->pointer_state.sx;
			double sy = server->seat->pointer_state.sy;
			double cx, cy;
			/* Its region comes with the surface's next commit:
			 * till then, the surface's input region */
			const pixman_region32_t *region =
				pixman_region32_not_empty(&constraint->region) ?
				&constraint->region :
				&constraint->surface->input_region;
			if (wlr_region_confine(region, sx, sy, sx + dx,
			    sy + dy, &cx, &cy)) {
				dx = cx - sx;
				dy = cy - sy;
			}
		}
	}
	wlr_cursor_move(server->cursor, &event->pointer->base, dx, dy);

	/* Forward relative motion for games/3D apps */
	if (server->relative_pointer_mgr) {
		wlr_relative_pointer_manager_v1_send_relative_motion(
			server->relative_pointer_mgr, server->seat,
			(uint64_t)event->time_msec * 1000,
			event->delta_x, event->delta_y,
			event->unaccel_dx, event->unaccel_dy);
	}

	if (!locked)
		process_cursor_motion(server, event->time_msec);
}

static void
handle_cursor_motion_absolute(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_motion_absolute);
	struct wlr_pointer_motion_absolute_event *event = data;

	release_held_press(server);
	wm_idle_notify_activity(server);
	wlr_cursor_warp_absolute(server->cursor, &event->pointer->base,
		event->x, event->y);
	process_cursor_motion(server, event->time_msec);
}

/* The mouse contexts at the cursor: the toolbar's, or a window's... */
static uint32_t
pointer_context(struct wm_server *server, struct wm_view **view)
{
	if (wm_pointer_on_toolbar(server, server->cursor->x,
	    server->cursor->y)) {
		*view = NULL;
		return WM_MOUSE_CTX_TOOLBAR;
	}
	return get_cursor_context(server, view);
}

/*
 * A titlebar button's own action (WinButton): close, iconify, shade and
 * stick on the left button; maximize fully, vertically or horizontally
 * on the left, middle or right one.
 */
static void
decor_button_action(struct wm_server *server, struct wm_view *view,
	enum wm_button_type type, uint32_t button)
{
	enum wm_action action = WM_ACTION_NOP;
	switch (type) {
	case WM_BUTTON_CLOSE:
		action = button == BTN_LEFT ? WM_ACTION_CLOSE : WM_ACTION_NOP;
		break;
	case WM_BUTTON_MAXIMIZE:
		action = button == BTN_LEFT ? WM_ACTION_MAXIMIZE :
			button == BTN_MIDDLE ? WM_ACTION_MAXIMIZE_VERT :
			button == BTN_RIGHT ? WM_ACTION_MAXIMIZE_HORIZ :
			WM_ACTION_NOP;
		break;
	case WM_BUTTON_ICONIFY:
		action = button == BTN_LEFT ? WM_ACTION_MINIMIZE : WM_ACTION_NOP;
		break;
	case WM_BUTTON_SHADE:
		action = button == BTN_LEFT ? WM_ACTION_SHADE : WM_ACTION_NOP;
		break;
	case WM_BUTTON_STICK:
		action = button == BTN_LEFT ? WM_ACTION_STICK : WM_ACTION_NOP;
		break;
	case WM_BUTTON_MENUICON:
		action = button == BTN_LEFT ? WM_ACTION_WINDOW_MENU :
			WM_ACTION_NOP;
		break;
	case WM_BUTTON_LHALF:
	case WM_BUTTON_RHALF:
		/* Fluxbox's own commands for them (Window.cc) */
		if (button == BTN_LEFT) {
			struct wm_command *cmd = wm_command_parse(
				type == WM_BUTTON_LHALF ?
				"MacroCmd {MoveTo 0 0} {ResizeTo 50% 100%}" :
				"MacroCmd {MoveTo 50% 0} {ResizeTo 50% 100%}");
			if (cmd) {
				wm_command_execute(server, cmd, view);
				wm_command_destroy(cmd);
			}
		}
		break;
	}
	if (action != WM_ACTION_NOP)
		execute_mouse_action(server, action, NULL, view);
}

/*
 * A press and release in one place: Click bindings, or on a titlebar
 * button pressed and released over, OnWinButton/OnMinButton/OnMaxButton
 * Click bindings and otherwise the button's own action.
 */
static void
handle_click(struct wm_server *server, uint32_t button)
{
	struct wm_mouse_state *ms = &server->mouse_state;
	struct wm_view *view = NULL;
	uint32_t ctx = pointer_context(server, &view);
	uint32_t mods = get_keyboard_modifiers(server);

	if (ms->pressed_decor_button >= 0) {
		int type = ms->pressed_decor_button;
		ms->pressed_decor_button = -1;
		struct wm_decor_button *btn = view && view->decoration &&
			view == ms->pressed_view ? wm_decoration_button_at(
			view->decoration, server->cursor->x - view->x,
			server->cursor->y - view->y) : NULL;
		if (btn && (int)btn->type == type) {
			ctx = type == WM_BUTTON_ICONIFY ? WM_MOUSE_CTX_MINBUTTON :
				type == WM_BUTTON_MAXIMIZE ?
				WM_MOUSE_CTX_MAXBUTTON : WM_MOUSE_CTX_WINBUTTON;
			struct wm_mousebind *bind = mousebind_find(
				&server->mousebindings, ctx, WM_MOUSE_CLICK,
				button, mods);
			if (bind)
				execute_mousebind(server, bind, view);
			else
				decor_button_action(server, view, btn->type,
					button);
		}
		return;		/* let go elsewhere: nothing */
	}

	struct wm_mousebind *bind = mousebind_find(&server->mousebindings,
		ctx, WM_MOUSE_CLICK, button, mods);
	if (bind)
		execute_mousebind(server, bind, view);
}

static void
handle_cursor_button(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_button);
	if (!hold_tap(server, data))
		process_cursor_button(server, data);
}

static void
dispatch_button(struct wm_server *server,
	struct wlr_pointer_button_event *event)
{
	struct wm_mouse_state *ms = &server->mouse_state;

	wm_idle_notify_activity(server);

	/* When locked, buttons only reach the lock surface (if focused) */
	if (wm_session_is_locked(server)) {
		wlr_seat_pointer_notify_button(server->seat,
			event->time_msec, event->button, event->state);
		return;
	}

	/* A layer surface that takes the keyboard on a click */
	if (event->state == WL_POINTER_BUTTON_STATE_PRESSED)
		wm_layer_shell_focus_on_click(server,
			server->seat->pointer_state.focused_surface);

	if (event->state == WL_POINTER_BUTTON_STATE_RELEASED) {
		/* A titlebar button shows window.button.pressed while held */
		if (ms->pressed_decor_button >= 0 && ms->pressed_view &&
		    ms->pressed_view->decoration)
			wm_decoration_set_pressed(ms->pressed_view->decoration,
				NULL, server->style);

		/* An arrow button of the toolbar acts on release */
		if (wm_pointer_on_toolbar(server, server->cursor->x,
				server->cursor->y) &&
		    wm_toolbar_handle_release(server->toolbar,
				server->cursor->x, server->cursor->y,
				event->button)) {
			ms->button_pressed = false;
			wlr_seat_pointer_notify_button(server->seat,
				event->time_msec, event->button,
				event->state);
			return;
		}

		/* Dispatch button release to any open menus */
		if (wm_menu_handle_button(server, server->cursor->x,
			server->cursor->y, event->button, false)) {
			wlr_seat_pointer_notify_button(server->seat,
				event->time_msec, event->button,
				event->state);
			return;
		}

		/* Check for Click binding (press+release without significant move) */
		if (ms->button_pressed &&
		    ms->pressed_button == event->button) {
			double dx = server->cursor->x - ms->press_x;
			double dy = server->cursor->y - ms->press_y;
			double dist = sqrt(dx * dx + dy * dy);

			/* On a titlebar button what counts is where it is
			 * let go (FbTk::Button), not how far the pointer
			 * went: a clickpad's moves as it is pressed */
			if (dist <= WM_CLICK_MOVE_THRESHOLD ||
			    ms->pressed_decor_button >= 0)
				handle_click(server, event->button);
			ms->button_pressed = false;
			ms->pressed_view = NULL;
		}

		/* End any interactive mode on button release */
		if (server->cursor_mode != WM_CURSOR_PASSTHROUGH) {
			/* Handle tab drop for tabbing mode */
			if (server->cursor_mode == WM_CURSOR_TABBING &&
			    server->grabbed_view) {
				drop_tab(server);
				server->cursor_mode =
					WM_CURSOR_PASSTHROUGH;
				server->grabbed_view = NULL;
				wlr_seat_pointer_notify_button(
					server->seat,
					event->time_msec,
					event->button,
					event->state);
				return;
			}

			/* Apply snap zone geometry if snapping is active */
			if (server->cursor_mode == WM_CURSOR_MOVE &&
			    server->snap_zone != WM_SNAP_ZONE_NONE &&
			    server->grabbed_view) {
				struct wm_view *sv =
					server->grabbed_view;
				struct wlr_box sb =
					server->snap_preview_box;

				/* What it is restored to: what it was before
				 * the drag began (not where the drag took it,
				 * at an edge), or, if it was snapped or
				 * maximized already, what it was restored to */
				if (server->grab_start_plain)
					sv->saved_geometry = server->grab_start;
				struct wlr_box prev_saved = sv->saved_geometry;

				/* Every zone but the top edge is a cell of the
				 * head, as the layout picker's are */
				static const int zone_cells[][4] = {
					[WM_SNAP_ZONE_LEFT_HALF] =
						{ 0, 0, 500, 1000 },
					[WM_SNAP_ZONE_RIGHT_HALF] =
						{ 500, 0, 500, 1000 },
					[WM_SNAP_ZONE_BOTTOM_HALF] =
						{ 0, 500, 1000, 500 },
					[WM_SNAP_ZONE_TOPLEFT] =
						{ 0, 0, 500, 500 },
					[WM_SNAP_ZONE_TOPRIGHT] =
						{ 500, 0, 500, 500 },
					[WM_SNAP_ZONE_BOTTOMLEFT] =
						{ 0, 500, 500, 500 },
					[WM_SNAP_ZONE_BOTTOMRIGHT] =
						{ 500, 500, 500, 500 },
				};
				wm_view_clear_maximized(sv);
				if (server->snap_zone == WM_SNAP_ZONE_MAXIMIZE) {
					wm_view_snap_maximize(sv, &sb,
						&prev_saved,
						server->grab_head_x,
						server->grab_head_y);
				} else {
					wm_view_snap_tile(sv,
						&server->snap_picker_usable,
						server->snap_zone ==
						WM_SNAP_ZONE_TILE ?
						server->snap_tile :
						zone_cells[server->snap_zone],
						&prev_saved,
						server->grab_head_x,
						server->grab_head_y);
				}

				snap_preview_destroy(server);
				if (server->wireframe_active)
					wireframe_hide(server);
				server->cursor_mode =
					WM_CURSOR_PASSTHROUGH;
				server->grabbed_view = NULL;
				position_overlay_destroy(server);

				wlr_seat_pointer_notify_button(
					server->seat,
					event->time_msec,
					event->button,
					event->state);
				return;
			}

			/* Clean up snap preview if no zone matched */
			snap_preview_destroy(server);

			/* Apply wireframe geometry if active */
			if (server->wireframe_active &&
			    server->grabbed_view) {
				struct wm_view *wf_view =
					server->grabbed_view;
				if (server->cursor_mode == WM_CURSOR_MOVE) {
					wf_view->x = server->wireframe_x;
					wf_view->y = server->wireframe_y;
					wlr_scene_node_set_position(
						&wf_view->scene_tree->node,
						wf_view->x, wf_view->y);
					/* Warped while moving: it goes where
					 * the pointer went (stopMoving) */
					struct wm_workspace *now =
						wm_workspace_get_active(server);
					if (now && !wf_view->sticky &&
					    wf_view->workspace != now) {
						wm_view_send_to_workspace(server,
							wf_view, now->index);
						wm_focus_view(wf_view, NULL);
					}
				} else if (server->cursor_mode ==
					   WM_CURSOR_RESIZE) {
					wf_view->x = server->wireframe_x;
					wf_view->y = server->wireframe_y;
					wlr_scene_node_set_position(
						&wf_view->scene_tree->node,
						wf_view->x, wf_view->y);
					wm_view_set_size(wf_view, server->wireframe_w,
						server->wireframe_h);
				}
				wireframe_hide(server);
			}
			/* A window in a maximize state moved by hand goes
			 * with it to the head it was dropped on */
			if (server->cursor_mode == WM_CURSOR_MOVE &&
			    server->grabbed_view)
				wm_view_settle_on_head(server->grabbed_view,
					server->grab_head_x, server->grab_head_y);
			server->cursor_mode = WM_CURSOR_PASSTHROUGH;
			server->grabbed_view = NULL;
			position_overlay_destroy(server);
		}

		/* A press a binding took doesn't reach the client: nor its release */
		if (ms->press_consumed) {
			ms->press_consumed = false;
			return;
		}
		wlr_seat_pointer_notify_button(server->seat,
			event->time_msec, event->button, event->state);
		return;
	}

	/* --- Button pressed --- */

	/* Dispatch button press to any open menus */
	if (wm_menu_handle_button(server, server->cursor->x,
		server->cursor->y, event->button, true)) {
		wlr_seat_pointer_notify_button(server->seat,
			event->time_msec, event->button, event->state);
		return;
	}

#ifdef WM_HAS_SYSTRAY
	/* A click on a tray icon, wherever the systemtray tool is */
	if (server->systray && wm_pointer_on_toolbar(server,
		server->cursor->x, server->cursor->y)) {
		if (wm_systray_handle_click(server->systray,
			server->cursor->x - server->systray->x,
			server->cursor->y - server->systray->y,
			event->button)) {
			wlr_seat_pointer_notify_button(
				server->seat,
				event->time_msec,
				event->button,
				event->state);
			return;
		}
	}
#endif

	/* Where it happened, for Fluxbox's contexts */
	struct wm_view *view = NULL;
	uint32_t ctx = pointer_context(server, &view);
	uint32_t mods = get_keyboard_modifiers(server);

	/* Track press state for click/move detection */
	ms->button_pressed = true;
	ms->pressed_button = event->button;
	ms->press_x = server->cursor->x;
	ms->press_y = server->cursor->y;
	ms->press_context = ctx;
	ms->pressed_view = view;
	ms->press_consumed = false;
	ms->pressed_decor_button = -1;

	/* Check for double click */
	bool is_double = false;
	uint32_t dclick_ms = WM_DOUBLE_CLICK_MS;
	if (server->config)
		dclick_ms = (uint32_t)server->config->double_click_interval;
	if (event->button == ms->last_button &&
	    (event->time_msec - ms->last_time_msec) < dclick_ms) {
		is_double = true;
	}
	ms->last_button = event->button;
	ms->last_time_msec = event->time_msec;

	/*
	 * Bindings first (Keys::doAction): a double click tries Double
	 * bindings, then the single ones. A press a binding takes, or that
	 * starts a Move binding, isn't passed to the client.
	 */
	struct wm_mousebind *bind = NULL;
	if (is_double)
		bind = mousebind_find(&server->mousebindings, ctx,
			WM_MOUSE_DOUBLE, event->button, mods);
	if (!bind)
		bind = mousebind_find(&server->mousebindings, ctx,
			WM_MOUSE_PRESS, event->button, mods);
	if (bind) {
		execute_mousebind(server, bind, view);
		ms->press_consumed = true;
		return;
	}
	if (mousebind_has_move(&server->mousebindings, ctx, event->button,
	    mods)) {
		ms->press_consumed = true;
		return;
	}

	/* Slit::buttonPressEvent: the right button opens its menu */
	if ((ctx & WM_MOUSE_CTX_SLIT) && event->button == BTN_RIGHT) {
		wm_menu_show_slit_menu(server, (int)server->cursor->x,
			(int)server->cursor->y);
		ms->press_consumed = true;
		return;
	}

	/* The toolbar's own tools */
	if (ctx & WM_MOUSE_CTX_TOOLBAR) {
		wm_toolbar_handle_button(server->toolbar, server->cursor->x,
			server->cursor->y, event->button);
		return;
	}

	/* A titlebar button acts when it is released over (handle_click) */
	if (view && view->decoration) {
		struct wm_decor_button *btn = wm_decoration_button_at(
			view->decoration, server->cursor->x - view->x,
			server->cursor->y - view->y);
		if (btn) {
			ms->pressed_decor_button = (int)btn->type;
			wm_decoration_set_pressed(view->decoration, btn,
				server->style);
		}
	}

	/* No binding: focus, and raise unless clickRaises is off */
	if (view) {
		server->focus_user_initiated = true;
		wm_focus_view(view, NULL);
		bool on_client = ctx == WM_MOUSE_CTX_WINDOW;
		if (!on_client || !server->config ||
		    server->config->click_raises)
			wm_view_raise(view);
	}

	wlr_seat_pointer_notify_button(server->seat,
		event->time_msec, event->button, event->state);
}

static void
process_cursor_button(struct wm_server *server,
	struct wlr_pointer_button_event *event)
{
	bool grabbed = server->cursor_mode != WM_CURSOR_PASSTHROUGH;
	dispatch_button(server, event);
	if (grabbed && server->cursor_mode == WM_CURSOR_PASSTHROUGH)
		grab_ended(server);
}

/*
 * Touch input handlers.
 * The cursor aggregates touch events from all touch devices and maps
 * coordinates via the output layout. We forward them to the seat.
 */
static void
handle_cursor_touch_down(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_touch_down);
	struct wlr_touch_down_event *event = data;

	wm_idle_notify_activity(server);

	double lx, ly;
	wlr_cursor_absolute_to_layout_coords(server->cursor,
		&event->touch->base, event->x, event->y, &lx, &ly);

	double sx, sy;
	struct wlr_surface *surface = NULL;
	struct wm_view *view = view_at(server, lx, ly, &surface, &sx, &sy);

	if (view) {
		server->focus_user_initiated = true;
		wm_focus_view(view, surface);
	}

	if (surface) {
		wlr_seat_touch_notify_down(server->seat, surface,
			event->time_msec, event->touch_id, sx, sy);
	}
}

static void
handle_cursor_touch_up(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_touch_up);
	struct wlr_touch_up_event *event = data;

	wm_idle_notify_activity(server);
	wlr_seat_touch_notify_up(server->seat, event->time_msec,
		event->touch_id);
}

static void
handle_cursor_touch_motion(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_touch_motion);
	struct wlr_touch_motion_event *event = data;

	wm_idle_notify_activity(server);

	double lx, ly;
	wlr_cursor_absolute_to_layout_coords(server->cursor,
		&event->touch->base, event->x, event->y, &lx, &ly);

	/* The surface it went down on has it, wherever it goes now
	 * (outside it too: negative or past its size) */
	struct wlr_touch_point *point = wlr_seat_touch_get_point(server->seat,
		event->touch_id);
	double ox, oy;
	if (point && surface_origin(server, point->surface, &ox, &oy))
		wlr_seat_touch_notify_motion(server->seat,
			event->time_msec, event->touch_id, lx - ox, ly - oy);
}

static void
handle_cursor_touch_cancel(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_touch_cancel);
	(void)data;

	wm_idle_notify_activity(server);

	/*
	 * Cancel all active touch points. Walk the touch point list
	 * and cancel for each client that has active points.
	 */
	struct wlr_touch_point *point;
	wl_list_for_each(point, &server->seat->touch_state.touch_points,
			link) {
		if (point->client) {
			wlr_seat_touch_notify_cancel(server->seat,
				point->client);
			break;
		}
	}
}

static void
handle_cursor_touch_frame(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_touch_frame);
	(void)data;

	wlr_seat_touch_notify_frame(server->seat);
}

/*
 * Pointer gesture handlers.
 * Forward touchpad gestures (swipe, pinch, hold) from the cursor
 * to clients via the pointer-gestures-unstable-v1 protocol.
 */
static void
handle_cursor_swipe_begin(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_swipe_begin);
	struct wlr_pointer_swipe_begin_event *event = data;

	/* Check if this gesture should be intercepted by the compositor */
	if (server->config && !wm_session_is_locked(server) &&
	    server->config->gesture_workspace_switch &&
	    (int)event->fingers == server->config->gesture_workspace_fingers) {
		server->gesture_state.active = true;
		server->gesture_state.fingers = event->fingers;
		server->gesture_state.dx_accum = 0;
		server->gesture_state.dy_accum = 0;
		server->gesture_state.consumed = false;
		return; /* don't forward to clients */
	}

	wlr_pointer_gestures_v1_send_swipe_begin(
		server->pointer_gestures, server->seat,
		event->time_msec, event->fingers);
}

static void
handle_cursor_swipe_update(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_swipe_update);
	struct wlr_pointer_swipe_update_event *event = data;

	if (server->gesture_state.active) {
		if (server->gesture_state.consumed ||
		    wm_session_is_locked(server))
			return; /* already triggered action, or locked since */

		server->gesture_state.dx_accum += event->dx;
		server->gesture_state.dy_accum += event->dy;

		double threshold = server->config
			? server->config->gesture_swipe_threshold : 100.0;
		double dx = server->gesture_state.dx_accum;
		double dy = server->gesture_state.dy_accum;

		/* Check if threshold crossed */
		if (dx > threshold) {
			/* Swipe right -> next workspace */
			wm_workspace_switch_next(server);
			server->gesture_state.consumed = true;
		} else if (dx < -threshold) {
			/* Swipe left -> previous workspace */
			wm_workspace_switch_prev(server);
			server->gesture_state.consumed = true;
		} else if (dy < -threshold && server->config &&
			   server->config->gesture_overview) {
			/* Swipe up -> show window list */
			wm_menu_show_window_list(server,
				(int)server->cursor->x,
				(int)server->cursor->y);
			server->gesture_state.consumed = true;
		}
		return;
	}

	wlr_pointer_gestures_v1_send_swipe_update(
		server->pointer_gestures, server->seat,
		event->time_msec, event->dx, event->dy);
}

static void
handle_cursor_swipe_end(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_swipe_end);
	struct wlr_pointer_swipe_end_event *event = data;

	if (server->gesture_state.active) {
		server->gesture_state.active = false;
		server->gesture_state.consumed = false;
		return; /* don't forward to clients */
	}

	wlr_pointer_gestures_v1_send_swipe_end(
		server->pointer_gestures, server->seat,
		event->time_msec, event->cancelled);
}

static void
handle_cursor_pinch_begin(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_pinch_begin);
	struct wlr_pointer_pinch_begin_event *event = data;

	wlr_pointer_gestures_v1_send_pinch_begin(
		server->pointer_gestures, server->seat,
		event->time_msec, event->fingers);
}

static void
handle_cursor_pinch_update(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_pinch_update);
	struct wlr_pointer_pinch_update_event *event = data;

	wlr_pointer_gestures_v1_send_pinch_update(
		server->pointer_gestures, server->seat,
		event->time_msec, event->dx, event->dy,
		event->scale, event->rotation);
}

static void
handle_cursor_pinch_end(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_pinch_end);
	struct wlr_pointer_pinch_end_event *event = data;

	wlr_pointer_gestures_v1_send_pinch_end(
		server->pointer_gestures, server->seat,
		event->time_msec, event->cancelled);
}

static void
handle_cursor_hold_begin(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_hold_begin);
	struct wlr_pointer_hold_begin_event *event = data;

	wlr_pointer_gestures_v1_send_hold_begin(
		server->pointer_gestures, server->seat,
		event->time_msec, event->fingers);
}

static void
handle_cursor_hold_end(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_hold_end);
	struct wlr_pointer_hold_end_event *event = data;

	wlr_pointer_gestures_v1_send_hold_end(
		server->pointer_gestures, server->seat,
		event->time_msec, event->cancelled);
}

/* The binding for a wheel button where the pointer is, and the window there */
static struct wm_mousebind *
find_wheel_binding(struct wm_server *server, uint32_t button,
	struct wm_view **view)
{
	*view = NULL;
	uint32_t ctx = pointer_context(server, view);
	uint32_t mods = get_keyboard_modifiers(server);
	struct wm_mousebind *bind = mousebind_find(&server->mousebindings,
		ctx, WM_MOUSE_PRESS, button, mods);
	return bind ? bind : mousebind_find(&server->mousebindings, ctx,
		WM_MOUSE_CLICK, button, mods);
}

/*
 * A mouse wheel step as Fluxbox sees it: a press of button 4 (up), 5
 * (down), 6 (left) or 7 (right). If a Mouse or Click binding takes it,
 * the scroll goes no further. High-resolution wheels report fractions
 * of a step (120 a step); touchpads and other scrolling without steps
 * stay scrolling.
 */
static bool
handle_wheel_binding(struct wm_server *server,
	struct wlr_pointer_axis_event *event)
{
	if (event->delta_discrete == 0 ||
	    event->source != WL_POINTER_AXIS_SOURCE_WHEEL)
		return false;
	bool vertical = event->orientation == WL_POINTER_AXIS_VERTICAL_SCROLL;
	uint32_t button = vertical ?
		(event->delta_discrete < 0 ? WM_BUTTON_WHEEL_UP :
			WM_BUTTON_WHEEL_DOWN) :
		(event->delta_discrete < 0 ? WM_BUTTON_WHEEL_LEFT :
			WM_BUTTON_WHEEL_RIGHT);

	struct wm_view *view = NULL;
	struct wm_mousebind *bind = find_wheel_binding(server, button, &view);
	struct wm_mouse_state *ms = &server->mouse_state;
	int axis = vertical ? 0 : 1;
	if (!bind) {
		ms->wheel_steps[axis] = 0;
		return false;
	}

	/* A whole step in this direction? */
	int acc = ms->wheel_steps[axis];
	if ((acc < 0) != (event->delta_discrete < 0))
		acc = 0;
	acc += event->delta_discrete;
	ms->wheel_steps[axis] = acc % 120;
	/* Each step is a press of its own: what the one before ran may have
	 * read the keys file again, or closed the window */
	for (int steps = abs(acc / 120); steps > 0 && bind; steps--) {
		execute_mousebind(server, bind, view);
		if (steps > 1)
			bind = find_wheel_binding(server, button, &view);
	}
	return true;
}

static void
handle_cursor_axis(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_axis);
	struct wlr_pointer_axis_event *event = data;

	release_held_press(server);
	/* Turned off for this device (horizontalScroll) */
	if (event->orientation == WL_POINTER_AXIS_HORIZONTAL_SCROLL &&
	    !wm_input_horizontal_scroll(server, &event->pointer->base))
		return;

	/* Locked: it is for the lock surface alone, wherever the pointer is
	 * (what is under it, the toolbar or the desktop, is covered) */
	bool locked = wm_session_is_locked(server);

	/* The wheel is buttons 4-7 to mouse bindings */
	if (!locked && handle_wheel_binding(server, event))
		return;

	/* Check if toolbar consumes this scroll event */
	if (!locked && event->orientation == WL_POINTER_AXIS_VERTICAL_SCROLL &&
	    wm_pointer_on_toolbar(server, server->cursor->x,
		    server->cursor->y) &&
	    wm_toolbar_handle_scroll(server->toolbar,
		    server->cursor->x, server->cursor->y, event->delta)) {
		return;
	}

	/* Forward scroll events to the focused client */
	wlr_seat_pointer_notify_axis(server->seat,
		event->time_msec, event->orientation, event->delta,
		event->delta_discrete, event->source,
		event->relative_direction);
}

static void
handle_cursor_frame(struct wl_listener *listener, void *data)
{
	struct wm_server *server =
		wl_container_of(listener, server, cursor_frame);

	wlr_seat_pointer_notify_frame(server->seat);
}

void
wm_cursor_init(struct wm_server *server)
{
	server->cursor_motion.notify = handle_cursor_motion;
	wl_signal_add(&server->cursor->events.motion,
		&server->cursor_motion);

	server->cursor_motion_absolute.notify = handle_cursor_motion_absolute;
	wl_signal_add(&server->cursor->events.motion_absolute,
		&server->cursor_motion_absolute);

	server->cursor_button.notify = handle_cursor_button;
	wl_signal_add(&server->cursor->events.button,
		&server->cursor_button);

	server->cursor_axis.notify = handle_cursor_axis;
	wl_signal_add(&server->cursor->events.axis,
		&server->cursor_axis);

	server->cursor_frame.notify = handle_cursor_frame;
	wl_signal_add(&server->cursor->events.frame,
		&server->cursor_frame);

	/* Touch events */
	server->cursor_touch_down.notify = handle_cursor_touch_down;
	wl_signal_add(&server->cursor->events.touch_down,
		&server->cursor_touch_down);

	server->cursor_touch_up.notify = handle_cursor_touch_up;
	wl_signal_add(&server->cursor->events.touch_up,
		&server->cursor_touch_up);

	server->cursor_touch_motion.notify = handle_cursor_touch_motion;
	wl_signal_add(&server->cursor->events.touch_motion,
		&server->cursor_touch_motion);

	server->cursor_touch_cancel.notify = handle_cursor_touch_cancel;
	wl_signal_add(&server->cursor->events.touch_cancel,
		&server->cursor_touch_cancel);

	server->cursor_touch_frame.notify = handle_cursor_touch_frame;
	wl_signal_add(&server->cursor->events.touch_frame,
		&server->cursor_touch_frame);

	/* Pointer gesture events (touchpad swipe/pinch/hold) */
	server->cursor_swipe_begin.notify = handle_cursor_swipe_begin;
	wl_signal_add(&server->cursor->events.swipe_begin,
		&server->cursor_swipe_begin);

	server->cursor_swipe_update.notify = handle_cursor_swipe_update;
	wl_signal_add(&server->cursor->events.swipe_update,
		&server->cursor_swipe_update);

	server->cursor_swipe_end.notify = handle_cursor_swipe_end;
	wl_signal_add(&server->cursor->events.swipe_end,
		&server->cursor_swipe_end);

	server->cursor_pinch_begin.notify = handle_cursor_pinch_begin;
	wl_signal_add(&server->cursor->events.pinch_begin,
		&server->cursor_pinch_begin);

	server->cursor_pinch_update.notify = handle_cursor_pinch_update;
	wl_signal_add(&server->cursor->events.pinch_update,
		&server->cursor_pinch_update);

	server->cursor_pinch_end.notify = handle_cursor_pinch_end;
	wl_signal_add(&server->cursor->events.pinch_end,
		&server->cursor_pinch_end);

	server->cursor_hold_begin.notify = handle_cursor_hold_begin;
	wl_signal_add(&server->cursor->events.hold_begin,
		&server->cursor_hold_begin);

	server->cursor_hold_end.notify = handle_cursor_hold_end;
	wl_signal_add(&server->cursor->events.hold_end,
		&server->cursor_hold_end);
}

void
wm_cursor_finish(struct wm_server *server)
{
	if (server->cursor_rebase_idle) {
		wl_event_source_remove(server->cursor_rebase_idle);
		server->cursor_rebase_idle = NULL;
	}
	if (server->held_tap.idle) {
		wl_event_source_remove(server->held_tap.idle);
		server->held_tap.idle = NULL;
	}
	wl_list_remove(&server->cursor_motion.link);
	wl_list_remove(&server->cursor_motion_absolute.link);
	wl_list_remove(&server->cursor_button.link);
	wl_list_remove(&server->cursor_axis.link);
	wl_list_remove(&server->cursor_frame.link);
	wl_list_remove(&server->cursor_touch_down.link);
	wl_list_remove(&server->cursor_touch_up.link);
	wl_list_remove(&server->cursor_touch_motion.link);
	wl_list_remove(&server->cursor_touch_cancel.link);
	wl_list_remove(&server->cursor_touch_frame.link);
	wl_list_remove(&server->cursor_swipe_begin.link);
	wl_list_remove(&server->cursor_swipe_update.link);
	wl_list_remove(&server->cursor_swipe_end.link);
	wl_list_remove(&server->cursor_pinch_begin.link);
	wl_list_remove(&server->cursor_pinch_update.link);
	wl_list_remove(&server->cursor_pinch_end.link);
	wl_list_remove(&server->cursor_hold_begin.link);
	wl_list_remove(&server->cursor_hold_end.link);
}
