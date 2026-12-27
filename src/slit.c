/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 *
 * slit.c - Fluxbox slit dockapp container
 *
 * Implements the slit: a container panel that holds small dockapp
 * utilities arranged horizontally or vertically at a configurable
 * screen edge position.  Supports auto-hide.
 */

#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/util/log.h>

#include "slit.h"
#include "config.h"
#include "output.h"
#include "pixel_buffer.h"
#include "render.h"
#include "server.h"
#include "style.h"
#include "util.h"

#include <wlr/types/wlr_xdg_shell.h>

#ifdef WM_HAS_XWAYLAND
#include <wlr/xwayland.h>
#endif

#define WM_SLIT_HIDE_DELAY_MS 800
#define WM_SLIT_MIN_SIZE 8

/* --- Helper: get output for slit --- */

/* The slit's output: slit.onoutput while that monitor is there, else its
 * head (session.screen0.slit.onhead, from 1) */
static struct wm_output *
get_slit_output(struct wm_slit *slit)
{
	struct wm_config *config = slit->server->config;
	struct wm_output *named = config ?
		wm_output_by_name(slit->server, config->slit_on_output) : NULL;
	return named ? named : wm_output_by_head(slit->server, slit->on_head);
}

/* --- Slit positioning --- */

static void
slit_compute_position(struct wm_slit *slit, int out_w, int out_h)
{
	int w = slit->width;
	int h = slit->height;

	switch (slit->placement) {
	case WM_SLIT_TOP_LEFT:
		slit->x = 0;
		slit->y = 0;
		break;
	case WM_SLIT_TOP_CENTER:
		slit->x = (out_w - w) / 2;
		slit->y = 0;
		break;
	case WM_SLIT_TOP_RIGHT:
		slit->x = out_w - w;
		slit->y = 0;
		break;
	case WM_SLIT_RIGHT_TOP:
		slit->x = out_w - w;
		slit->y = 0;
		break;
	case WM_SLIT_RIGHT_CENTER:
		slit->x = out_w - w;
		slit->y = (out_h - h) / 2;
		break;
	case WM_SLIT_RIGHT_BOTTOM:
		slit->x = out_w - w;
		slit->y = out_h - h;
		break;
	case WM_SLIT_BOTTOM_LEFT:
		slit->x = 0;
		slit->y = out_h - h;
		break;
	case WM_SLIT_BOTTOM_CENTER:
		slit->x = (out_w - w) / 2;
		slit->y = out_h - h;
		break;
	case WM_SLIT_BOTTOM_RIGHT:
		slit->x = out_w - w;
		slit->y = out_h - h;
		break;
	case WM_SLIT_LEFT_TOP:
		slit->x = 0;
		slit->y = 0;
		break;
	case WM_SLIT_LEFT_CENTER:
		slit->x = 0;
		slit->y = (out_h - h) / 2;
		break;
	case WM_SLIT_LEFT_BOTTOM:
		slit->x = 0;
		slit->y = out_h - h;
		break;
	}
}

/* --- Layout clients within slit --- */

static void
slit_layout_clients(struct wm_slit *slit)
{
	/*
	 * Slit::reconfigure: the dockapps a bevel apart along the slit,
	 * from a bevel in, centred across it; along it the slit is their
	 * lengths and a bevel each and two more, across it the widest
	 * and a bevel.
	 */
	int b = slit->server && slit->server->style ?
		slit->server->style->slit_bevel_width : 0;
	bool vertical = slit->direction == WM_SLIT_VERTICAL;
	int along = 0, across = 0, n = 0;
	struct wm_slit_client *client;
	wl_list_for_each(client, &slit->clients, link) {
		if (!client->mapped)
			continue;
		n++;
		along += (vertical ? client->height : client->width) + b;
		int c = vertical ? client->width : client->height;
		if (c > across)
			across = c;
	}
	if (n > 0) {
		along += 2 * b;
		across += b;
	}
	if (along < 1)
		along = 1;
	if (across < 1)
		across = 1;
	slit->width = vertical ? across : along;
	slit->height = vertical ? along : across;

	int pos = b;
	wl_list_for_each(client, &slit->clients, link) {
		if (!client->mapped)
			continue;
		int cx = vertical ? (slit->width - client->width) / 2 : pos;
		int cy = vertical ? pos : (slit->height - client->height) / 2;
		if (client->scene_tree)
			wlr_scene_node_set_position(&client->scene_tree->node,
				cx, cy);
		pos += (vertical ? client->height : client->width) + b;
	}
}

/* --- Auto-hide timer callback --- */

/* Hide the slit in a while, unless the pointer is on it by then */
static void
slit_arm_hide(struct wm_slit *slit)
{
	if (!slit->auto_hide || slit->hidden || slit->pointer_in ||
	    slit->hide_pending || !slit->hide_timer)
		return;
	slit->hide_pending = true;
	wl_event_source_timer_update(slit->hide_timer, WM_SLIT_HIDE_DELAY_MS);
}

static int
slit_hide_timer_cb(void *data)
{
	struct wm_slit *slit = data;

	slit->hide_pending = false;
	if (slit->auto_hide && !slit->hidden && !slit->pointer_in) {
		slit->hidden = true;
		if (slit->scene_tree) {
			wlr_scene_node_set_enabled(
				&slit->scene_tree->node, false);
		}
	}

	return 0;
}

/* --- Alpha helpers --- */

static void
slit_set_buffer_opacity(struct wlr_scene_buffer *buffer, int sx, int sy,
	void *user_data)
{
	float *opacity = user_data;
	wlr_scene_buffer_set_opacity(buffer, *opacity);
}

static void
slit_apply_alpha(struct wm_slit *slit)
{
	float alpha = slit->alpha / 255.0f;

	/* Apply alpha to bg_rect color */
	if (slit->bg_rect) {
		float color[4];
		memcpy(color, slit->bg_rect->color, sizeof(color));
		for (int i = 0; i < 4; i++)
			color[i] *= alpha;	/* premultiplied */
		wlr_scene_rect_set_color(slit->bg_rect, color);
	}

	/* Apply alpha to border_rect color */
	if (slit->border_rect) {
		float color[4];
		memcpy(color, slit->border_rect->color, sizeof(color));
		for (int i = 0; i < 4; i++)
			color[i] *= alpha;	/* premultiplied */
		wlr_scene_rect_set_color(slit->border_rect, color);
	}

	/* Apply alpha to all client surface buffers */
	struct wm_slit_client *client;
	wl_list_for_each(client, &slit->clients, link) {
		if (client->scene_tree && client->mapped) {
			wlr_scene_node_for_each_buffer(
				&client->scene_tree->node,
				slit_set_buffer_opacity, &alpha);
		}
	}
}

/* --- Helper: get identifier name for a slit client --- */

static const char *
slit_client_name(struct wm_slit_client *client)
{
#ifdef WM_HAS_XWAYLAND
	if (client->type == WM_SLIT_CLIENT_XWAYLAND && client->xsurface)
		return client->xsurface->class;
#endif
	if (client->type == WM_SLIT_CLIENT_NATIVE && client->xdg_toplevel)
		return client->xdg_toplevel->app_id;
	return NULL;
}

/* --- Slitlist functions (persistent dockapp ordering) --- */

static void
slit_load_slitlist(struct wm_slit *slit, const char *path)
{
	if (!path)
		return;

	FILE *fp = fopen_config(path, "r");
	if (!fp)
		return;

	/* Count lines first */
	int count = 0;
	char line[256];
	while (fgets(line, sizeof(line), fp)) {
		/* Strip trailing newline */
		size_t len = strlen(line);
		if (len > 0 && line[len - 1] == '\n')
			line[len - 1] = '\0';
		if (line[0] != '\0')
			count++;
	}

	if (count == 0) {
		fclose(fp);
		return;
	}

	slit->slitlist = calloc(count, sizeof(char *));
	if (!slit->slitlist) {
		fclose(fp);
		return;
	}

	rewind(fp);
	int i = 0;
	while (fgets(line, sizeof(line), fp) && i < count) {
		size_t len = strlen(line);
		if (len > 0 && line[len - 1] == '\n')
			line[len - 1] = '\0';
		if (line[0] == '\0')
			continue;
		slit->slitlist[i] = strdup(line);
		if (!slit->slitlist[i])
			break;
		i++;
	}
	slit->slitlist_count = i;

	fclose(fp);
	wlr_log(WLR_INFO, "slit: loaded slitlist with %d entries", i);
}

/*
 * The docked clients take their places in the list, which keeps the names
 * of the ones that aren't here (now): a client with no line of its own is
 * put after the one it follows in the slit. True when the list changed.
 */
static bool
slit_merge_slitlist(struct wm_slit *slit)
{
	int max = slit->slitlist_count;
	struct wm_slit_client *client;
	wl_list_for_each(client, &slit->clients, link)
		max++;
	if (max == 0)
		return false;
	char **list = calloc(max, sizeof(*list));
	bool *used = calloc(max, sizeof(*used));
	if (!list || !used) {
		free(list);
		free(used);
		return false;
	}
	int count = slit->slitlist_count, prev = -1;
	if (count > 0)
		memcpy(list, slit->slitlist, count * sizeof(*list));

	bool changed = false;
	wl_list_for_each(client, &slit->clients, link) {
		const char *name = slit_client_name(client);
		if (!name || !*name)
			continue;
		int i = 0;
		while (i < count && (used[i] || strcmp(list[i], name) != 0))
			i++;
		if (i == count) {
			char *copy = strdup(name);
			if (!copy)
				break;
			i = prev + 1;
			memmove(&list[i + 1], &list[i],
				(count - i) * sizeof(*list));
			memmove(&used[i + 1], &used[i],
				(count - i) * sizeof(*used));
			list[i] = copy;
			count++;
			changed = true;
		}
		used[i] = true;
		prev = i;
	}
	free(used);
	free(slit->slitlist);
	slit->slitlist = list;
	slit->slitlist_count = count;
	return changed;
}

/* Remember the order of the clients, for the next time they start */
static void
slit_save_slitlist(struct wm_slit *slit, const char *path)
{
	if (!path || !slit_merge_slitlist(slit))
		return;

	FILE *fp = fopen_config(path, "w");
	if (!fp) {
		wlr_log(WLR_ERROR, "slit: failed to save slitlist to %s",
			path);
		return;
	}

	for (int i = 0; i < slit->slitlist_count; i++)
		fprintf(fp, "%s\n", slit->slitlist[i]);

	fclose(fp);
}

static void
slit_free_slitlist(struct wm_slit *slit)
{
	if (slit->slitlist) {
		for (int i = 0; i < slit->slitlist_count; i++)
			free(slit->slitlist[i]);
		free(slit->slitlist);
		slit->slitlist = NULL;
		slit->slitlist_count = 0;
	}
}

/*
 * Find the correct insertion point for a client based on slitlist order.
 * Returns the wl_list link to insert BEFORE, or &slit->clients (append).
 */
static struct wl_list *
slit_find_insert_position(struct wm_slit *slit, const char *class_name)
{
	if (!class_name || slit->slitlist_count == 0)
		return slit->clients.prev; /* append */

	/* Find this class's position in the slitlist */
	int target_idx = -1;
	for (int i = 0; i < slit->slitlist_count; i++) {
		if (slit->slitlist[i] &&
		    strcmp(slit->slitlist[i], class_name) == 0) {
			target_idx = i;
			break;
		}
	}

	if (target_idx < 0)
		return slit->clients.prev; /* not in list, append */

	/* Walk existing clients: find the first client whose slitlist
	 * index is greater than target_idx; insert before it */
	struct wm_slit_client *client;
	wl_list_for_each(client, &slit->clients, link) {
		const char *cname = slit_client_name(client);
		if (!cname)
			continue;

		int cidx = -1;
		for (int i = 0; i < slit->slitlist_count; i++) {
			if (slit->slitlist[i] &&
			    strcmp(slit->slitlist[i], cname) == 0) {
				cidx = i;
				break;
			}
		}

		if (cidx > target_idx) {
			/* Insert before this client */
			return client->link.prev;
		}
	}

	return slit->clients.prev; /* append */
}

/* --- Native Wayland slit client handlers --- */

static void
handle_native_slit_client_commit(struct wl_listener *listener, void *data)
{
	struct wm_slit_client *client =
		wl_container_of(listener, client, native_commit);

	if (!client->mapped || !client->xdg_toplevel)
		return;

	struct wlr_box geo;
	geo = client->xdg_toplevel->base->geometry;

	int new_w = geo.width > 0 ? geo.width : client->width;
	int new_h = geo.height > 0 ? geo.height : client->height;

	if (new_w != client->width || new_h != client->height) {
		client->width = new_w;
		client->height = new_h;
		wm_slit_reconfigure(client->slit);
	}
}

static void
handle_native_slit_client_unmap(struct wl_listener *listener, void *data)
{
	struct wm_slit_client *client =
		wl_container_of(listener, client, native_unmap);

	client->mapped = false;
	wm_slit_reconfigure(client->slit);
}

static void
handle_native_slit_client_destroy(struct wl_listener *listener, void *data)
{
	struct wm_slit_client *client =
		wl_container_of(listener, client, native_destroy);

	wm_slit_remove_client(client);
}

/* --- XWayland slit client handlers --- */

#ifdef WM_HAS_XWAYLAND

static void
handle_slit_client_map(struct wl_listener *listener, void *data)
{
	struct wm_slit_client *client =
		wl_container_of(listener, client, map);

	client->mapped = true;
	client->width = client->xsurface->width;
	client->height = client->xsurface->height;

	/* Create scene tree for this surface */
	if (!client->scene_tree && client->slit->scene_tree) {
		client->scene_tree = wlr_scene_subsurface_tree_create(
			client->slit->scene_tree,
			client->xsurface->surface);
	}

	/* Apply slit alpha to this client's surface */
	if (client->slit->alpha < 255 && client->scene_tree) {
		float opacity = client->slit->alpha / 255.0f;
		wlr_scene_node_for_each_buffer(
			&client->scene_tree->node,
			slit_set_buffer_opacity, &opacity);
	}

	wlr_log(WLR_INFO, "slit client mapped: %s (%dx%d)",
		client->xsurface->title ? client->xsurface->title : "(null)",
		client->width, client->height);

	wm_slit_reconfigure(client->slit);
}

static void
handle_slit_client_unmap(struct wl_listener *listener, void *data)
{
	struct wm_slit_client *client =
		wl_container_of(listener, client, unmap);

	client->mapped = false;

	if (client->scene_tree) {
		wlr_scene_node_destroy(&client->scene_tree->node);
		client->scene_tree = NULL;
	}

	wm_slit_reconfigure(client->slit);
}

static void
slit_client_listen(struct wm_slit_client *client)
{
	struct wlr_surface *surface = client->xsurface->surface;
	if (client->listening || !surface)
		return;
	client->map.notify = handle_slit_client_map;
	wl_signal_add(&surface->events.map, &client->map);
	client->unmap.notify = handle_slit_client_unmap;
	wl_signal_add(&surface->events.unmap, &client->unmap);
	client->listening = true;
}

static void
slit_client_unlisten(struct wm_slit_client *client)
{
	if (!client->listening)
		return;
	wl_list_remove(&client->map.link);
	wl_list_remove(&client->unmap.link);
	client->listening = false;
}

/* The X window is withdrawn: its wl_surface goes, and it may be mapped
 * again with another (wm_slit_add_client(), which finds this client) */
static void
handle_slit_client_dissociate(struct wl_listener *listener, void *data)
{
	struct wm_slit_client *client =
		wl_container_of(listener, client, dissociate);

	slit_client_unlisten(client);
	if (client->mapped)
		handle_slit_client_unmap(&client->unmap, NULL);
}

static void
handle_slit_client_destroy(struct wl_listener *listener, void *data)
{
	struct wm_slit_client *client =
		wl_container_of(listener, client, destroy);

	wm_slit_remove_client(client);
}

static void
handle_slit_client_configure(struct wl_listener *listener, void *data)
{
	struct wm_slit_client *client =
		wl_container_of(listener, client, configure);
	struct wlr_xwayland_surface_configure_event *event = data;

	/* Accept the client's requested size but override position */
	wlr_xwayland_surface_configure(client->xsurface,
		event->x, event->y, event->width, event->height);

	client->width = event->width;
	client->height = event->height;

	if (client->mapped) {
		wm_slit_reconfigure(client->slit);
	}
}

#endif /* WM_HAS_XWAYLAND */

/* --- Public API --- */

struct wm_slit *
wm_slit_create(struct wm_server *server)
{
	struct wm_slit *slit = calloc(1, sizeof(*slit));
	if (!slit) {
		return NULL;
	}

	slit->server = server;
	slit->visible = true;
	slit->hidden = false;
	slit->placement = WM_SLIT_RIGHT_CENTER;
	slit->direction = WM_SLIT_VERTICAL;
	slit->auto_hide = false;
	slit->on_head = 0;
	slit->alpha = 255;

	/* Apply slit config options */
	if (server->config) {
		slit->auto_hide = server->config->slit_auto_hide;
		slit->placement = server->config->slit_placement;
		slit->direction = server->config->slit_direction;
		slit->on_head = server->config->slit_on_head;
		slit->alpha = server->config->slit_alpha;
	}
	slit->width = WM_SLIT_MIN_SIZE;
	slit->height = WM_SLIT_MIN_SIZE;
	wl_list_init(&slit->clients);

	/* Choose parent scene tree based on configured layer */
	struct wlr_scene_tree *parent_layer = server->layer_top;
	if (server->config) {
		int layer = server->config->slit_layer;
		if (layer == 6) /* AboveDock/Overlay */
			parent_layer = server->layer_overlay;
		else if (layer == 2) /* Bottom */
			parent_layer = server->layer_bottom;
		/* else Normal/Dock -> layer_top (default) */
	}

	/* Create scene tree in selected layer */
	slit->scene_tree = wlr_scene_tree_create(parent_layer);
	if (!slit->scene_tree) {
		free(slit);
		return NULL;
	}

	/* Background rect using slit style, falling back to toolbar */
	float bg_color[4] = {0.2f, 0.2f, 0.2f, 0.85f};
	if (server->style) {
		struct wm_color tc = wm_argb_to_color(
			server->style->slit_texture.color);
		bg_color[0] = tc.r / 255.0f;
		bg_color[1] = tc.g / 255.0f;
		bg_color[2] = tc.b / 255.0f;
		bg_color[3] = 1.0f;
	}
	slit->bg_rect = wlr_scene_rect_create(slit->scene_tree,
		slit->width, slit->height, bg_color);
	slit->bg_buf = wlr_scene_buffer_create(slit->scene_tree, NULL);

	/* Border rect behind the background */
	if (server->style && server->style->slit_border_width > 0) {
		struct wm_color bc = server->style->slit_border_color;
		float border_color[4] = {
			bc.r / 255.0f, bc.g / 255.0f,
			bc.b / 255.0f, bc.a / 255.0f,
		};
		slit->border_rect = wlr_scene_rect_create(
			slit->scene_tree, slit->width, slit->height,
			border_color);
		/* Border rect behind bg rect */
		wlr_scene_node_lower_to_bottom(
			&slit->border_rect->node);
	}

	/* Apply alpha to rect colors */
	if (slit->alpha < 255) {
		slit_apply_alpha(slit);
	}

	/* Auto-hide timer */
	slit->hide_timer = wl_event_loop_add_timer(
		server->wl_event_loop, slit_hide_timer_cb, slit);

	/* Load slitlist for persistent dockapp ordering */
	if (server->config && server->config->slitlist_file) {
		slit_load_slitlist(slit, server->config->slitlist_file);
	}

	/* Position the slit */
	wm_slit_reconfigure(slit);

	/* Hide initially if no clients */
	wlr_scene_node_set_enabled(&slit->scene_tree->node, false);

	wlr_log(WLR_INFO, "slit created (placement=%d, direction=%d, "
		"auto_hide=%d, alpha=%d)", slit->placement, slit->direction,
		slit->auto_hide, slit->alpha);

	return slit;
}

void
wm_slit_destroy(struct wm_slit *slit)
{
	if (!slit) {
		return;
	}

	slit_free_slitlist(slit);

	/* Remove all clients */
	struct wm_slit_client *client, *tmp;
	wl_list_for_each_safe(client, tmp, &slit->clients, link) {
		/* The view is still there: its tree outlives the slit's */
		if (client->type == WM_SLIT_CLIENT_NATIVE &&
		    client->scene_tree && slit->scene_tree)
			wlr_scene_node_reparent(&client->scene_tree->node,
				slit->scene_tree->node.parent);
		wm_slit_remove_client(client);
	}

	if (slit->hide_timer) {
		wl_event_source_remove(slit->hide_timer);
	}

	if (slit->scene_tree) {
		wlr_scene_node_destroy(&slit->scene_tree->node);
	}

	free(slit);
}

struct wm_slit_client *
wm_slit_add_client(struct wm_slit *slit, void *surface)
{
	if (!slit || !surface) {
		return NULL;
	}

	struct wm_slit_client *client;
#ifdef WM_HAS_XWAYLAND
	/* Withdrawn and mapped again: in the place it had */
	wl_list_for_each(client, &slit->clients, link) {
		if (client->type != WM_SLIT_CLIENT_XWAYLAND ||
		    client->xsurface != surface)
			continue;
		slit_client_listen(client);
		if (!client->mapped)
			handle_slit_client_map(&client->map, NULL);
		return client;
	}
#endif

	client = calloc(1, sizeof(*client));
	if (!client) {
		return NULL;
	}

	client->slit = slit;
	client->mapped = false;
	client->type = WM_SLIT_CLIENT_XWAYLAND;

#ifdef WM_HAS_XWAYLAND
	struct wlr_xwayland_surface *xsurface = surface;
	client->xsurface = xsurface;
	client->width = xsurface->width > 0 ? xsurface->width : 64;
	client->height = xsurface->height > 0 ? xsurface->height : 64;

	/* Listen for surface lifecycle events */
	slit_client_listen(client);

	client->dissociate.notify = handle_slit_client_dissociate;
	wl_signal_add(&xsurface->events.dissociate, &client->dissociate);

	client->destroy.notify = handle_slit_client_destroy;
	wl_signal_add(&xsurface->events.destroy, &client->destroy);

	client->configure.notify = handle_slit_client_configure;
	wl_signal_add(&xsurface->events.request_configure,
		&client->configure);
#endif

	/* Use slitlist ordering if available */
	{
		const char *name = slit_client_name(client);
		struct wl_list *insert_after =
			slit_find_insert_position(slit, name);
		wl_list_insert(insert_after, &client->link);
	}

	slit->client_count++;

	if (slit->server->config)
		slit_save_slitlist(slit, slit->server->config->slitlist_file);

	wlr_log(WLR_INFO, "slit: added client (total %d)",
		slit->client_count);

#ifdef WM_HAS_XWAYLAND
	/*
	 * If the surface is already mapped (e.g. routed from the xwayland
	 * map handler), trigger map logic immediately since we missed the
	 * wl_surface map event.
	 */
	if (client->xsurface->surface) {
		client->mapped = true;
		if (client->xsurface->width > 0)
			client->width = client->xsurface->width;
		if (client->xsurface->height > 0)
			client->height = client->xsurface->height;
		if (!client->scene_tree && slit->scene_tree) {
			client->scene_tree = wlr_scene_subsurface_tree_create(
				slit->scene_tree,
				client->xsurface->surface);
		}
		wlr_log(WLR_INFO, "slit client mapped: %s (%dx%d)",
			client->xsurface->title ?
				client->xsurface->title : "(null)",
			client->width, client->height);
		wm_slit_reconfigure(slit);
	}
#endif

	return client;
}

struct wm_slit_client *
wm_slit_add_native_client(struct wm_slit *slit,
	struct wlr_xdg_toplevel *toplevel,
	struct wlr_scene_tree *scene_tree)
{
	if (!slit || !toplevel || !scene_tree) {
		return NULL;
	}

	/* Unmapped and mapped again: in the place it had */
	struct wm_slit_client *client;
	wl_list_for_each(client, &slit->clients, link) {
		if (client->type != WM_SLIT_CLIENT_NATIVE ||
		    client->xdg_toplevel != toplevel)
			continue;
		client->mapped = true;
		wm_slit_reconfigure(slit);
		return client;
	}

	client = calloc(1, sizeof(*client));
	if (!client) {
		return NULL;
	}

	client->slit = slit;
	client->type = WM_SLIT_CLIENT_NATIVE;
	client->xdg_toplevel = toplevel;
	client->mapped = true;

	/* Reparent the view's scene tree into the slit */
	wlr_scene_node_reparent(&scene_tree->node, slit->scene_tree);
	client->scene_tree = scene_tree;

	/* Get initial geometry from XDG surface */
	struct wlr_box geo;
	geo = toplevel->base->geometry;
	client->width = geo.width > 0 ? geo.width : 64;
	client->height = geo.height > 0 ? geo.height : 64;

	/* Set tiled hints so client fills exact size (no gaps) */
	if (toplevel->base->initialized)
		wlr_xdg_toplevel_set_tiled(toplevel,
			WLR_EDGE_TOP | WLR_EDGE_BOTTOM |
			WLR_EDGE_LEFT | WLR_EDGE_RIGHT);

	/* Listen for surface commit (size changes) */
	client->native_commit.notify = handle_native_slit_client_commit;
	wl_signal_add(&toplevel->base->surface->events.commit,
		&client->native_commit);

	/* Listen for surface unmap */
	client->native_unmap.notify = handle_native_slit_client_unmap;
	wl_signal_add(&toplevel->base->surface->events.unmap,
		&client->native_unmap);

	/* Listen for toplevel destroy */
	client->native_destroy.notify = handle_native_slit_client_destroy;
	wl_signal_add(&toplevel->events.destroy,
		&client->native_destroy);

	/* Use slitlist ordering (app_id as identifier) */
	{
		const char *name = toplevel->app_id;
		struct wl_list *insert_after =
			slit_find_insert_position(slit, name);
		wl_list_insert(insert_after, &client->link);
	}

	slit->client_count++;

	/* Apply slit alpha to this client's surface */
	if (slit->alpha < 255 && client->scene_tree) {
		float opacity = slit->alpha / 255.0f;
		wlr_scene_node_for_each_buffer(
			&client->scene_tree->node,
			slit_set_buffer_opacity, &opacity);
	}

	if (slit->server->config)
		slit_save_slitlist(slit, slit->server->config->slitlist_file);

	wlr_log(WLR_INFO, "slit: added native client '%s' (%dx%d, total %d)",
		toplevel->app_id ? toplevel->app_id : "(null)",
		client->width, client->height, slit->client_count);

	/* Reconfigure slit layout */
	wm_slit_reconfigure(slit);

	return client;
}

void
wm_slit_remove_client(struct wm_slit_client *client)
{
	if (!client) {
		return;
	}

	struct wm_slit *slit = client->slit;

#ifdef WM_HAS_XWAYLAND
	if (client->type == WM_SLIT_CLIENT_XWAYLAND) {
		slit_client_unlisten(client);
		wl_list_remove(&client->dissociate.link);
		wl_list_remove(&client->destroy.link);
		wl_list_remove(&client->configure.link);
	}
#endif

	if (client->type == WM_SLIT_CLIENT_NATIVE) {
		wl_list_remove(&client->native_commit.link);
		wl_list_remove(&client->native_unmap.link);
		wl_list_remove(&client->native_destroy.link);
	}

	/* A native client's tree is its view's, which destroys it (and has,
	 * when this is because the window is gone) */
	if (client->scene_tree && client->type != WM_SLIT_CLIENT_NATIVE) {
		wlr_scene_node_destroy(&client->scene_tree->node);
	}

	wl_list_remove(&client->link);
	slit->client_count--;
	free(client);

	wm_slit_reconfigure(slit);
}

/* The scene layer for slit.layer, AboveDock while it's raised */
static void
apply_slit_layer(struct wm_slit *slit)
{
	struct wm_server *server = slit->server;
	struct wlr_scene_tree *parent = server->layer_top;
	int layer = server->config ? server->config->slit_layer : 4;
	if (slit->raised || slit->hover_raised || layer == 6)
		parent = server->layer_overlay;
	else if (layer == 2)
		parent = server->layer_bottom;
	if (slit->scene_tree && parent &&
	    slit->scene_tree->node.parent != parent)
		wlr_scene_node_reparent(&slit->scene_tree->node, parent);
}

void
wm_slit_reconfigure(struct wm_slit *slit)
{
	if (!slit) {
		return;
	}

	/* Layout clients and compute slit dimensions */
	slit_layout_clients(slit);

	/* Get border width from style */
	int bw = 0;
	if (slit->server->style)
		bw = slit->server->style->slit_border_width;

	/* Update background rect size (inset by border width) */
	if (slit->bg_rect) {
		wlr_scene_rect_set_size(slit->bg_rect,
			slit->width, slit->height);
		wlr_scene_node_set_position(&slit->bg_rect->node,
			bw, bw);
	}

	/* The slit texture over it (ParentRelative leaves the rect) */
	if (slit->bg_buf && slit->server->style) {
		struct wlr_buffer *buf = wlr_buffer_from_cairo(
			wm_render_texture(&slit->server->style->slit_texture,
				slit->width, slit->height, 1.0f));
		wlr_scene_buffer_set_buffer(slit->bg_buf, buf);
		if (buf)
			wlr_buffer_drop(buf);
		wlr_scene_node_set_position(&slit->bg_buf->node, bw, bw);
		wlr_scene_buffer_set_opacity(slit->bg_buf, slit->alpha / 255.0f);
	}

	/* Update border rect size (full size including border) */
	if (slit->border_rect) {
		wlr_scene_rect_set_size(slit->border_rect,
			slit->width + 2 * bw,
			slit->height + 2 * bw);
	}

	/* Position based on output and placement */
	struct wm_output *output = get_slit_output(slit);
	if (output) {
		struct wlr_box ob;
		wm_output_layout_box(output, &ob);
		slit_compute_position(slit, ob.width, ob.height);
		slit->x += ob.x;
		slit->y += ob.y;
	}

	wlr_scene_node_set_position(&slit->scene_tree->node,
		slit->x, slit->y);

	/* Show/hide based on whether we have mapped clients */
	bool has_clients = false;
	struct wm_slit_client *client;
	wl_list_for_each(client, &slit->clients, link) {
		if (client->mapped) {
			has_clients = true;
			break;
		}
	}

	/* Until the timer hides it, or the pointer's return shows it */
	if (!slit->auto_hide)
		slit->hidden = false;
	if (has_clients)
		slit_arm_hide(slit);

	if (has_clients && !slit->hidden) {
		wlr_scene_node_set_enabled(
			&slit->scene_tree->node, true);
	} else if (!has_clients) {
		wlr_scene_node_set_enabled(
			&slit->scene_tree->node, false);
	}

	/* Windows make room for it (wm_slit_reserve), when it stays */
	int bw2 = 2 * bw;
	slit->reserved_space = 0;
	if (has_clients && !slit->auto_hide && slit->server->config &&
	    !slit->server->config->slit_max_over) {
		bool vertical_edge = slit->placement == WM_SLIT_LEFT_TOP ||
			slit->placement == WM_SLIT_LEFT_CENTER ||
			slit->placement == WM_SLIT_LEFT_BOTTOM ||
			slit->placement == WM_SLIT_RIGHT_TOP ||
			slit->placement == WM_SLIT_RIGHT_CENTER ||
			slit->placement == WM_SLIT_RIGHT_BOTTOM;
		slit->reserved_space = vertical_edge ?
			slit->width + bw2 : slit->height + bw2;
	}
	struct wm_output *o;
	wl_list_for_each(o, &slit->server->outputs, link)
		wm_output_arrange(o);
}

void
wm_slit_reserve(struct wm_slit *slit, struct wm_output *output,
	struct wlr_box *usable)
{
	if (!slit || slit->reserved_space <= 0 ||
	    output != get_slit_output(slit))
		return;

	int r = slit->reserved_space;
	switch (slit->placement) {
	case WM_SLIT_LEFT_TOP:
	case WM_SLIT_LEFT_CENTER:
	case WM_SLIT_LEFT_BOTTOM:
		usable->x += r;
		usable->width -= r;
		break;
	case WM_SLIT_RIGHT_TOP:
	case WM_SLIT_RIGHT_CENTER:
	case WM_SLIT_RIGHT_BOTTOM:
		usable->width -= r;
		break;
	case WM_SLIT_TOP_LEFT:
	case WM_SLIT_TOP_CENTER:
	case WM_SLIT_TOP_RIGHT:
		usable->y += r;
		usable->height -= r;
		break;
	case WM_SLIT_BOTTOM_LEFT:
	case WM_SLIT_BOTTOM_CENTER:
	case WM_SLIT_BOTTOM_RIGHT:
		usable->height -= r;
		break;
	}
	if (usable->width < 0)
		usable->width = 0;
	if (usable->height < 0)
		usable->height = 0;
}

void
wm_slit_relayout(struct wm_slit *slit)
{
	if (!slit) {
		return;
	}

	struct wm_server *server = slit->server;
	struct wm_config *config = server->config;

	/* Re-read configuration values */
	if (config) {
		slit->placement = config->slit_placement;
		slit->direction = config->slit_direction;
		slit->auto_hide = config->slit_auto_hide;
		slit->on_head = config->slit_on_head;
		slit->alpha = config->slit_alpha;

		/* Handle layer change by reparenting the scene tree */
		if (!config->slit_auto_raise)
			slit->hover_raised = false;
		apply_slit_layer(slit);
	}

	/* Update background color from style */
	if (server->style && slit->bg_rect) {
		struct wm_color tc = wm_argb_to_color(
			server->style->slit_texture.color);
		float bg_color[4] = {
			tc.r / 255.0f, tc.g / 255.0f,
			tc.b / 255.0f, 0.9f
		};
		wlr_scene_rect_set_color(slit->bg_rect, bg_color);
	}

	/* Update border color from style */
	if (server->style && slit->border_rect) {
		struct wm_color bc = server->style->slit_border_color;
		float border_color[4] = {
			bc.r / 255.0f, bc.g / 255.0f,
			bc.b / 255.0f, bc.a / 255.0f,
		};
		wlr_scene_rect_set_color(slit->border_rect, border_color);
	}

	/* Apply alpha */
	if (slit->alpha < 255) {
		slit_apply_alpha(slit);
	}

	/* Recalculate layout and position */
	wm_slit_reconfigure(slit);
}

void
wm_slit_toggle_above(struct wm_slit *slit)
{
	if (!slit || !slit->scene_tree) {
		return;
	}
	/* Above the windows, and back to slit.layer (Slit::toggleAboveDock) */
	slit->raised = !slit->raised;
	apply_slit_layer(slit);
}

void
wm_slit_set_hovered(struct wm_slit *slit, bool hovered)
{
	/* slit.autoRaise: AboveDock while the pointer is on it
	 * (Slit::updateCrossingState) */
	if (!slit || !slit->server->config ||
	    !slit->server->config->slit_auto_raise)
		hovered = false;
	if (!slit || slit->hover_raised == hovered)
		return;
	slit->hover_raised = hovered;
	apply_slit_layer(slit);
}

void
wm_slit_toggle_hidden(struct wm_slit *slit)
{
	if (!slit) {
		return;
	}

	slit->auto_hide = !slit->auto_hide;

	wlr_log(WLR_INFO, "slit auto-hide %s",
		slit->auto_hide ? "enabled" : "disabled");
	/* Shows it, or has it hidden in a while */
	wm_slit_reconfigure(slit);
}

/* The pointer is at the edge of the screen the slit is on, beside it */
static bool
slit_edge_at(struct wm_slit *slit, const struct wlr_box *box, double lx,
	double ly)
{
	struct wm_output *output = get_slit_output(slit);
	if (!output)
		return false;
	struct wlr_box ob;
	wm_output_layout_box(output, &ob);
	bool in_x = lx >= box->x && lx < box->x + box->width;
	bool in_y = ly >= box->y && ly < box->y + box->height;
	switch (slit->placement) {
	case WM_SLIT_TOP_LEFT:
	case WM_SLIT_TOP_CENTER:
	case WM_SLIT_TOP_RIGHT:
		return in_x && ly >= ob.y && ly < ob.y + 1;
	case WM_SLIT_BOTTOM_LEFT:
	case WM_SLIT_BOTTOM_CENTER:
	case WM_SLIT_BOTTOM_RIGHT:
		return in_x && ly >= ob.y + ob.height - 1 &&
			ly < ob.y + ob.height;
	case WM_SLIT_LEFT_TOP:
	case WM_SLIT_LEFT_CENTER:
	case WM_SLIT_LEFT_BOTTOM:
		return in_y && lx >= ob.x && lx < ob.x + 1;
	case WM_SLIT_RIGHT_TOP:
	case WM_SLIT_RIGHT_CENTER:
	case WM_SLIT_RIGHT_BOTTOM:
		return in_y && lx >= ob.x + ob.width - 1 &&
			lx < ob.x + ob.width;
	}
	return false;
}

void
wm_slit_notify_pointer_motion(struct wm_slit *slit, double lx, double ly)
{
	if (!slit || !slit->auto_hide)
		return;

	int bw = slit->server->style ?
		slit->server->style->slit_border_width : 0;
	struct wlr_box box = { slit->x, slit->y, slit->width + 2 * bw,
		slit->height + 2 * bw };
	bool edge = slit_edge_at(slit, &box, lx, ly);
	slit->pointer_in = edge || (!slit->hidden &&
		lx >= box.x && lx < box.x + box.width &&
		ly >= box.y && ly < box.y + box.height);
	if (slit->hidden && edge) {
		slit->hidden = false;
		wm_slit_reconfigure(slit);
	} else {
		slit_arm_hide(slit);
	}
}
