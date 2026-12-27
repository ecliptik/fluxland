/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * tabgroup.c - Window tabbing/grouping implementation
 */

#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdlib.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

#include "decoration.h"
#include "foreign_toplevel.h"
#include "server.h"
#include "tabgroup.h"
#include "view.h"

/*
 * Synchronize a view's position and size to match the group's active
 * view.  Used when adding a view to a group or when the group is
 * resized/moved.
 */
static void
sync_view_to_group(struct wm_tab_group *group, struct wm_view *view)
{
	struct wm_view *active = group->active_view;
	if (!active || active == view) {
		return;
	}

	/* Match position */
	view->x = active->x;
	view->y = active->y;
	wlr_scene_node_set_position(&view->scene_tree->node,
		view->x, view->y);

	/* Match size */
	struct wlr_box geo;
	wm_view_content_geometry(active, &geo);
	if (geo.width > 0 && geo.height > 0)
		wm_view_set_size(view, geo.width, geo.height);
}

/*
 * Show or hide a view's XDG surface within the scene graph.
 * We walk the scene tree children to find the xdg_surface subtree
 * (the second child, after the decoration tree once decorations exist).
 *
 * For now we toggle the entire scene_tree visibility of non-active
 * tabs and rely on the active tab being the only one enabled.
 */
static void
set_view_surface_visible(struct wm_view *view, bool visible)
{
	/*
	 * We iterate children of view->scene_tree.  Child nodes that
	 * represent the XDG surface (not decoration nodes) need toggling.
	 * For simplicity, we walk all children.  The decoration subtree
	 * is shared (rendered based on the active tab), so we only need
	 * to control the surface node.
	 *
	 * Implementation: each view's scene_tree has its xdg surface as
	 * the first (and currently only) child created by
	 * wlr_scene_xdg_surface_create().  When decorations are added,
	 * the decoration tree will be a sibling.  We need to hide only
	 * non-active views' surface subtrees while keeping the shared
	 * decoration tree visible for the group frame.
	 *
	 * For the initial implementation (before decoration integration),
	 * we simply toggle the entire view scene tree.  The decoration
	 * engineer will refine this during integration.
	 */
	/* Hidden by the group, not minimized; or shown */
	if (view->minimized) {
		view->minimized = false;
		wm_foreign_toplevel_set_minimized(view, false);
		wm_view_set_minimized_state(view, false);
	}
	wlr_scene_node_set_enabled(&view->scene_tree->node, visible);
}

struct wm_tab_group *
wm_tab_group_create(struct wm_view *view)
{
	assert(view);
	assert(!view->tab_group);

	struct wm_tab_group *group = calloc(1, sizeof(*group));
	if (!group) {
		wlr_log(WLR_ERROR, "%s", "tab group allocation failed");
		return NULL;
	}

	wl_list_init(&group->views);
	group->server = view->server;
	group->active_view = view;
	group->count = 1;

	view->tab_group = group;
	wl_list_insert(&group->views, &view->tab_link);

	wlr_log(WLR_DEBUG, "created tab group for view '%s'",
		view->title ? view->title : "(untitled)");

	return group;
}

void
wm_tab_group_destroy(struct wm_tab_group *group)
{
	if (!group) {
		return;
	}

	/* Detach all views without destroying the group recursively */
	struct wm_view *view, *tmp;
	wl_list_for_each_safe(view, tmp, &group->views, tab_link) {
		wl_list_remove(&view->tab_link);
		wl_list_init(&view->tab_link);
		view->tab_group = NULL;
		/* Make the surface visible again */
		set_view_surface_visible(view, true);
	}

	wlr_log(WLR_DEBUG, "%s", "destroyed tab group");
	free(group);
}

void
wm_tab_group_add(struct wm_tab_group *group, struct wm_view *view)
{
	assert(group);
	assert(view);

	/* If the view is already in a group, remove it first */
	if (view->tab_group) {
		wm_tab_group_remove(view);
	}

	/* Insert after the active view in the list */
	wl_list_insert(&group->active_view->tab_link, &view->tab_link);
	view->tab_group = group;
	group->count++;

	/* Sync geometry and hide the surface (only active tab is visible) */
	sync_view_to_group(group, view);
	set_view_surface_visible(view, false);

	/* Update decoration to reflect new tab count */
	if (group->active_view && group->active_view->decoration &&
	    group->server->style) {
		wm_decoration_update(group->active_view->decoration,
			group->server->style);
	}

	wlr_log(WLR_DEBUG, "added view '%s' to tab group (count=%d)",
		view->title ? view->title : "(untitled)", group->count);
}

struct wm_view *
wm_tab_group_remove(struct wm_view *view)
{
	assert(view);

	struct wm_tab_group *group = view->tab_group;
	if (!group) {
		return NULL;
	}

	/* The next tab takes the place of the current one, as it is:
	 * minimized, or out of view on another output's workspace too */
	struct wm_view *heir = NULL;
	if (group->active_view == view && group->count > 1) {
		struct wl_list *link = group->views.next;
		if (link == &view->tab_link)
			link = link->next;
		heir = wl_container_of(link, heir, tab_link);
		sync_view_to_group(group, heir);
	}
	bool minimized = view->minimized;
	bool shown = view->scene_tree->node.enabled && !minimized;

	/* Unlink from the group */
	wl_list_remove(&view->tab_link);
	wl_list_init(&view->tab_link);
	view->tab_group = NULL;
	group->count--;

	/* Make the detached view visible, slightly offset so it doesn't
	 * overlap exactly -- unless it leaves because it was unmapped */
	if (view->mapped) {
		set_view_surface_visible(view, true);
		view->x += 20;
		view->y += 20;
		wlr_scene_node_set_position(&view->scene_tree->node,
			view->x, view->y);
	}

	if (group->count == 0) {
		/* Group is now empty, destroy it */
		group->active_view = NULL;
		wm_tab_group_destroy(group);
		return NULL;
	}

	if (heir) {
		group->active_view = heir;
		set_view_surface_visible(heir, shown);
		if (minimized) {
			heir->minimized = true;
			heir->iconify_seq = view->iconify_seq;
			wm_foreign_toplevel_set_minimized(heir, true);
			wm_view_set_minimized_state(heir, true);
		}
	}

	/* If only one view remains, dissolve the group */
	if (group->count == 1) {
		struct wm_view *last = wl_container_of(
			group->views.next, last, tab_link);
		wl_list_remove(&last->tab_link);
		wl_list_init(&last->tab_link);
		last->tab_group = NULL;
		/* Update decoration (removes external tab bar) */
		if (last->decoration && last->server->style) {
			wm_decoration_update(last->decoration,
				last->server->style);
		}
		free(group);
		wlr_log(WLR_DEBUG, "%s", "dissolved single-view tab group");
		return heir;
	}

	/* Update active view's decoration */
	if (group->active_view && group->active_view->decoration &&
	    group->server->style) {
		wm_decoration_update(group->active_view->decoration,
			group->server->style);
	}

	wlr_log(WLR_DEBUG, "removed view from tab group (count=%d)",
		group->count);
	return heir;
}

void
wm_tab_group_activate(struct wm_tab_group *group, struct wm_view *view)
{
	assert(group);
	assert(view);
	assert(view->tab_group == group);

	if (group->active_view == view) {
		return;
	}

	/* It takes the frame as it is now: moved or resized while it was
	 * hidden behind the old tab */
	sync_view_to_group(group, view);

	/* Hide the old active tab */
	struct wm_view *old = group->active_view;
	if (old) {
		set_view_surface_visible(old, false);
	}

	/* Show the new active tab */
	group->active_view = view;
	set_view_surface_visible(view, true);

	/* Its frame draws the group's tabs, the current one now its own */
	if (view->decoration && group->server->style)
		wm_decoration_update(view->decoration, group->server->style);

	/* Focus the newly active view */
	wm_focus_view(view, wm_view_surface(view));

	wlr_log(WLR_DEBUG, "activated tab '%s'",
		view->title ? view->title : "(untitled)");
}

void
wm_tab_group_next(struct wm_tab_group *group)
{
	assert(group);
	if (group->count <= 1) {
		return;
	}

	struct wm_view *active = group->active_view;
	struct wl_list *next_link = active->tab_link.next;

	/* Wrap around: if we're at the end of the list, go to the first */
	if (next_link == &group->views) {
		next_link = group->views.next;
	}

	struct wm_view *next = wl_container_of(next_link, next, tab_link);
	wm_tab_group_activate(group, next);
}

void
wm_tab_group_prev(struct wm_tab_group *group)
{
	assert(group);
	if (group->count <= 1) {
		return;
	}

	struct wm_view *active = group->active_view;
	struct wl_list *prev_link = active->tab_link.prev;

	/* Wrap around: if we're at the beginning, go to the last */
	if (prev_link == &group->views) {
		prev_link = group->views.prev;
	}

	struct wm_view *prev = wl_container_of(prev_link, prev, tab_link);
	wm_tab_group_activate(group, prev);
}

void
wm_tab_group_move_right(struct wm_tab_group *group, struct wm_view *view)
{
	assert(group);
	assert(view);
	assert(view->tab_group == group);

	if (group->count <= 1) {
		return;
	}

	struct wl_list *next_link = view->tab_link.next;

	/* Swap by removing and reinserting after the next element. At the
	 * end that is the list's head: it becomes the first */
	wl_list_remove(&view->tab_link);
	wl_list_insert(next_link, &view->tab_link);

	wlr_log(WLR_DEBUG, "moved tab '%s' right",
		view->title ? view->title : "(untitled)");
}

void
wm_tab_group_move_left(struct wm_tab_group *group, struct wm_view *view)
{
	assert(group);
	assert(view);
	assert(view->tab_group == group);

	if (group->count <= 1) {
		return;
	}

	struct wl_list *prev_link = view->tab_link.prev;

	/* Swap by removing and reinserting before the previous element. At
	 * the beginning that is the list's head: it becomes the last */
	wl_list_remove(&view->tab_link);
	wl_list_insert(prev_link->prev, &view->tab_link);

	wlr_log(WLR_DEBUG, "moved tab '%s' left",
		view->title ? view->title : "(untitled)");
}

