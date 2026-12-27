/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 *
 * slit.h - Fluxbox slit dockapp container
 *
 * The slit is a container panel that holds small dockapp utilities.
 * In X11 Fluxbox, withdrawn windows dock into the slit.  For our
 * Wayland compositor, XWayland withdrawn/dock windows are routed here.
 *
 * Configurable placement (12 positions around screen edges), direction
 * (horizontal/vertical), and auto-hide support.
 */

#ifndef WM_SLIT_H
#define WM_SLIT_H

#include <stdbool.h>
#include <wayland-server-core.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/util/box.h>

struct wm_server;
struct wlr_xdg_toplevel;

/* Slit placement around screen edges (Fluxbox-compatible) */
enum wm_slit_placement {
	WM_SLIT_TOP_LEFT,
	WM_SLIT_TOP_CENTER,
	WM_SLIT_TOP_RIGHT,
	WM_SLIT_RIGHT_TOP,
	WM_SLIT_RIGHT_CENTER,
	WM_SLIT_RIGHT_BOTTOM,
	WM_SLIT_BOTTOM_LEFT,
	WM_SLIT_BOTTOM_CENTER,
	WM_SLIT_BOTTOM_RIGHT,
	WM_SLIT_LEFT_TOP,
	WM_SLIT_LEFT_CENTER,
	WM_SLIT_LEFT_BOTTOM,
};

/* Slit layout direction */
enum wm_slit_direction {
	WM_SLIT_VERTICAL,
	WM_SLIT_HORIZONTAL,
};

/* Slit client type */
enum wm_slit_client_type {
	WM_SLIT_CLIENT_XWAYLAND,
	WM_SLIT_CLIENT_NATIVE,
};

/* A single client docked into the slit */
struct wm_slit_client {
	struct wm_slit *slit;
	struct wlr_scene_tree *scene_tree;
	enum wm_slit_client_type type;

#ifdef WM_HAS_XWAYLAND
	struct wlr_xwayland_surface *xsurface;
	struct wl_listener map;
	struct wl_listener unmap;
	struct wl_listener destroy;
	struct wl_listener configure;
	struct wl_listener dissociate;
	bool listening; /* map and unmap are on xsurface->surface */
#endif

	/* Native Wayland client (XDG toplevel) */
	struct wlr_xdg_toplevel *xdg_toplevel;
	struct wl_listener native_commit;
	struct wl_listener native_unmap;
	struct wl_listener native_destroy;

	int width, height;
	bool mapped;

	struct wl_list link; /* wm_slit.clients */
};

/* The slit container */
struct wm_slit {
	struct wm_server *server;

	/* Scene graph nodes */
	struct wlr_scene_tree *scene_tree;
	struct wlr_scene_rect *bg_rect;
	struct wlr_scene_rect *border_rect;
	struct wlr_scene_buffer *bg_buf;	/* the slit texture */

	/* Configuration */
	enum wm_slit_placement placement;
	enum wm_slit_direction direction;
	bool auto_hide;
	int on_head; /* Fluxbox head number: 1 = first output, 0 = first */
	int alpha;   /* 0-255, default 255 */

	/* Geometry */
	int x, y;
	int width, height;
	bool visible;
	bool hidden; /* auto-hide: currently hidden */
	bool raised; /* ToggleSlitAbove */
	bool hover_raised; /* slit.autoRaise, the pointer on it */

	/* Docked clients */
	struct wl_list clients; /* wm_slit_client.link */
	int client_count;

	/* Auto-hide timer */
	struct wl_event_source *hide_timer;
	bool hide_pending; /* it is running */
	bool pointer_in; /* the pointer is on it: it stays (auto_hide) */

	/* Width/height taken from its edge of the usable area (0: none) */
	int reserved_space;

	/* Slitlist: ordered names for persistent dockapp ordering
	 * (WM_CLASS for XWayland, app_id for native clients) */
	char **slitlist;
	int slitlist_count;
};

/* Create the slit and add it to the scene graph */
struct wm_slit *wm_slit_create(struct wm_server *server);

/*
 * Take the slit's space out of an output's usable area (layout
 * coordinates) when it is on that output and windows should avoid it.
 */
struct wlr_box;
struct wm_output;
void wm_slit_reserve(struct wm_slit *slit, struct wm_output *output,
	struct wlr_box *usable);

/* Destroy the slit and free resources */
void wm_slit_destroy(struct wm_slit *slit);

/* Add an XWayland client window to the slit */
struct wm_slit_client *wm_slit_add_client(struct wm_slit *slit,
	void *surface);

/* Add a native Wayland (XDG toplevel) client to the slit */
struct wm_slit_client *wm_slit_add_native_client(struct wm_slit *slit,
	struct wlr_xdg_toplevel *toplevel,
	struct wlr_scene_tree *scene_tree);

/* Remove a client from the slit */
void wm_slit_remove_client(struct wm_slit_client *client);

/* Recalculate slit layout after clients are added/removed */
void wm_slit_reconfigure(struct wm_slit *slit);

/* Re-read slit config/style and recalculate layout (call on reconfigure) */
void wm_slit_relayout(struct wm_slit *slit);

/* Toggle slit between top layer and overlay layer (above windows) */
void wm_slit_toggle_above(struct wm_slit *slit);

/* Toggle slit auto-hide on/off */
void wm_slit_toggle_hidden(struct wm_slit *slit);

/* The pointer moved (layout coordinates): slit.autoHide shows the slit when
 * it gets to its edge of the screen, and hides it after it leaves */
void wm_slit_notify_pointer_motion(struct wm_slit *slit, double lx,
	double ly);

/* The pointer moved onto (or off) the slit: slit.autoRaise */
void wm_slit_set_hovered(struct wm_slit *slit, bool hovered);

#endif /* WM_SLIT_H */
