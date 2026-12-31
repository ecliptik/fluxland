/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * cursor_actions.c - Cursor context detection and mouse action dispatch
 *
 * Determines click context from scene-graph hit-testing and decoration
 * regions, and dispatches mouse binding actions.
 */

#define _GNU_SOURCE
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/edges.h>

#include "command.h"
#include "config.h"
#include "keyboard_actions.h"
#include "cursor.h"
#include "cursor_actions.h"
#include "server.h"
#include "decoration.h"
#include "keybind.h"
#include "menu.h"
#include "mousebind.h"
#include "slit.h"
#include "tabgroup.h"
#include "toolbar.h"
#include "util.h"
#include "view.h"
#include "workspace.h"

/*
 * Validate that node.data is actually a wm_view by checking the
 * server's view list. Returns the view if valid, NULL otherwise.
 * This prevents type confusion when node.data is set by layer_shell,
 * toolbar, menu, or other non-view scene nodes.
 */
static struct wm_view *
validate_view_data(struct wm_server *server, void *data)
{
	if (!data)
		return NULL;
	struct wm_view *v;
	wl_list_for_each(v, &server->views, link) {
		if (v == data)
			return v;
	}
	return NULL;
}

/*
 * Whether the toolbar (and the tray in it) is under the pointer: not when
 * a fullscreen window is drawn over it, whose clicks are the window's
 */
bool
wm_pointer_on_toolbar(struct wm_server *server, double lx, double ly)
{
	if (!wm_toolbar_contains(server->toolbar, lx, ly))
		return false;
	double sx, sy;
	struct wlr_scene_node *node =
		wlr_scene_node_at(&server->scene->tree.node, lx, ly, &sx, &sy);
	struct wlr_scene_tree *tree = node ? node->parent : NULL;
	while (tree && !tree->node.data)
		tree = tree->node.parent;
	struct wm_view *view = tree ?
		validate_view_data(server, tree->node.data) : NULL;
	return !(view && view->fullscreen);
}

/* Whether node a is drawn over node b, both in the scene. A node is not
 * over what it holds, or is held by. */
static bool
node_over(struct wlr_scene_node *a, struct wlr_scene_node *b)
{
	int da = 0, db = 0;
	for (struct wlr_scene_tree *t = a->parent; t; t = t->node.parent)
		da++;
	for (struct wlr_scene_tree *t = b->parent; t; t = t->node.parent)
		db++;
	for (; da > db; da--)
		a = &a->parent->node;
	for (; db > da; db--)
		b = &b->parent->node;
	if (a == b)
		return false;
	while (a->parent != b->parent) {
		a = &a->parent->node;
		b = &b->parent->node;
	}
	if (!a->parent)
		return false;
	struct wlr_scene_node *n;
	wl_list_for_each(n, &a->parent->children, link) {
		if (n == b)
			return true;	/* the later ones are over it */
		if (n == a)
			return false;
	}
	return false;
}

/*
 * session.screen0.gripMargin: the window whose grip is taken from outside
 * its frame at (lx, ly), if nothing is over it there (node: what is at that
 * point, or NULL). Found here rather than by a node of its own, which would
 * count in the size of the window's captures.
 */
static struct wm_view *
grip_margin_view(struct wm_server *server, struct wlr_scene_node *node,
	double lx, double ly)
{
	if (!server->config || server->config->grip_margin <= 0)
		return NULL;
	struct wm_view *top = NULL, *v;
	wl_list_for_each(v, &server->views, link) {
		if (!v->decoration || !v->scene_tree ||
		    !wm_decoration_in_grip_margin(v->decoration, lx - v->x,
			ly - v->y))
			continue;
		if (node && !node_over(&v->scene_tree->node, node))
			continue;
		if (!top || node_over(&v->scene_tree->node,
				&top->scene_tree->node))
			top = v;
	}
	return top;
}

/*
 * Find the view under the cursor, returning the surface and
 * surface-local coordinates. Returns NULL if no view is found.
 */
struct wm_view *
view_at(struct wm_server *server, double lx, double ly,
	struct wlr_surface **surface, double *sx, double *sy)
{
	struct wlr_scene_node *node =
		wlr_scene_node_at(&server->scene->tree.node, lx, ly, sx, sy);
	struct wm_view *near = grip_margin_view(server, node, lx, ly);
	if (near) {
		if (surface)
			*surface = NULL;
		return near;
	}
	if (!node || (node->type != WLR_SCENE_NODE_BUFFER &&
	    node->type != WLR_SCENE_NODE_RECT)) {
		return NULL;
	}

	/*
	 * A rectangle is a decoration's border (the titlebar, labels and
	 * buttons are buffers): it is the window's, so that a border can be
	 * dragged, and the top pixel of a window at the top of the screen,
	 * which is border, can grab it
	 */
	if (node->type == WLR_SCENE_NODE_RECT) {
		struct wlr_scene_tree *tree = node->parent;
		while (tree && !tree->node.data)
			tree = tree->node.parent;
		if (surface)
			*surface = NULL;
		return tree ? validate_view_data(server,
			tree->node.data) : NULL;
	}

	struct wlr_scene_buffer *scene_buffer =
		wlr_scene_buffer_from_node(node);
	struct wlr_scene_surface *scene_surface =
		wlr_scene_surface_try_from_buffer(scene_buffer);
	if (!scene_surface) {
		/* Could be a decoration buffer — walk up to find view */
		struct wlr_scene_tree *tree = node->parent;
		while (tree && !tree->node.data) {
			tree = tree->node.parent;
		}
		if (surface)
			*surface = NULL;
		return tree ? validate_view_data(server,
			tree->node.data) : NULL;
	}

	*surface = scene_surface->surface;

	struct wlr_scene_tree *tree = node->parent;
	while (tree && !tree->node.data) {
		tree = tree->node.parent;
	}
	return tree ? validate_view_data(server,
		tree->node.data) : NULL;
}

/*
 * The mouse contexts of a decoration region (FbWinFrame::getContext):
 * the label holds the tabs, so it is OnTab and OnTitlebar; the middle
 * of the handle is OnWindowBorder and OnWindow. Titlebar buttons have no
 * context of their own until they are released (OnWinButton...).
 */
uint32_t
region_to_context(enum wm_decor_region region)
{
	switch (region) {
	case WM_DECOR_REGION_TITLEBAR:
		return WM_MOUSE_CTX_TITLEBAR;
	case WM_DECOR_REGION_LABEL:
		return WM_MOUSE_CTX_TITLEBAR | WM_MOUSE_CTX_TAB;
	case WM_DECOR_REGION_HANDLE:
		return WM_MOUSE_CTX_WINDOW_BORDER | WM_MOUSE_CTX_WINDOW;
	case WM_DECOR_REGION_GRIP_LEFT:
		return WM_MOUSE_CTX_LEFT_GRIP;
	case WM_DECOR_REGION_GRIP_RIGHT:
		return WM_MOUSE_CTX_RIGHT_GRIP;
	case WM_DECOR_REGION_BORDER_TOP:
	case WM_DECOR_REGION_BORDER_BOTTOM:
	case WM_DECOR_REGION_BORDER_LEFT:
	case WM_DECOR_REGION_BORDER_RIGHT:
		return WM_MOUSE_CTX_WINDOW_BORDER;
	case WM_DECOR_REGION_CLIENT:
		return WM_MOUSE_CTX_WINDOW;
	case WM_DECOR_REGION_BUTTON:
	case WM_DECOR_REGION_NONE:
	default:
		return 0;
	}
}

/*
 * The mouse contexts at the cursor, and the view under it. The desktop
 * is OnDesktop and also where bindings without On* apply.
 */
uint32_t
get_cursor_context(struct wm_server *server, struct wm_view **out_view)
{
	double sx, sy;
	struct wlr_surface *surface = NULL;
	struct wm_view *view = view_at(server,
		server->cursor->x, server->cursor->y, &surface, &sx, &sy);

	if (out_view)
		*out_view = view;

	if (!view) {
		/*
		 * A surface that belongs to no managed window (a popup menu
		 * of an X11 or xdg application, a layer-shell panel) is the
		 * application's, not the desktop's: no binding is for it
		 * (OnDesktop Mouse1 :HideMenus must not eat the click on its
		 * menu entry, nor the wheel switch workspaces over it)
		 */
		if (surface)
			return 0;

		/* Check if cursor is over the slit */
		if (server->slit && server->slit->visible &&
		    !server->slit->hidden) {
			double cx = server->cursor->x;
			double cy = server->cursor->y;
			if (cx >= server->slit->x &&
			    cx < server->slit->x + server->slit->width &&
			    cy >= server->slit->y &&
			    cy < server->slit->y + server->slit->height) {
				return WM_MOUSE_CTX_SLIT;
			}
		}
		return WM_MOUSE_CTX_GLOBAL | WM_MOUSE_CTX_DESKTOP;
	}

	/* Check decoration hit region */
	if (view->decoration) {
		/* Convert layout coords to decoration-local coords */
		double dx = server->cursor->x - view->x;
		double dy = server->cursor->y - view->y;
		enum wm_decor_region region =
			wm_decoration_region_at(view->decoration, dx, dy);
		/* The border above a titlebar is part of it: a window at the
		 * top of the screen is taken by its topmost pixel */
		if (region == WM_DECOR_REGION_BORDER_TOP &&
		    wm_decoration_has_titlebar(view->decoration))
			region = WM_DECOR_REGION_TITLEBAR;
		if (region != WM_DECOR_REGION_NONE &&
		    region != WM_DECOR_REGION_CLIENT) {
			return region_to_context(region);
		}
	}

	/* On the client surface itself */
	return WM_MOUSE_CTX_WINDOW;
}

/*
 * Get current keyboard modifiers from the first keyboard.
 */
uint32_t
get_keyboard_modifiers(struct wm_server *server)
{
	struct wlr_keyboard *keyboard = wlr_seat_get_keyboard(server->seat);
	if (keyboard)
		return wlr_keyboard_get_modifiers(keyboard) &
			~WM_MODIFIERS_IGNORED;
	return 0;
}

/*
 * Execute a single action on the window under the cursor. Mouse
 * bindings share the dispatcher (and its action set) with key
 * bindings and IPC.
 */
void
execute_mouse_action(struct wm_server *server,
	enum wm_action action, const char *argument, struct wm_view *view)
{
	wm_execute_action_on(server, action, argument, view);
}

/*
 * Dispatch a mouse binding. Window commands act on the window that
 * was clicked (Fluxbox's OnWindow semantics), not the focused one.
 */
void
execute_mousebind(struct wm_server *server, struct wm_mousebind *bind,
	struct wm_view *view)
{
	wm_command_execute(server, bind->command, view);
}

void
wm_cursor_run_event(struct wm_server *server, uint32_t context,
	int event, struct wm_view *view)
{
	/* Commands here can focus or move the pointer's window, which
	 * fires events again: X delivers those later, here they nest */
	static int depth;
	if (depth > 4)
		return;
	uint32_t mods = event == WM_MOUSE_OVER || event == WM_MOUSE_OUT ?
		get_keyboard_modifiers(server) : 0;
	struct wm_mousebind *bind = mousebind_find(&server->mousebindings,
		context, (enum wm_mouse_event)event, 0, mods);
	if (!bind)
		return;
	depth++;
	execute_mousebind(server, bind, view);
	depth--;
}

void
update_pointer_crossing(struct wm_server *server, struct wm_view *view)
{
	struct wm_mouse_state *ms = &server->mouse_state;
	double cx = server->cursor->x, cy = server->cursor->y;
	uint32_t ctx = 0;
	if (wm_pointer_on_toolbar(server, cx, cy)) {
		ctx = WM_MOUSE_CTX_TOOLBAR;
		view = NULL;
	} else if (view) {
		ctx = WM_MOUSE_CTX_WINDOW;
	} else if (server->slit && server->slit->visible &&
		   cx >= server->slit->x &&
		   cx < server->slit->x + server->slit->width &&
		   cy >= server->slit->y &&
		   cy < server->slit->y + server->slit->height) {
		ctx = WM_MOUSE_CTX_SLIT;
	}
	if (ctx == ms->over_context && view == ms->over_view)
		return;

	uint32_t old_ctx = ms->over_context;
	struct wm_view *old_view = ms->over_view;
	ms->over_context = ctx;
	ms->over_view = view;
	/* toolbar.autoRaise, slit.autoRaise */
	if ((old_ctx ^ ctx) & WM_MOUSE_CTX_TOOLBAR)
		wm_toolbar_set_hovered(server->toolbar,
			ctx == WM_MOUSE_CTX_TOOLBAR);
	if ((old_ctx ^ ctx) & WM_MOUSE_CTX_SLIT)
		wm_slit_set_hovered(server->slit, ctx == WM_MOUSE_CTX_SLIT);
	if (old_ctx)
		wm_cursor_run_event(server, old_ctx, WM_MOUSE_OUT, old_view);
	/* The MouseOut command may have closed the new window */
	if (ctx && ms->over_context == ctx && ms->over_view == view)
		wm_cursor_run_event(server, ctx, WM_MOUSE_OVER, view);
}
