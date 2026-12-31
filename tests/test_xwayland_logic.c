/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * test_xwayland_logic.c - Unit tests for the XWayland backend
 *
 * xwayland.c is #included with wlroots/XWayland/xcb and the view.c
 * lifecycle replaced by stubs, so these tests check xwayland.c's own
 * policy: classification, routing between managed views and
 * override-redirect windows, ICCCM configure handling, requests, focus
 * stealing prevention and position sync.
 */

#define _POSIX_C_SOURCE 200809L
#ifndef WM_HAS_XWAYLAND
#define WM_HAS_XWAYLAND
#endif

#include <assert.h>
#include <cairo.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>

/* --- Block real headers via their include guards --- */

#define WAYLAND_SERVER_CORE_H
#define WAYLAND_SERVER_H
#define WAYLAND_UTIL_H
#define WAYLAND_SERVER_PROTOCOL_H
#define WLR_UTIL_LOG_H
#define WLR_UTIL_BOX_H
#define WLR_UTIL_EDGES_H
#define WLR_TYPES_WLR_SCENE_H
#define WLR_TYPES_WLR_CURSOR_H
#define WLR_TYPES_WLR_SEAT_H
#define WLR_TYPES_WLR_OUTPUT_LAYOUT_H
#define WLR_TYPES_WLR_COMPOSITOR_H
#define WLR_XWAYLAND_H
#define WLR_XWAYLAND_XWAYLAND_H
#define __XCB_H__
#define __XCB_ICCCM_H__
#define __XCB_EWMH_H__
#define WLR_TYPES_WLR_XCURSOR_MANAGER_H
#define WM_ICON_H
#define WM_DECORATION_H
#define WM_SERVER_H
#define WM_SLIT_H
#define WM_TABGROUP_H
#define WM_TOOLBAR_H
#define WM_VIEW_H
#define WM_WORKSPACE_H
#define WM_XWAYLAND_H

/* --- wayland --- */

struct wl_display;
struct wl_client;

struct wl_list {
	struct wl_list *prev;
	struct wl_list *next;
};

static void
wl_list_init(struct wl_list *list)
{
	list->prev = list;
	list->next = list;
}

static void
wl_list_insert(struct wl_list *list, struct wl_list *elm)
{
	elm->prev = list;
	elm->next = list->next;
	list->next = elm;
	elm->next->prev = elm;
}

static void
wl_list_remove(struct wl_list *elm)
{
	elm->prev->next = elm->next;
	elm->next->prev = elm->prev;
	elm->prev = NULL;
	elm->next = NULL;
}

static int
wl_list_length(const struct wl_list *list)
{
	int n = 0;
	for (struct wl_list *e = list->next; e != list; e = e->next)
		n++;
	return n;
}

struct wl_listener {
	struct wl_list link;
	void (*notify)(struct wl_listener *, void *);
};

struct wl_signal {
	struct wl_list listener_list;
};

static void
wl_signal_init(struct wl_signal *signal)
{
	wl_list_init(&signal->listener_list);
}

static void
wl_signal_add(struct wl_signal *signal, struct wl_listener *listener)
{
	wl_list_insert(signal->listener_list.prev, &listener->link);
}

static void
wl_signal_emit(struct wl_signal *signal, void *data)
{
	struct wl_list *pos, *tmp;
	for (pos = signal->listener_list.next, tmp = pos->next;
	     pos != &signal->listener_list; pos = tmp, tmp = pos->next) {
		struct wl_listener *l = (struct wl_listener *)
			((char *)pos - offsetof(struct wl_listener, link));
		l->notify(l, data);
	}
}

#define wl_container_of(ptr, sample, member) \
	(__typeof__(sample))((char *)(ptr) - \
		offsetof(__typeof__(*sample), member))

#define wl_list_for_each(pos, head, member) \
	for (pos = wl_container_of((head)->next, pos, member); \
	     &pos->member != (head); \
	     pos = wl_container_of(pos->member.next, pos, member))

#define wlr_log(verb, fmt, ...) ((void)0)
#define WLR_ERROR 1
#define WLR_INFO 5
#define WLR_DEBUG 7

/* --- wlroots types --- */

struct wlr_box {
	int x, y, width, height;
};

struct wlr_scene_tree;

struct wlr_scene_node {
	struct wlr_scene_tree *parent;
	bool enabled;
	int x, y;
	void *data;
};

struct wlr_scene_tree {
	struct wlr_scene_node node;
};

struct wlr_surface {
	bool mapped;
	struct {
		struct wl_signal map;
		struct wl_signal unmap;
		struct wl_signal commit;
	} events;
};

struct wlr_keyboard_modifiers { uint32_t depressed; };

struct wlr_keyboard {
	uint32_t keycodes[32];
	size_t num_keycodes;
	struct wlr_keyboard_modifiers modifiers;
};

struct wlr_seat {
	struct {
		struct wlr_surface *focused_surface;
	} keyboard_state;
};

struct wlr_cursor { double x, y; };

/* --- xcb --- */

typedef uint32_t xcb_atom_t;
typedef uint32_t xcb_window_t;
typedef struct xcb_connection_t xcb_connection_t;
#define XCB_ATOM_NONE 0
#define XCB_STACK_MODE_ABOVE 0
#define XCB_CONFIG_WINDOW_X 1
#define XCB_CONFIG_WINDOW_Y 2
#define XCB_ICCCM_WM_HINT_STATE (1 << 1)
#define XCB_ICCCM_WM_HINT_X_URGENCY (1 << 8)
#define XCB_ICCCM_WM_STATE_WITHDRAWN 0
#define XCB_ICCCM_SIZE_HINT_US_POSITION (1 << 0)
#define XCB_ICCCM_SIZE_HINT_P_POSITION (1 << 2)
#define XCB_ICCCM_SIZE_HINT_P_MIN_SIZE (1 << 4)
#define XCB_ICCCM_SIZE_HINT_P_MAX_SIZE (1 << 5)
#define XCB_ICCCM_SIZE_HINT_P_RESIZE_INC (1 << 6)
#define XCB_ICCCM_SIZE_HINT_P_ASPECT (1 << 7)
#define XCB_ICCCM_SIZE_HINT_BASE_SIZE (1 << 8)
#define XCB_ICCCM_SIZE_HINT_P_WIN_GRAVITY (1 << 9)
#define XCB_GRAVITY_NORTH_WEST 1
#define XCB_GRAVITY_NORTH 2
#define XCB_GRAVITY_NORTH_EAST 3
#define XCB_GRAVITY_WEST 4
#define XCB_GRAVITY_CENTER 5
#define XCB_GRAVITY_EAST 6
#define XCB_GRAVITY_SOUTH_WEST 7
#define XCB_GRAVITY_SOUTH 8
#define XCB_GRAVITY_SOUTH_EAST 9
#define XCB_GRAVITY_STATIC 10

typedef struct { unsigned int sequence; } xcb_intern_atom_cookie_t;
typedef struct { xcb_atom_t atom; } xcb_intern_atom_reply_t;
typedef struct { uint32_t flags; int32_t initial_state; }
	xcb_icccm_wm_hints_t;
typedef struct {
	uint32_t flags;
	int32_t min_width, min_height, max_width, max_height;
	int32_t width_inc, height_inc;
	int32_t min_aspect_num, min_aspect_den, max_aspect_num, max_aspect_den;
	int32_t base_width, base_height;
	uint32_t win_gravity;
} xcb_size_hints_t;

static xcb_intern_atom_cookie_t
xcb_intern_atom(xcb_connection_t *c, uint8_t o, uint16_t l, const char *n)
{
	(void)c; (void)o; (void)l; (void)n;
	xcb_intern_atom_cookie_t cookie = {0};
	return cookie;
}

static xcb_intern_atom_reply_t *
xcb_intern_atom_reply(xcb_connection_t *c, xcb_intern_atom_cookie_t k,
	void *e)
{
	(void)c; (void)k; (void)e;
	return NULL;
}

/* X properties (SetXProp, @NAME patterns): one kept here */
#define XCB_GET_PROPERTY_TYPE_ANY 0
#define XCB_PROP_MODE_REPLACE 0
#define XCB_PROP_MODE_APPEND 2
#define XCB_ATOM_ATOM 4
typedef struct { unsigned int sequence; } xcb_get_property_cookie_t;
typedef struct { xcb_atom_t type; uint8_t format; char value[64];
	int len; } xcb_get_property_reply_t;
static char g_xprop_value[64];
static int g_xprop_len = -1;
/* _NET_FRAME_EXTENTS as last set: left, right, top, bottom */
#define ATOM_FRAME_EXTENTS 120
#define XCB_ATOM_CARDINAL 6
static uint32_t g_extents[4];
static int g_extents_count;
static xcb_window_t g_xprop_window;
static xcb_atom_t g_xprop_atom, g_xprop_type;
static xcb_get_property_cookie_t
xcb_get_property(xcb_connection_t *c, uint8_t d, xcb_window_t w, xcb_atom_t p,
	xcb_atom_t t, uint32_t o, uint32_t l)
{
	(void)c; (void)d; (void)w; (void)p; (void)t; (void)o; (void)l;
	xcb_get_property_cookie_t k = {0};
	return k;
}
static xcb_get_property_reply_t *
xcb_get_property_reply(xcb_connection_t *c, xcb_get_property_cookie_t k,
	void *e)
{
	(void)c; (void)k; (void)e;
	xcb_get_property_reply_t *r = calloc(1, sizeof(*r));
	if (r && g_xprop_len >= 0) {
		r->type = 1;
		r->format = 8;
		r->len = g_xprop_len;
		memcpy(r->value, g_xprop_value, sizeof(r->value));
	}
	return r;
}
static int xcb_get_property_value_length(const xcb_get_property_reply_t *r)
	{ return r->len; }
static void *xcb_get_property_value(const xcb_get_property_reply_t *r)
	{ return (void *)r->value; }
static void
xcb_change_property(xcb_connection_t *c, uint8_t m, xcb_window_t w,
	xcb_atom_t p, xcb_atom_t t, uint8_t f, uint32_t len, const void *data)
{
	(void)c; (void)m;
	if (p == ATOM_FRAME_EXTENTS) {
		assert(t == XCB_ATOM_CARDINAL && f == 32 && len == 4);
		memcpy(g_extents, data, sizeof(g_extents));
		g_extents_count++;
		return;
	}
	g_xprop_window = w;
	g_xprop_atom = p;
	g_xprop_type = t;
	if (len >= sizeof(g_xprop_value))
		len = sizeof(g_xprop_value) - 1;
	memcpy(g_xprop_value, data, len);
	g_xprop_value[len] = '\0';
	g_xprop_len = (int)len;
}
static int xcb_flush(xcb_connection_t *c) { (void)c; return 0; }

/* The root window a property is set on, and the property's name and type */
#define XCB_ATOM_RESOURCE_MANAGER 23
#define XCB_ATOM_STRING 31
typedef struct { xcb_window_t root; } xcb_screen_t;
typedef struct { xcb_screen_t *data; } xcb_screen_iterator_t;
typedef struct { int dummy; } xcb_setup_t;
static xcb_screen_t g_xcb_screen = { .root = 77 };
static xcb_setup_t g_xcb_setup;
static const xcb_setup_t *xcb_get_setup(xcb_connection_t *c)
	{ (void)c; return &g_xcb_setup; }
static xcb_screen_iterator_t xcb_setup_roots_iterator(const xcb_setup_t *s)
	{ (void)s; return (xcb_screen_iterator_t){ .data = &g_xcb_screen }; }

/* --- XWayland --- */

enum wlr_xwayland_surface_decorations {
	WLR_XWAYLAND_SURFACE_DECORATIONS_ALL = 0,
	WLR_XWAYLAND_SURFACE_DECORATIONS_NO_BORDER = 1,
	WLR_XWAYLAND_SURFACE_DECORATIONS_NO_TITLE = 2,
};

enum wlr_xwayland_icccm_input_model {
	WLR_ICCCM_INPUT_MODEL_NONE = 0,
	WLR_ICCCM_INPUT_MODEL_PASSIVE = 1,
	WLR_ICCCM_INPUT_MODEL_LOCAL = 2,
	WLR_ICCCM_INPUT_MODEL_GLOBAL = 3,
};

struct wlr_xwayland_surface {
	xcb_window_t window_id;
	bool override_redirect;
	xcb_atom_t *window_type;
	size_t window_type_len;
	xcb_icccm_wm_hints_t *hints;
	xcb_size_hints_t *size_hints;
	struct wlr_xwayland_surface *parent;
	bool modal;
	char *title, *class, *instance, *role;
	char *startup_id;
	pid_t pid;
	int16_t x, y;
	uint16_t width, height;
	uint32_t decorations;
	bool maximized_vert, maximized_horz, fullscreen;
	bool skip_taskbar, above, below;
	struct wlr_surface *surface;
	void *data;
	/* test knobs */
	enum wlr_xwayland_icccm_input_model input_model;
	bool or_wants_focus;
	struct {
		struct wl_signal destroy;
		struct wl_signal associate;
		struct wl_signal dissociate;
		struct wl_signal request_configure;
		struct wl_signal request_move;
		struct wl_signal request_resize;
		struct wl_signal request_maximize;
		struct wl_signal request_fullscreen;
		struct wl_signal request_minimize;
		struct wl_signal request_activate;
		struct wl_signal request_skip_taskbar;
		struct wl_signal request_above;
		struct wl_signal request_below;
		struct wl_signal set_title;
		struct wl_signal set_class;
		struct wl_signal set_role;
		struct wl_signal set_hints;
		struct wl_signal set_icon;
		struct wl_signal set_override_redirect;
		struct wl_signal set_geometry;
	} events;
};

struct wlr_xwayland_surface_configure_event {
	struct wlr_xwayland_surface *surface;
	int16_t x, y;
	uint16_t width, height;
	uint16_t mask;
};

struct wlr_xwayland_minimize_event {
	struct wlr_xwayland_surface *surface;
	bool minimize;
};

struct wlr_xwayland_resize_event {
	struct wlr_xwayland_surface *surface;
	uint32_t edges;
};

struct wlr_xwayland {
	char *display_name;
	struct {
		struct wl_signal new_surface;
		struct wl_signal ready;
	} events;
};

/* Recorded XWayland calls */
static int g_configure_count;
static int16_t g_cfg_x, g_cfg_y;
static uint16_t g_cfg_w, g_cfg_h;
static int g_activate_count, g_restack_count, g_close_count;
static bool g_last_activated;
static int g_set_max_count, g_set_full_count, g_set_min_count;
static bool g_last_max, g_last_full, g_last_min;

static struct wlr_xwayland *
wlr_xwayland_create(struct wl_display *d, void *c, bool lazy)
{
	(void)d; (void)c; (void)lazy;
	return NULL;
}
static void wlr_xwayland_destroy(struct wlr_xwayland *x) { (void)x; }
static void wlr_xwayland_set_seat(struct wlr_xwayland *x, struct wlr_seat *s)
	{ (void)x; (void)s; }
static xcb_connection_t *g_xwm_conn;	/* NULL: no property can be read */
static xcb_connection_t *
wlr_xwayland_get_xwm_connection(struct wlr_xwayland *x)
	{ (void)x; return g_xwm_conn; }

/* Whether the surface got a buffer before it was associated */
static bool g_surface_has_buffer;
static bool wlr_surface_has_buffer(struct wlr_surface *surface)
	{ (void)surface; return g_surface_has_buffer; }
static void wlr_surface_map(struct wlr_surface *surface)
{
	if (surface->mapped)
		return;
	surface->mapped = true;
	wl_signal_emit(&surface->events.map, NULL);
}

/* _NET_WM_ICON: no window has one here */
typedef struct { uint32_t *data; } xcb_ewmh_get_wm_icon_reply_t;
typedef struct {
	uint32_t width, height;
	uint32_t *data;
	unsigned int rem, index;
} xcb_ewmh_wm_icon_iterator_t;
static xcb_ewmh_wm_icon_iterator_t
xcb_ewmh_get_wm_icon_iterator(const xcb_ewmh_get_wm_icon_reply_t *r)
	{ xcb_ewmh_wm_icon_iterator_t it = { 0 }; (void)r; return it; }
static void xcb_ewmh_get_wm_icon_next(xcb_ewmh_wm_icon_iterator_t *it)
	{ (void)it; }
static void xcb_ewmh_get_wm_icon_reply_wipe(xcb_ewmh_get_wm_icon_reply_t *r)
	{ (void)r; }
static bool
wlr_xwayland_surface_fetch_icon(const struct wlr_xwayland_surface *xs,
	xcb_ewmh_get_wm_icon_reply_t *r)
	{ (void)xs; (void)r; return false; }

/* The default cursor of X11 windows */
struct wlr_buffer;
struct wlr_xcursor_manager;
struct wlr_xcursor_image {
	uint32_t width, height, hotspot_x, hotspot_y;
};
struct wlr_xcursor {
	unsigned int image_count;
	struct wlr_xcursor_image **images;
};
static struct wlr_xcursor *
wlr_xcursor_manager_get_xcursor(struct wlr_xcursor_manager *m,
	const char *name, float scale)
	{ (void)m; (void)name; (void)scale; return NULL; }
static bool wlr_xcursor_manager_load(struct wlr_xcursor_manager *m,
	float scale)
	{ (void)m; (void)scale; return true; }
static struct wlr_buffer *
wlr_xcursor_image_get_buffer(struct wlr_xcursor_image *image)
	{ (void)image; return NULL; }
static void
wlr_xwayland_set_cursor(struct wlr_xwayland *x, struct wlr_buffer *b,
	int32_t hotspot_x, int32_t hotspot_y)
	{ (void)x; (void)b; (void)hotspot_x; (void)hotspot_y; }

static void
wlr_xwayland_surface_configure(struct wlr_xwayland_surface *xs,
	int16_t x, int16_t y, uint16_t w, uint16_t h)
{
	/* Like wlroots, the surface learns its new geometry at once */
	xs->x = x;
	xs->y = y;
	xs->width = w;
	xs->height = h;
	g_configure_count++;
	g_cfg_x = x;
	g_cfg_y = y;
	g_cfg_w = w;
	g_cfg_h = h;
}

static void
wlr_xwayland_surface_activate(struct wlr_xwayland_surface *xs, bool a)
{
	(void)xs;
	g_activate_count++;
	g_last_activated = a;
}

static void
wlr_xwayland_surface_restack(struct wlr_xwayland_surface *xs,
	struct wlr_xwayland_surface *sibling, int mode)
{
	(void)xs; (void)sibling; (void)mode;
	g_restack_count++;
}

static void
wlr_xwayland_surface_close(struct wlr_xwayland_surface *xs)
{
	(void)xs;
	g_close_count++;
}

static void
wlr_xwayland_surface_set_maximized(struct wlr_xwayland_surface *xs,
	bool horz, bool vert)
{
	(void)xs;
	g_set_max_count++;
	g_last_max = horz && vert;
}

static void
wlr_xwayland_surface_set_fullscreen(struct wlr_xwayland_surface *xs, bool f)
{
	(void)xs;
	g_set_full_count++;
	g_last_full = f;
}

static void
wlr_xwayland_surface_set_minimized(struct wlr_xwayland_surface *xs, bool m)
{
	(void)xs;
	g_set_min_count++;
	g_last_min = m;
}

static enum wlr_xwayland_icccm_input_model
wlr_xwayland_surface_icccm_input_model(const struct wlr_xwayland_surface *xs)
{
	return xs->input_model;
}

static bool
wlr_xwayland_surface_override_redirect_wants_focus(
	const struct wlr_xwayland_surface *xs)
{
	return xs->or_wants_focus;
}

/* --- Scene and seat --- */

#define MAX_TREES 64
static struct wlr_scene_tree g_trees[MAX_TREES];
static int g_tree_next;
static int g_tree_destroy_count;

static struct wlr_scene_tree *
new_tree(struct wlr_scene_tree *parent)
{
	assert(g_tree_next < MAX_TREES);
	struct wlr_scene_tree *t = &g_trees[g_tree_next++];
	memset(t, 0, sizeof(*t));
	t->node.parent = parent;
	t->node.enabled = true;
	return t;
}

static struct wlr_scene_tree *
wlr_scene_subsurface_tree_create(struct wlr_scene_tree *parent,
	struct wlr_surface *surface)
{
	(void)surface;
	return new_tree(parent);
}

static void
wlr_scene_node_reparent(struct wlr_scene_node *node,
	struct wlr_scene_tree *parent)
{
	node->parent = parent;
}

static int g_place_above, g_place_below;

static void
wlr_scene_node_place_above(struct wlr_scene_node *node,
	struct wlr_scene_node *sibling)
{
	(void)node; (void)sibling;
	g_place_above++;
}

static void
wlr_scene_node_place_below(struct wlr_scene_node *node,
	struct wlr_scene_node *sibling)
{
	(void)node; (void)sibling;
	g_place_below++;
}

static void
wlr_scene_node_set_position(struct wlr_scene_node *node, int x, int y)
{
	node->x = x;
	node->y = y;
}

/* Layout coordinates: sum of positions up the tree */
static bool
wlr_scene_node_coords(struct wlr_scene_node *node, int *lx, int *ly)
{
	int x = 0, y = 0;
	bool enabled = true;
	for (struct wlr_scene_node *n = node; n;
	     n = n->parent ? &n->parent->node : NULL) {
		x += n->x;
		y += n->y;
		enabled &= n->enabled;
	}
	*lx = x;
	*ly = y;
	return enabled;
}

static struct wlr_keyboard g_keyboard;
static struct wlr_surface *g_kb_enter_surface;
static int g_kb_clear_count;

static struct wlr_keyboard *
wlr_seat_get_keyboard(struct wlr_seat *seat)
{
	(void)seat;
	return &g_keyboard;
}

static void
wlr_seat_keyboard_notify_enter(struct wlr_seat *seat,
	struct wlr_surface *surface, uint32_t *keycodes, size_t n,
	struct wlr_keyboard_modifiers *mods)
{
	(void)keycodes; (void)n; (void)mods;
	seat->keyboard_state.focused_surface = surface;
	g_kb_enter_surface = surface;
}

static void
wlr_seat_keyboard_notify_clear_focus(struct wlr_seat *seat)
{
	seat->keyboard_state.focused_surface = NULL;
	g_kb_clear_count++;
}

#define WM_SESSION_LOCK_H
struct wm_server;
static bool g_session_locked;
static bool wm_session_is_locked(struct wm_server *s)
	{ (void)s; return g_session_locked; }

/* --- fluxland types (must match view.h / test_server.h / xwayland.h) --- */

enum wm_cursor_mode {
	WM_CURSOR_PASSTHROUGH = 0,
	WM_CURSOR_MOVE,
	WM_CURSOR_RESIZE,
	WM_CURSOR_TABBING,
};

enum wm_view_layer {
	WM_LAYER_DESKTOP = 0,
	WM_LAYER_BELOW,
	WM_LAYER_NORMAL,
	WM_LAYER_ABOVE,
};

enum wm_view_type {
	WM_VIEW_XDG,
	WM_VIEW_XWAYLAND,
};

struct wm_view;

struct wm_size_hints {
	int min_w, min_h, max_w, max_h;
	int base_w, base_h;
	int inc_w, inc_h;
	int min_aspect_x, min_aspect_y, max_aspect_x, max_aspect_y;
};
struct wm_view_impl {
	struct wlr_surface *(*surface)(struct wm_view *view);
	void (*content_geometry)(struct wm_view *view, struct wlr_box *geo);
	void (*set_size)(struct wm_view *view, int width, int height);
	void (*moved)(struct wm_view *view);
	void (*set_activated)(struct wm_view *view, bool activated);
	void (*set_maximized)(struct wm_view *view, bool maximized);
	void (*set_fullscreen)(struct wm_view *view, bool fullscreen);
	void (*set_tiled)(struct wm_view *view, uint32_t edges);
	void (*close)(struct wm_view *view);
	struct wl_client *(*client)(struct wm_view *view);
	pid_t (*pid)(struct wm_view *view);
	struct wm_view *(*parent)(struct wm_view *view);
	void (*set_minimized)(struct wm_view *view, bool minimized);
	void (*size_hints)(struct wm_view *view, struct wm_size_hints *hints);
	bool (*get_xprop)(struct wm_view *view, const char *name, char *buf,
		size_t len);
	void (*set_xprop)(struct wm_view *view, const char *name,
		const char *value);
};

struct wm_decoration { int dummy; };
struct wm_tab_group { int dummy; };

struct wm_view {
	struct wl_list link;
	struct wm_server *server;
	enum wm_view_type type;
	const struct wm_view_impl *impl;
	struct wlr_xwayland_surface *xsurface;
	struct wlr_scene_tree *scene_tree;
	int x, y;
	bool maximized, fullscreen, sticky;
	bool mapped, docked, urgent;
	bool no_decoration, no_focus, focus_hidden, icon_hidden;
	int deco_hint;
	bool rule_placed;
	bool motif_buttons_set;
	uint32_t motif_decor;
	enum wm_view_layer layer;
	char *title, *app_id, *instance, *role;
	struct wm_decoration *decoration;
	struct wm_tab_group *tab_group;
};

struct wm_xwayland_atoms {
	xcb_atom_t net_wm_window_type_normal;
	xcb_atom_t net_wm_window_type_dialog;
	xcb_atom_t net_wm_window_type_utility;
	xcb_atom_t net_wm_window_type_toolbar;
	xcb_atom_t net_wm_window_type_splash;
	xcb_atom_t net_wm_window_type_menu;
	xcb_atom_t net_wm_window_type_dropdown_menu;
	xcb_atom_t net_wm_window_type_popup_menu;
	xcb_atom_t net_wm_window_type_tooltip;
	xcb_atom_t net_wm_window_type_notification;
	xcb_atom_t net_wm_window_type_combo;
	xcb_atom_t net_wm_window_type_dnd;
	xcb_atom_t net_wm_window_type_dock;
	xcb_atom_t net_wm_window_type_desktop;
	xcb_atom_t motif_wm_hints;
	xcb_atom_t net_frame_extents;
};

enum wm_decor_preset {
	WM_DECOR_NORMAL, WM_DECOR_NONE, WM_DECOR_BORDER, WM_DECOR_TAB,
	WM_DECOR_TINY, WM_DECOR_TOOL,
};

enum wm_xw_window_class {
	WM_XW_MANAGED,
	WM_XW_FLOATING,
	WM_XW_SPLASH,
	WM_XW_POPUP,
	WM_XW_DOCK,
	WM_XW_DESKTOP,
	WM_XW_UNMANAGED,
};

struct wm_slit { int dummy; };
struct wm_toolbar { int dummy; };
struct wm_style { int dummy; };

struct wm_server {
	struct wl_display *wl_display;
	struct wm_config *config;
	void *compositor;
	struct wlr_seat *seat;
	struct wlr_xcursor_manager *cursor_mgr;
	struct wm_view *focused_view;
	struct wl_list views;
	struct wl_list xwayland_unmanaged;
	struct wm_xwayland_atoms xwayland_atoms;
	struct wlr_xwayland *xwayland;
	struct wl_listener xwayland_new_surface;
	struct wl_listener xwayland_ready;
	struct wlr_scene_tree *xdg_popup_tree;
	struct wlr_scene_tree *xwayland_override_tree;
	struct wm_slit *slit;
	struct wm_toolbar *toolbar;
	struct wm_style *style;
};

/* protocols.h: the user's xdg-activation tokens; "good" is one */
static int g_token_consumed;
static bool
wm_activation_token_consume(struct wm_server *server, const char *name)
{
	(void)server;
	if (!name || strcmp(name, "good") != 0)
		return false;
	g_token_consumed++;
	return true;
}


/* Prototypes xwayland.h would provide */
enum wm_xw_window_class wm_xwayland_classify(
	struct wlr_xwayland_surface *xsurface,
	const struct wm_xwayland_atoms *atoms);
void wm_xwayland_init(struct wm_server *server);
void wm_xwayland_finish(struct wm_server *server);
void wm_xwayland_sync_positions(struct wm_server *server);

/* --- view.c and friends, recorded --- */

static struct wm_server test_server;
static struct wlr_seat seat;
static struct wlr_scene_tree popup_tree;
static struct wlr_scene_tree override_tree;
static struct wm_slit slit;

static int g_map_common_count, g_unmap_common_count;
static int g_destroy_common_count;
static bool g_map_want_max, g_map_want_full;
static int g_toggle_max_count, g_toggle_full_count;
static int g_minimize_count, g_unminimize_count;
static int g_focus_count;
static struct wm_view *g_focus_view;
static int g_interactive_count;
static enum wm_cursor_mode g_interactive_mode;
static uint32_t g_interactive_edges;
static int g_slit_add_count;
static int g_refresh_geometry_count;
#define WM_ICON_SIZE 32
static cairo_surface_t *wm_icon_scale(cairo_surface_t *src, int size)
	{ (void)src; (void)size; return NULL; }
static void wm_view_set_icon(struct wm_view *view, struct _cairo_surface *icon,
	bool from_client)
	{ (void)view; (void)icon; (void)from_client; }

static int g_iconbar_count;

bool
wm_view_init_common(struct wm_view *view, struct wm_server *srv)
{
	view->server = srv;
	view->layer = WM_LAYER_NORMAL;
	view->scene_tree = new_tree(NULL);
	view->scene_tree->node.enabled = false;
	wl_list_insert(&srv->views, &view->link);
	return true;
}

void
wm_view_map_common(struct wm_view *view, bool want_max, bool want_full)
{
	view->mapped = true;
	view->scene_tree->node.enabled = true;
	g_map_common_count++;
	g_map_want_max = want_max;
	g_map_want_full = want_full;
}

static int g_frame_top, g_frame_bottom, g_frame_left, g_frame_right;
void
wm_view_frame_extents(struct wm_view *view, int *top, int *bottom,
	int *left, int *right)
{
	(void)view;
	*top = g_frame_top;
	*bottom = g_frame_bottom;
	*left = g_frame_left;
	*right = g_frame_right;
}

void
wm_view_unmap_common(struct wm_view *view)
{
	view->mapped = false;
	view->scene_tree->node.enabled = false;
	g_unmap_common_count++;
}

void
wm_view_destroy_common(struct wm_view *view)
{
	wl_list_remove(&view->link);
	free(view->title);
	free(view->app_id);
	free(view->instance);
	free(view->role);
	g_destroy_common_count++;
}

void
wm_view_set_title(struct wm_view *view, const char *title)
{
	free(view->title);
	view->title = title ? strdup(title) : NULL;
}

void
wm_view_set_app_id(struct wm_view *view, const char *app_id)
{
	free(view->app_id);
	view->app_id = app_id ? strdup(app_id) : NULL;
}

void
wm_view_move(struct wm_view *view, int x, int y)
{
	view->x = x;
	view->y = y;
	wlr_scene_node_set_position(&view->scene_tree->node, x, y);
	if (view->impl->moved)
		view->impl->moved(view);
}

struct wlr_surface *
wm_view_surface(struct wm_view *view)
{
	return view->impl->surface(view);
}

void
wm_view_toggle_maximize(struct wm_view *view)
{
	view->maximized = !view->maximized;
	g_toggle_max_count++;
}

void
wm_view_toggle_fullscreen(struct wm_view *view)
{
	view->fullscreen = !view->fullscreen;
	g_toggle_full_count++;
}

void
wm_view_set_maximized_state(struct wm_view *view, bool m)
{
	view->impl->set_maximized(view, m);
}

bool
wm_view_own_geometry(struct wm_view *view, struct wlr_box *geo)
{
	*geo = (struct wlr_box){ view->x, view->y, 640, 480 };
	return view->fullscreen;
}

void
wm_view_set_fullscreen_state(struct wm_view *view, bool f)
{
	view->impl->set_fullscreen(view, f);
}

void
wm_view_minimize(struct wm_view *view)
{
	view->scene_tree->node.enabled = false;
	g_minimize_count++;
}

void
wm_view_unminimize(struct wm_view *view)
{
	view->scene_tree->node.enabled = true;
	g_unminimize_count++;
}

void wm_focus_view(struct wm_view *view, struct wlr_surface *surface);
void wm_toolbar_update_iconbar(struct wm_toolbar *toolbar);

void
wm_view_set_layer(struct wm_view *view, enum wm_view_layer layer)
{
	view->layer = layer;
}

void
wm_view_set_urgent(struct wm_view *view, bool urgent)
{
	view->urgent = urgent;
	wm_toolbar_update_iconbar(view->server->toolbar);
}

/* view_focus.c's policy, reduced to what the X11 backend decides */
static bool g_last_activate_allowed;
bool
wm_view_request_activate(struct wm_view *view, bool allowed)
{
	g_last_activate_allowed = allowed;
	if (!allowed) {
		wm_view_set_urgent(view, true);
		return false;
	}
	if (!view->scene_tree->node.enabled)
		wm_view_unminimize(view);
	else
		wm_focus_view(view, NULL);
	return true;
}

void
wm_focus_view(struct wm_view *view, struct wlr_surface *surface)
{
	(void)surface;
	test_server.focused_view = view;
	g_focus_count++;
	g_focus_view = view;
}

void
wm_view_begin_interactive(struct wm_view *view, enum wm_cursor_mode mode,
	uint32_t edges)
{
	(void)view;
	g_interactive_count++;
	g_interactive_mode = mode;
	g_interactive_edges = edges;
}

void
wm_decoration_refresh_geometry(struct wm_decoration *d, struct wm_style *s)
{
	(void)d; (void)s;
	g_refresh_geometry_count++;
}

void wm_decoration_destroy(struct wm_decoration *d) { (void)d; }

struct wm_view *
wm_tab_group_remove(struct wm_view *view)
{
	view->tab_group = NULL;
	return NULL;
}

void
wm_toolbar_update_iconbar(struct wm_toolbar *t)
{
	(void)t;
	g_iconbar_count++;
}

struct wm_slit_client;
struct wm_slit_client *
wm_slit_add_client(struct wm_slit *s, void *surface)
{
	(void)s; (void)surface;
	g_slit_add_count++;
	return NULL;
}

int setenv(const char *name, const char *value, int overwrite);

/* cursor.c */
static void wm_cursor_rebase(struct wm_server *s) { (void)s; }
static void wm_pseudo_update(struct wm_view *v) { (void)v; }

/* xwayland_shape.c has its own tests; the surfaces here are unshaped: its
 * stand-in only keeps the tree a window is shown in */
struct wm_xshape { struct wlr_scene_tree *tree; };
static struct wm_xshape *wm_xshape_create(struct wm_server *s,
	struct wlr_xwayland_surface *x)
{ (void)s; (void)x; return calloc(1, sizeof(struct wm_xshape)); }
static void wm_xshape_destroy(struct wm_xshape *x) { free(x); }
static struct wlr_scene_tree *wm_xshape_show(struct wm_xshape *x,
	struct wlr_scene_tree *parent)
{ x->tree = wlr_scene_subsurface_tree_create(parent, NULL); return x->tree; }
static void wm_xshape_hide(struct wm_xshape *x)
{
	if (x->tree)
		g_tree_destroy_count++;
	x->tree = NULL;
}
static struct wlr_scene_tree *wm_xshape_tree(const struct wm_xshape *x)
{ return x ? x->tree : NULL; }
static void wm_xshape_init(struct wm_server *s) { (void)s; }
static void wm_xshape_finish(struct wm_server *s) { (void)s; }

/* rules.c: an apps entry holding a new window's geometry */
static bool g_hold_pos, g_hold_size;
static void
wm_view_rule_holds_geometry(struct wm_view *v, bool *pos, bool *size)
	{ (void)v; *pos = g_hold_pos; *size = g_hold_size; }

#include "xwayland.c"

/* --- Fixture --- */

#define ATOM_NORMAL 101
#define ATOM_DIALOG 102
#define ATOM_SPLASH 103
#define ATOM_TOOLTIP 104
#define ATOM_DOCK 105
#define ATOM_DESKTOP 106
#define ATOM_NOTIFICATION 107
#define ATOM_UTILITY 108
#define ATOM_POPUP_MENU 109

static void
reset(void)
{
	memset(&test_server, 0, sizeof(test_server));
	memset(&seat, 0, sizeof(seat));
	memset(&popup_tree, 0, sizeof(popup_tree));
	popup_tree.node.enabled = true;
	memset(&override_tree, 0, sizeof(override_tree));
	override_tree.node.enabled = true;
	test_server.seat = &seat;
	test_server.xdg_popup_tree = &popup_tree;
	test_server.xwayland_override_tree = &override_tree;
	test_server.slit = &slit;
	wl_list_init(&test_server.views);
	wl_list_init(&test_server.xwayland_unmanaged);
	struct wm_xwayland_atoms *a = &test_server.xwayland_atoms;
	a->net_wm_window_type_normal = ATOM_NORMAL;
	a->net_wm_window_type_dialog = ATOM_DIALOG;
	a->net_wm_window_type_splash = ATOM_SPLASH;
	a->net_wm_window_type_tooltip = ATOM_TOOLTIP;
	a->net_wm_window_type_dock = ATOM_DOCK;
	a->net_wm_window_type_desktop = ATOM_DESKTOP;
	a->net_wm_window_type_notification = ATOM_NOTIFICATION;
	a->net_wm_window_type_utility = ATOM_UTILITY;
	a->net_wm_window_type_popup_menu = ATOM_POPUP_MENU;
	a->net_frame_extents = ATOM_FRAME_EXTENTS;

	g_tree_next = 0;
	g_tree_destroy_count = 0;
	g_configure_count = 0;
	g_activate_count = g_restack_count = g_close_count = 0;
	g_set_max_count = g_set_full_count = g_set_min_count = 0;
	g_map_common_count = g_unmap_common_count = 0;
	g_destroy_common_count = 0;
	g_toggle_max_count = g_toggle_full_count = 0;
	g_minimize_count = g_unminimize_count = 0;
	g_focus_count = 0;
	g_focus_view = NULL;
	g_interactive_count = 0;
	g_slit_add_count = 0;
	g_refresh_geometry_count = 0;
	g_iconbar_count = 0;
	g_kb_enter_surface = NULL;
	g_kb_clear_count = 0;
	g_surface_has_buffer = false;
}

struct fake_x11 {
	struct wlr_xwayland_surface xs;
	struct wlr_surface surface;
	xcb_atom_t types[4];
	xcb_icccm_wm_hints_t hints;
	xcb_size_hints_t size_hints;
};

static void
fake_init(struct fake_x11 *f, bool override_redirect)
{
	memset(f, 0, sizeof(*f));
	f->xs.override_redirect = override_redirect;
	f->xs.width = 400;
	f->xs.height = 300;
	f->xs.pid = 1000;
	f->xs.input_model = WLR_ICCCM_INPUT_MODEL_PASSIVE;
	wl_signal_init(&f->xs.events.destroy);
	wl_signal_init(&f->xs.events.associate);
	wl_signal_init(&f->xs.events.dissociate);
	wl_signal_init(&f->xs.events.request_configure);
	wl_signal_init(&f->xs.events.request_move);
	wl_signal_init(&f->xs.events.request_resize);
	wl_signal_init(&f->xs.events.request_maximize);
	wl_signal_init(&f->xs.events.request_fullscreen);
	wl_signal_init(&f->xs.events.request_minimize);
	wl_signal_init(&f->xs.events.request_activate);
	wl_signal_init(&f->xs.events.request_skip_taskbar);
	wl_signal_init(&f->xs.events.request_above);
	wl_signal_init(&f->xs.events.request_below);
	wl_signal_init(&f->xs.events.set_title);
	wl_signal_init(&f->xs.events.set_class);
	wl_signal_init(&f->xs.events.set_role);
	wl_signal_init(&f->xs.events.set_hints);
	wl_signal_init(&f->xs.events.set_icon);
	wl_signal_init(&f->xs.events.set_override_redirect);
	wl_signal_init(&f->xs.events.set_geometry);
	wl_signal_init(&f->surface.events.map);
	wl_signal_init(&f->surface.events.unmap);
	wl_signal_init(&f->surface.events.commit);
}

static void
fake_set_type(struct fake_x11 *f, xcb_atom_t type)
{
	f->types[0] = type;
	f->xs.window_type = f->types;
	f->xs.window_type_len = 1;
}

/* new_surface + associate (+ map) as XWayland would */
static void
fake_create(struct fake_x11 *f)
{
	handle_xwayland_new_surface(&test_server.xwayland_new_surface, &f->xs);
	f->xs.surface = &f->surface;
	wl_signal_emit(&f->xs.events.associate, NULL);
}

static void
fake_map(struct fake_x11 *f)
{
	f->surface.mapped = true;
	wl_signal_emit(&f->surface.events.map, NULL);
}

static void
fake_unmap(struct fake_x11 *f)
{
	f->surface.mapped = false;
	wl_signal_emit(&f->surface.events.unmap, NULL);
}

static void
fake_destroy(struct fake_x11 *f)
{
	f->xs.surface = NULL;
	wl_signal_emit(&f->xs.events.dissociate, NULL);
	wl_signal_emit(&f->xs.events.destroy, NULL);
}

static struct wm_view *
view_of(struct fake_x11 *f)
{
	struct wm_xwayland_view *xview = f->xs.data;
	return xview ? &xview->view : NULL;
}

/* --- Classification --- */

static void
test_classify(void)
{
	reset();
	struct fake_x11 f;
	const struct wm_xwayland_atoms *a = &test_server.xwayland_atoms;

	fake_init(&f, true);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_UNMANAGED);

	fake_init(&f, false);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_MANAGED);
	fake_set_type(&f, ATOM_NORMAL);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_MANAGED);
	fake_set_type(&f, ATOM_DOCK);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_DOCK);
	fake_set_type(&f, ATOM_DESKTOP);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_DESKTOP);
	fake_set_type(&f, ATOM_TOOLTIP);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_POPUP);
	fake_set_type(&f, ATOM_NOTIFICATION);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_POPUP);
	fake_set_type(&f, ATOM_POPUP_MENU);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_POPUP);
	fake_set_type(&f, ATOM_SPLASH);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_SPLASH);
	fake_set_type(&f, ATOM_DIALOG);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_FLOATING);
	fake_set_type(&f, ATOM_UTILITY);
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_FLOATING);

	/* Transient or modal without a type: floating */
	struct fake_x11 parent;
	fake_init(&parent, false);
	fake_init(&f, false);
	f.xs.parent = &parent.xs;
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_FLOATING);
	fake_init(&f, false);
	f.xs.modal = true;
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_FLOATING);

	/* An unresolved atom (XCB_ATOM_NONE) never matches */
	fake_init(&f, false);
	fake_set_type(&f, XCB_ATOM_NONE);
	test_server.xwayland_atoms.net_wm_window_type_dock = XCB_ATOM_NONE;
	assert(wm_xwayland_classify(&f.xs, a) == WM_XW_MANAGED);
	printf("  PASS: classify\n");
}

/* --- Routing --- */

static void
test_new_surface_routing(void)
{
	reset();
	struct fake_x11 managed, or;
	fake_init(&managed, false);
	fake_init(&or, true);
	fake_create(&managed);
	fake_create(&or);

	struct wm_view *v = view_of(&managed);
	assert(v && v->type == WM_VIEW_XWAYLAND);
	assert(v->impl == &xwayland_view_impl);
	assert(v->xsurface == &managed.xs);
	assert(wl_list_length(&test_server.views) == 1);
	assert(wl_list_length(&test_server.xwayland_unmanaged) == 1);

	fake_destroy(&managed);
	fake_destroy(&or);
	assert(wl_list_length(&test_server.views) == 0);
	assert(wl_list_length(&test_server.xwayland_unmanaged) == 0);
	assert(g_destroy_common_count == 1);
	printf("  PASS: new_surface_routing\n");
}

/* --- Map --- */

static void
test_map_normal_window(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	f.xs.title = "Terminal";
	f.xs.class = "XTerm";
	f.xs.instance = "xterm";
	f.xs.role = "main";
	f.xs.x = 300;
	f.xs.y = 200;
	fake_create(&f);
	fake_map(&f);

	struct wm_view *v = view_of(&f);
	assert(g_map_common_count == 1);
	assert(v->mapped);
	assert(strcmp(v->title, "Terminal") == 0);
	assert(strcmp(v->app_id, "XTerm") == 0);
	assert(strcmp(v->instance, "xterm") == 0);
	assert(strcmp(v->role, "main") == 0);
	assert(!v->no_decoration && !v->no_focus);
	/* No USPosition/PPosition: placement decides */
	assert(v->x == 0 && v->y == 0);
	assert(!g_map_want_max && !g_map_want_full);

	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: map_normal_window\n");
}

static void
test_map_keeps_client_position(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	f.xs.x = 300;
	f.xs.y = 200;
	f.size_hints.flags = XCB_ICCCM_SIZE_HINT_US_POSITION;
	f.xs.size_hints = &f.size_hints;
	f.xs.maximized_vert = f.xs.maximized_horz = true;
	f.xs.fullscreen = true;
	fake_create(&f);
	fake_map(&f);

	struct wm_view *v = view_of(&f);
	assert(v->x == 300 && v->y == 200);
	assert(g_map_want_max && g_map_want_full);

	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: map_keeps_client_position\n");
}

static void
test_map_window_types(void)
{
	struct { xcb_atom_t type; bool deco; bool focus; bool hidden;
		enum wm_view_layer layer; bool sticky; } cases[] = {
		{ ATOM_SPLASH,  false, true,  true,  WM_LAYER_NORMAL,  false },
		{ ATOM_TOOLTIP, false, false, true,  WM_LAYER_ABOVE,   false },
		{ ATOM_DESKTOP, false, true,  true,  WM_LAYER_DESKTOP, true },
		{ ATOM_DIALOG,  true,  true,  false, WM_LAYER_NORMAL,  false },
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		reset();
		struct fake_x11 f;
		fake_init(&f, false);
		fake_set_type(&f, cases[i].type);
		fake_create(&f);
		fake_map(&f);
		struct wm_view *v = view_of(&f);
		assert(v->no_decoration == !cases[i].deco);
		assert(v->no_focus == !cases[i].focus);
		assert(v->focus_hidden == cases[i].hidden);
		assert(v->icon_hidden == cases[i].hidden);
		assert(v->layer == cases[i].layer);
		assert(v->sticky == cases[i].sticky);
		fake_unmap(&f);
		fake_destroy(&f);
	}
	printf("  PASS: map_window_types\n");
}

static void
test_map_motif_and_input_model(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	f.xs.decorations = WLR_XWAYLAND_SURFACE_DECORATIONS_NO_TITLE |
		WLR_XWAYLAND_SURFACE_DECORATIONS_NO_BORDER;
	f.xs.input_model = WLR_ICCCM_INPUT_MODEL_NONE;
	fake_create(&f);
	fake_map(&f);
	struct wm_view *v = view_of(&f);
	assert(v->no_decoration);
	assert(v->no_focus);
	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: map_motif_and_input_model\n");
}

/*
 * Motif's decorations name the parts it wants: no title and no border is no
 * frame; no title only, a border; no border only, a title.
 */
static void
test_map_motif_partial_frames(void)
{
	static const struct {
		uint32_t bits;
		bool none;
		int hint;
	} cases[] = {
		{ 0, false, WM_DECOR_NORMAL },
		{ WLR_XWAYLAND_SURFACE_DECORATIONS_NO_TITLE, false,
			WM_DECOR_BORDER },
		{ WLR_XWAYLAND_SURFACE_DECORATIONS_NO_BORDER, false,
			WM_DECOR_TINY },
		{ WLR_XWAYLAND_SURFACE_DECORATIONS_NO_TITLE |
		  WLR_XWAYLAND_SURFACE_DECORATIONS_NO_BORDER, true,
			WM_DECOR_NORMAL },
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		reset();
		struct fake_x11 f;
		fake_init(&f, false);
		f.xs.decorations = cases[i].bits;
		fake_create(&f);
		fake_map(&f);
		struct wm_view *v = view_of(&f);
		assert(v->no_decoration == cases[i].none);
		if (!cases[i].none)
			assert(v->deco_hint == cases[i].hint);
		fake_unmap(&f);
		fake_destroy(&f);
	}
	printf("  PASS: map_motif_partial_frames\n");
}

/*
 * The buttons Motif's decorations ask for (minimize 32, maximize 64, menu
 * 16): read at the map, from _MOTIF_WM_HINTS.
 */
static void
test_map_motif_buttons(void)
{
	static xcb_connection_t *conn_token = (void *)&conn_token;
	static struct wlr_xwayland fake_xwayland;
	g_xwm_conn = conn_token;

	/* flags, functions, decorations, input mode, status */
	uint32_t title_only[5] = { 2, 0, 8, 0, 0 };
	uint32_t with_min[5] = { 2, 0, 8 | 32, 0, 0 };
	uint32_t all[5] = { 2, 0, 1, 0, 0 };
	uint32_t no_decor_flag[5] = { 1, 0, 8, 0, 0 };
	const struct {
		uint32_t *prop;
		bool set;
		uint32_t decor;
	} cases[] = {
		{ title_only, true, 8 },
		{ with_min, true, 8 | 32 },
		{ all, false, 0 },		/* everything: nothing to drop */
		{ no_decor_flag, false, 0 },	/* it says nothing of them */
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		reset();
		test_server.xwayland = &fake_xwayland;
		test_server.xwayland_atoms.motif_wm_hints = 77;
		memcpy(g_xprop_value, cases[i].prop, 20);
		g_xprop_len = 20;
		struct fake_x11 f;
		fake_init(&f, false);
		fake_create(&f);
		fake_map(&f);
		struct wm_view *v = view_of(&f);
		assert(v->motif_buttons_set == cases[i].set);
		if (cases[i].set)
			assert(v->motif_decor == cases[i].decor);
		fake_unmap(&f);
		fake_destroy(&f);
	}

	/* No property at all */
	reset();
	test_server.xwayland = &fake_xwayland;
	test_server.xwayland_atoms.motif_wm_hints = 77;
	g_xprop_len = -1;
	struct fake_x11 f;
	fake_init(&f, false);
	fake_create(&f);
	fake_map(&f);
	assert(!view_of(&f)->motif_buttons_set);
	fake_unmap(&f);
	fake_destroy(&f);

	g_xwm_conn = NULL;
	printf("  PASS: map_motif_buttons\n");
}

static void
test_map_dockapps_go_to_slit(void)
{
	reset();
	struct fake_x11 dock, withdrawn;
	fake_init(&dock, false);
	fake_set_type(&dock, ATOM_DOCK);
	fake_init(&withdrawn, false);
	withdrawn.hints.flags = XCB_ICCCM_WM_HINT_STATE;
	withdrawn.hints.initial_state = XCB_ICCCM_WM_STATE_WITHDRAWN;
	withdrawn.xs.hints = &withdrawn.hints;
	fake_create(&dock);
	fake_create(&withdrawn);
	fake_map(&dock);
	fake_map(&withdrawn);
	assert(g_slit_add_count == 2);
	assert(g_map_common_count == 0);
	assert(view_of(&dock)->docked && view_of(&withdrawn)->docked);

	/* Without a slit they're ordinary windows */
	reset();
	test_server.slit = NULL;
	fake_init(&dock, false);
	fake_set_type(&dock, ATOM_DOCK);
	fake_create(&dock);
	fake_map(&dock);
	assert(g_slit_add_count == 0 && g_map_common_count == 1);
	fake_unmap(&dock);
	fake_destroy(&dock);
	printf("  PASS: map_dockapps_go_to_slit\n");
}

/*
 * Xwayland commits a window's first buffer when the X window is mapped,
 * which can be before the surface is associated; wlroots then never maps
 * it, and a window that isn't redrawn (a dialog) stays invisible.
 */
static void
test_associate_after_commit_maps(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	f.xs.title = "Quit";
	f.xs.class = "Toplevel";
	g_surface_has_buffer = true;
	fake_create(&f);

	/* No map event came from wlroots: associating mapped it */
	assert(f.surface.mapped);
	assert(g_map_common_count == 1);
	assert(view_of(&f)->mapped);

	fake_unmap(&f);
	assert(g_unmap_common_count == 1);
	fake_destroy(&f);
	printf("  PASS: associate_after_commit_maps\n");
}

static void
test_associate_without_buffer_waits(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	f.xs.title = "Terminal";
	fake_create(&f);

	/* Nothing to show yet: it waits for the surface's own map */
	assert(!f.surface.mapped);
	assert(g_map_common_count == 0);
	assert(!view_of(&f)->mapped);

	fake_map(&f);
	assert(g_map_common_count == 1);
	assert(view_of(&f)->mapped);

	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: associate_without_buffer_waits\n");
}

static void
test_unmanaged_associate_after_commit_maps(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, true);
	g_surface_has_buffer = true;
	fake_create(&f);

	/* An X11 popup menu or tooltip the same way */
	assert(f.surface.mapped);

	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: unmanaged_associate_after_commit_maps\n");
}

static void
test_unmap_and_remap(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	fake_create(&f);
	fake_map(&f);
	struct wm_view *v = view_of(&f);
	int trees_before = g_tree_destroy_count;
	fake_unmap(&f);
	assert(g_unmap_common_count == 1);
	assert(!v->mapped);
	assert(g_tree_destroy_count == trees_before + 1);

	/* X11 windows can come back (withdraw + map) */
	fake_map(&f);
	assert(g_map_common_count == 2);
	assert(v->mapped);
	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: unmap_and_remap\n");
}

/* --- Configure requests --- */

static void
emit_configure(struct fake_x11 *f, int x, int y, int w, int h,
	uint16_t mask)
{
	struct wlr_xwayland_surface_configure_event ev = {
		.surface = &f->xs, .x = x, .y = y, .width = w, .height = h,
		.mask = mask,
	};
	wl_signal_emit(&f->xs.events.request_configure, &ev);
}

static void
test_configure_before_map(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	fake_create(&f);
	emit_configure(&f, 10, 20, 640, 480, 0);
	assert(g_configure_count == 1);
	assert(g_cfg_x == 10 && g_cfg_y == 20);
	assert(g_cfg_w == 640 && g_cfg_h == 480);
	fake_destroy(&f);
	printf("  PASS: configure_before_map\n");
}

static void
test_configure_mapped(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	fake_create(&f);
	fake_map(&f);
	struct wm_view *v = view_of(&f);
	struct wm_xwayland_view *xview = f.xs.data;

	/* Frame at (100, 50); client area offset by the decoration */
	wm_view_move(v, 100, 50);
	wlr_scene_node_set_position(&xview->surface_tree->node, 1, 19);
	wm_xwayland_sync_positions(&test_server);
	assert(f.xs.x == 101 && f.xs.y == 69);

	/* Size-only request: honoured where the window is */
	g_configure_count = 0;
	emit_configure(&f, 0, 0, 500, 350, 0);
	assert(g_configure_count == 1);
	assert(g_cfg_x == 101 && g_cfg_y == 69);
	assert(g_cfg_w == 500 && g_cfg_h == 350);

	/* Move request: where the frame's corner goes (NorthWest gravity) */
	emit_configure(&f, 300, 200, 500, 350,
		XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y);
	assert(v->x == 300 && v->y == 200);
	assert(g_cfg_x == 301 && g_cfg_y == 219);

	/* Maximized windows keep the geometry we gave them */
	v->maximized = true;
	emit_configure(&f, 0, 0, 10, 10, 0);
	assert(g_cfg_w == 500 && g_cfg_h == 350);
	v->maximized = false;

	/* Just opened with a remembered position and size: the program's
	 * own move and resize don't take (configureRequestEvent) */
	f.xs.width = 500;
	f.xs.height = 350;
	g_hold_pos = g_hold_size = true;
	emit_configure(&f, 11, 12, 20, 30,
		XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y);
	assert(v->x == 300 && v->y == 200);
	assert(g_cfg_w == 500 && g_cfg_h == 350);
	/* Only the position held: the size goes through */
	g_hold_size = false;
	emit_configure(&f, 11, 12, 640, 480,
		XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y);
	assert(v->x == 300 && g_cfg_w == 640 && g_cfg_h == 480);
	g_hold_pos = false;

	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: configure_mapped\n");
}

/* --- The frame's size, and what a position is of --- */

static void
set_frame(int top, int bottom, int left, int right)
{
	g_frame_top = top;
	g_frame_bottom = bottom;
	g_frame_left = left;
	g_frame_right = right;
}

static void
test_frame_extents_told(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	fake_create(&f);
	static xcb_connection_t *conn_token = (void *)&conn_token;
	static struct wlr_xwayland fake_xwayland;
	g_xwm_conn = conn_token;
	test_server.xwayland = &fake_xwayland;
	set_frame(22, 8, 1, 2);
	g_extents_count = 0;
	fake_map(&f);
	assert(g_extents_count == 1);
	assert(g_extents[0] == 1 && g_extents[1] == 2 &&
		g_extents[2] == 22 && g_extents[3] == 8);

	/* Only when it changes */
	struct wm_view *v = view_of(&f);
	wm_view_move(v, 40, 50);
	assert(g_extents_count == 1);
	set_frame(0, 0, 0, 0);
	wm_view_move(v, 40, 50);
	assert(g_extents_count == 2 && g_extents[2] == 0);
	g_xwm_conn = NULL;

	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: frame_extents_told\n");
}

/* ICCCM 4.1.2.3: which point of the frame stays where the program put it */
static void
test_position_gravity(void)
{
	static const struct { int gravity, x, y; } cases[] = {
		{ -1, 300, 200 },	/* none said: NorthWest */
		{ XCB_GRAVITY_NORTH_WEST, 300, 200 },
		{ XCB_GRAVITY_NORTH, 298, 200 },
		{ XCB_GRAVITY_NORTH_EAST, 296, 200 },
		{ XCB_GRAVITY_WEST, 300, 185 },
		{ XCB_GRAVITY_CENTER, 298, 185 },
		{ XCB_GRAVITY_EAST, 296, 185 },
		{ XCB_GRAVITY_SOUTH_WEST, 300, 170 },
		{ XCB_GRAVITY_SOUTH, 298, 170 },
		{ XCB_GRAVITY_SOUTH_EAST, 296, 170 },
		{ XCB_GRAVITY_STATIC, 299, 178 },
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		reset();
		struct fake_x11 f;
		fake_init(&f, false);
		f.xs.x = 300;
		f.xs.y = 200;
		f.size_hints.flags = XCB_ICCCM_SIZE_HINT_P_POSITION;
		if (cases[i].gravity >= 0) {
			f.size_hints.flags |= XCB_ICCCM_SIZE_HINT_P_WIN_GRAVITY;
			f.size_hints.win_gravity =
				(uint32_t)cases[i].gravity;
		}
		f.xs.size_hints = &f.size_hints;
		fake_create(&f);
		set_frame(22, 8, 1, 3);
		fake_map(&f);
		struct wm_view *v = view_of(&f);
		assert(v->x == cases[i].x && v->y == cases[i].y);

		/* Open, the same; and one axis alone leaves the other */
		wm_view_move(v, 5, 6);
		emit_configure(&f, 300, 200, 400, 300,
			XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y);
		assert(v->x == cases[i].x && v->y == cases[i].y);
		wm_view_move(v, 5, 6);
		emit_configure(&f, 300, 200, 400, 300, XCB_CONFIG_WINDOW_X);
		assert(v->x == cases[i].x && v->y == 6);

		fake_unmap(&f);
		fake_destroy(&f);
	}

	/* A position of the apps file is the frame's already */
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	f.xs.x = 300;
	f.xs.y = 200;
	f.size_hints.flags = XCB_ICCCM_SIZE_HINT_P_POSITION |
		XCB_ICCCM_SIZE_HINT_P_WIN_GRAVITY;
	f.size_hints.win_gravity = XCB_GRAVITY_STATIC;
	f.xs.size_hints = &f.size_hints;
	fake_create(&f);
	set_frame(22, 8, 1, 3);
	view_of(&f)->rule_placed = true;
	fake_map(&f);
	assert(view_of(&f)->x == 300 && view_of(&f)->y == 200);
	fake_unmap(&f);
	fake_destroy(&f);
	set_frame(0, 0, 0, 0);
	printf("  PASS: position_gravity\n");
}

/* --- Other requests --- */

static void
test_requests(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	fake_create(&f);

	/* Before map: state comes from the surface at map time */
	f.xs.maximized_vert = f.xs.maximized_horz = true;
	wl_signal_emit(&f.xs.events.request_maximize, NULL);
	assert(g_toggle_max_count == 0);
	fake_map(&f);
	struct wm_view *v = view_of(&f);
	v->maximized = true;

	/* Same state again: just re-send it */
	wl_signal_emit(&f.xs.events.request_maximize, NULL);
	assert(g_toggle_max_count == 0);
	assert(g_set_max_count == 1 && g_last_max);
	/* Unmaximize */
	f.xs.maximized_vert = false;
	wl_signal_emit(&f.xs.events.request_maximize, NULL);
	assert(g_toggle_max_count == 1);

	f.xs.fullscreen = true;
	wl_signal_emit(&f.xs.events.request_fullscreen, NULL);
	assert(g_toggle_full_count == 1);

	struct wlr_xwayland_minimize_event min = { &f.xs, true };
	wl_signal_emit(&f.xs.events.request_minimize, &min);
	assert(g_minimize_count == 1);
	min.minimize = false;
	wl_signal_emit(&f.xs.events.request_minimize, &min);
	assert(g_unminimize_count == 1);

	wl_signal_emit(&f.xs.events.request_move, NULL);
	assert(g_interactive_count == 1 &&
		g_interactive_mode == WM_CURSOR_MOVE);
	struct wlr_xwayland_resize_event rs = { &f.xs, 6 };
	wl_signal_emit(&f.xs.events.request_resize, &rs);
	assert(g_interactive_mode == WM_CURSOR_RESIZE &&
		g_interactive_edges == 6);

	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: requests\n");
}

/* _NET_WM_STATE_ABOVE, _BELOW and _SKIP_TASKBAR, as Fluxbox takes them */
static void
test_layer_and_taskbar_states(void)
{
	/* Set before the window is mapped */
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	fake_create(&f);
	f.xs.above = f.xs.skip_taskbar = true;
	wl_signal_emit(&f.xs.events.request_above, NULL);
	wl_signal_emit(&f.xs.events.request_skip_taskbar, NULL);
	fake_map(&f);
	struct wm_view *v = view_of(&f);
	assert(v->layer == WM_LAYER_ABOVE);
	assert(v->icon_hidden);
	assert(!v->focus_hidden);	/* only out of the iconbar */

	/* Taken back while it is shown */
	int iconbar = g_iconbar_count;
	f.xs.above = f.xs.skip_taskbar = false;
	wl_signal_emit(&f.xs.events.request_above, NULL);
	wl_signal_emit(&f.xs.events.request_skip_taskbar, NULL);
	assert(v->layer == WM_LAYER_NORMAL);
	assert(!v->icon_hidden);
	assert(g_iconbar_count == iconbar + 1);

	/* Asked for while it is shown */
	f.xs.above = f.xs.skip_taskbar = true;
	wl_signal_emit(&f.xs.events.request_above, NULL);
	wl_signal_emit(&f.xs.events.request_skip_taskbar, NULL);
	assert(v->layer == WM_LAYER_ABOVE);
	assert(v->icon_hidden);
	assert(g_iconbar_count == iconbar + 2);

	f.xs.above = false;
	f.xs.below = true;
	wl_signal_emit(&f.xs.events.request_above, NULL);
	wl_signal_emit(&f.xs.events.request_below, NULL);
	assert(v->layer == WM_LAYER_BELOW);

	fake_unmap(&f);
	fake_destroy(&f);

	/* Below from the start; a window that asks for nothing is untouched */
	reset();
	fake_init(&f, false);
	fake_create(&f);
	f.xs.below = true;
	fake_map(&f);
	assert(view_of(&f)->layer == WM_LAYER_BELOW);
	assert(!view_of(&f)->icon_hidden);
	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: layer_and_taskbar_states\n");
}

static void
test_activate_focus_stealing(void)
{
	reset();
	struct fake_x11 a, b, c;
	fake_init(&a, false);
	fake_init(&b, false);
	fake_init(&c, false);
	a.xs.pid = 10;
	b.xs.pid = 10;
	c.xs.pid = 20;
	fake_create(&a);
	fake_create(&b);
	fake_create(&c);
	fake_map(&a);
	fake_map(&b);
	fake_map(&c);

	/* Nothing focused: granted */
	test_server.focused_view = NULL;
	wl_signal_emit(&a.xs.events.request_activate, NULL);
	assert(g_focus_view == view_of(&a));

	/* Same client: granted */
	wl_signal_emit(&b.xs.events.request_activate, NULL);
	assert(g_focus_view == view_of(&b));

	/* Another client: refused, marked urgent */
	g_focus_count = 0;
	wl_signal_emit(&c.xs.events.request_activate, NULL);
	assert(g_focus_count == 0);
	assert(view_of(&c)->urgent);
	assert(g_iconbar_count > 0);

	/* Another client with a token of the user's input: granted */
	c.xs.startup_id = "good";
	wl_signal_emit(&c.xs.events.request_activate, NULL);
	assert(g_token_consumed == 1);
	assert(g_focus_view == view_of(&c));
	c.xs.startup_id = NULL;

	/* c has the focus now (another client's): a name that is no token
	 * of the user's input gets nothing */
	g_focus_count = 0;
	a.xs.startup_id = "forged";
	wl_signal_emit(&a.xs.events.request_activate, NULL);
	assert(g_focus_count == 0);
	assert(g_token_consumed == 1);
	a.xs.startup_id = NULL;
	test_server.focused_view = view_of(&b);

	/* A minimized window of the same client is restored */
	view_of(&a)->scene_tree->node.enabled = false;
	wl_signal_emit(&a.xs.events.request_activate, NULL);
	assert(g_unminimize_count == 1);

	fake_unmap(&a);
	fake_unmap(&b);
	fake_unmap(&c);
	fake_destroy(&a);
	fake_destroy(&b);
	fake_destroy(&c);
	printf("  PASS: activate_focus_stealing\n");
}

static void
test_urgency_hint(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	fake_create(&f);
	fake_map(&f);
	f.hints.flags = XCB_ICCCM_WM_HINT_X_URGENCY;
	f.xs.hints = &f.hints;
	wl_signal_emit(&f.xs.events.set_hints, NULL);
	assert(view_of(&f)->urgent);
	f.hints.flags = 0;
	wl_signal_emit(&f.xs.events.set_hints, NULL);
	assert(!view_of(&f)->urgent);
	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: urgency_hint\n");
}

static void
test_property_changes(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	fake_create(&f);
	fake_map(&f);
	struct wm_view *v = view_of(&f);
	f.xs.title = "New";
	wl_signal_emit(&f.xs.events.set_title, NULL);
	assert(strcmp(v->title, "New") == 0);
	f.xs.class = "Klass";
	f.xs.instance = "inst";
	wl_signal_emit(&f.xs.events.set_class, NULL);
	assert(strcmp(v->app_id, "Klass") == 0);
	assert(strcmp(v->instance, "inst") == 0);
	f.xs.role = "dialog";
	wl_signal_emit(&f.xs.events.set_role, NULL);
	assert(strcmp(v->role, "dialog") == 0);
	wl_signal_emit(&f.surface.events.commit, NULL);
	assert(g_refresh_geometry_count == 0); /* no decoration */
	fake_unmap(&f);
	fake_destroy(&f);
	printf("  PASS: property_changes\n");
}

/* --- Backend operations --- */

static void
test_backend_ops(void)
{
	reset();
	struct fake_x11 parent, child;
	fake_init(&parent, false);
	fake_init(&child, false);
	child.xs.parent = &parent.xs;
	child.xs.pid = 4242;
	fake_create(&parent);
	fake_create(&child);
	fake_map(&parent);
	fake_map(&child);
	struct wm_view *v = view_of(&child);
	const struct wm_view_impl *impl = v->impl;

	assert(impl->surface(v) == &child.surface);
	struct wlr_box geo;
	impl->content_geometry(v, &geo);
	assert(geo.x == 0 && geo.y == 0 && geo.width == 400 &&
		geo.height == 300);
	assert(impl->pid(v) == 4242);
	assert(impl->client(v) == NULL);
	assert(impl->parent(v) == view_of(&parent));
	assert(impl->parent(view_of(&parent)) == NULL);

	impl->set_activated(v, true);
	assert(g_activate_count == 1 && g_last_activated);
	assert(g_restack_count == 1);
	impl->set_activated(v, false);
	assert(g_restack_count == 1);

	impl->close(v);
	assert(g_close_count == 1);
	impl->set_minimized(v, true);
	assert(g_set_min_count == 1 && g_last_min);
	impl->set_fullscreen(v, true);
	assert(g_set_full_count == 1 && g_last_full);

	/* set_size keeps the position; <= 0 keeps that dimension */
	wm_view_move(v, 40, 30);
	impl->set_size(v, 800, 0);
	assert(g_cfg_x == 40 && g_cfg_y == 30);
	assert(g_cfg_w == 800 && g_cfg_h == 300);

	fake_unmap(&child);
	fake_unmap(&parent);
	fake_destroy(&child);
	fake_destroy(&parent);
	printf("  PASS: backend_ops\n");
}

static void
test_sync_positions(void)
{
	reset();
	struct fake_x11 f, hidden;
	fake_init(&f, false);
	fake_init(&hidden, false);
	fake_create(&f);
	fake_create(&hidden);
	fake_map(&f);

	/* Code that moves views directly (no wm_view_move) */
	struct wm_view *v = view_of(&f);
	v->x = 500;
	v->y = 400;
	wlr_scene_node_set_position(&v->scene_tree->node, 500, 400);
	g_configure_count = 0;
	wm_xwayland_sync_positions(&test_server);
	assert(g_configure_count == 1);
	assert(f.xs.x == 500 && f.xs.y == 400);
	/* Already in sync: nothing sent */
	wm_xwayland_sync_positions(&test_server);
	assert(g_configure_count == 1);

	fake_unmap(&f);
	fake_destroy(&f);
	fake_destroy(&hidden);
	printf("  PASS: sync_positions\n");
}

/* --- Override-redirect windows --- */

/* A menu that wants the keyboard doesn't get it from the lock screen */
static void
test_unmanaged_locked(void)
{
	reset();
	struct wlr_surface lock_surface;
	seat.keyboard_state.focused_surface = &lock_surface;
	g_session_locked = true;
	g_kb_enter_surface = NULL;
	struct fake_x11 menu;
	fake_init(&menu, true);
	menu.xs.or_wants_focus = true;
	fake_create(&menu);
	fake_map(&menu);
	assert(g_kb_enter_surface == NULL);
	assert(seat.keyboard_state.focused_surface == &lock_surface);
	g_session_locked = false;
	fake_destroy(&menu);
	printf("  PASS: unmanaged_locked\n");
}

static void
test_unmanaged(void)
{
	reset();
	struct fake_x11 menu;
	fake_init(&menu, true);
	menu.xs.x = 120;
	menu.xs.y = 80;
	menu.xs.or_wants_focus = true;
	fake_create(&menu);
	struct wm_xwayland_unmanaged *u = menu.xs.data;

	fake_map(&menu);
	assert(wm_xshape_tree(u->shape));
	/* Not with the xdg popups, which the toolbar covers */
	assert(wm_xshape_tree(u->shape)->node.parent == &override_tree);
	assert(wm_xshape_tree(u->shape)->node.x == 120 && wm_xshape_tree(u->shape)->node.y == 80);
	assert(g_kb_enter_surface == &menu.surface);
	assert(g_map_common_count == 0);

	menu.xs.x = 130;
	wl_signal_emit(&menu.xs.events.set_geometry, NULL);
	assert(wm_xshape_tree(u->shape)->node.x == 130);

	emit_configure(&menu, 140, 90, 50, 60, 0);
	assert(wm_xshape_tree(u->shape)->node.x == 140 && wm_xshape_tree(u->shape)->node.y == 90);
	assert(g_cfg_w == 50 && g_cfg_h == 60);

	/* Unmap returns the keyboard to the focused window */
	struct fake_x11 win;
	fake_init(&win, false);
	fake_create(&win);
	fake_map(&win);
	test_server.focused_view = view_of(&win);
	seat.keyboard_state.focused_surface = &menu.surface;
	fake_unmap(&menu);
	assert(wm_xshape_tree(u->shape) == NULL);
	assert(g_kb_enter_surface == &win.surface);

	fake_destroy(&menu);
	assert(wl_list_length(&test_server.xwayland_unmanaged) == 0);
	fake_unmap(&win);
	fake_destroy(&win);
	printf("  PASS: unmanaged\n");
}

/* Windows raised after an override-redirect one go over it, except one of
 * its own application; a popup stays on top */
static void
test_raise_stacks_override_redirect_windows(void)
{
	reset();
	struct fake_x11 member, same, stranger, tip;
	fake_init(&member, false);
	member.xs.class = (char *)"grp";
	member.xs.instance = (char *)"grp";
	fake_create(&member);
	fake_map(&member);
	struct wm_view *view = view_of(&member);
	/* in a workspace's tree, as views are */
	static struct wlr_scene_tree workspace_tree;
	workspace_tree.node.enabled = true;
	view->scene_tree->node.parent = &workspace_tree;

	fake_init(&same, true);
	same.xs.class = (char *)"grp";
	same.xs.instance = (char *)"grp";
	fake_init(&stranger, true);
	stranger.xs.class = (char *)"other";
	stranger.xs.instance = (char *)"other";
	fake_init(&tip, true);
	fake_set_type(&tip, ATOM_TOOLTIP);
	struct fake_x11 *all[3] = { &same, &stranger, &tip };
	for (int i = 0; i < 3; i++) {
		fake_create(all[i]);
		fake_map(all[i]);
	}
	struct wm_xwayland_unmanaged *u_same = same.xs.data;
	struct wm_xwayland_unmanaged *u_stranger = stranger.xs.data;
	struct wm_xwayland_unmanaged *u_tip = tip.xs.data;
	/* all on top to begin with */
	assert(wm_xshape_tree(u_same->shape)->node.parent == &override_tree);
	assert(wm_xshape_tree(u_stranger->shape)->node.parent == &override_tree);

	/* raised where nothing is shown (another workspace): no stacking */
	g_place_above = g_place_below = 0;
	workspace_tree.node.enabled = false;
	wm_xwayland_view_raised(view);
	assert(g_place_above == 0 && g_place_below == 0);
	assert(wm_xshape_tree(u_same->shape)->node.parent == &override_tree);
	workspace_tree.node.enabled = true;

	g_place_above = g_place_below = 0;
	wm_xwayland_view_raised(view);
	struct wlr_scene_tree *home = view->scene_tree->node.parent;
	/* its own application's goes just over it, a stranger's under it */
	assert(wm_xshape_tree(u_same->shape)->node.parent == home);
	assert(wm_xshape_tree(u_stranger->shape)->node.parent == home);
	assert(g_place_above == 1 && g_place_below == 1);
	/* the popup stays where it is */
	assert(wm_xshape_tree(u_tip->shape)->node.parent == &override_tree);

	/* the stranger is no longer above everything: raising again leaves it
	 * where it is; the member's own goes over it again */
	wm_xwayland_view_raised(view);
	assert(g_place_above == 2 && g_place_below == 1);

	for (int i = 0; i < 3; i++) {
		fake_unmap(all[i]);
		fake_destroy(all[i]);
	}
	fake_unmap(&member);
	fake_destroy(&member);
	printf("  PASS: raise_stacks_override_redirect_windows\n");
}

static void
test_override_redirect_changes(void)
{
	reset();
	struct fake_x11 f;
	fake_init(&f, false);
	fake_create(&f);
	fake_map(&f);
	assert(wl_list_length(&test_server.views) == 1);

	/* Becomes override-redirect while mapped */
	f.xs.override_redirect = true;
	wl_signal_emit(&f.xs.events.set_override_redirect, NULL);
	assert(wl_list_length(&test_server.views) == 0);
	assert(wl_list_length(&test_server.xwayland_unmanaged) == 1);
	struct wm_xwayland_unmanaged *u = f.xs.data;
	assert(u && wm_xshape_tree(u->shape));

	/* And back */
	f.xs.override_redirect = false;
	wl_signal_emit(&f.xs.events.set_override_redirect, NULL);
	assert(wl_list_length(&test_server.xwayland_unmanaged) == 0);
	assert(wl_list_length(&test_server.views) == 1);
	assert(view_of(&f)->mapped);

	fake_unmap(&f);
	fake_destroy(&f);
	assert(wl_list_length(&test_server.views) == 0);
	printf("  PASS: override_redirect_changes\n");
}

/* A file of the given text in a new temp directory (path out) */
static void
make_resources_file(char *path, size_t path_size, const char *text,
	size_t repeat)
{
	char dir[] = "/tmp/fluxland-xres-XXXXXX";
	assert(mkdtemp(dir));
	snprintf(path, path_size, "%s/Xresources", dir);
	FILE *f = fopen(path, "w");
	assert(f);
	for (size_t i = 0; i < repeat; i++)
		fputs(text, f);
	fclose(f);
}

static void
remove_resources_file(const char *path)
{
	unlink(path);
	char dir[256];
	snprintf(dir, sizeof(dir), "%s", path);
	*strrchr(dir, '/') = '\0';
	rmdir(dir);
}

/*
 * session.xwayland.resources: the file goes to XWayland's RESOURCE_MANAGER
 * as it is, each time (it is for the programs started after); nothing when
 * there is no file set, no XWayland yet, no such file or too big a one.
 */
static void
test_apply_resources(void)
{
	static xcb_connection_t *conn_token = (void *)&conn_token;
	static struct wlr_xwayland fake_xwayland;
	struct wm_config config;
	memset(&config, 0, sizeof(config));
	struct wm_server srv;
	memset(&srv, 0, sizeof(srv));
	srv.xwayland = &fake_xwayland;
	srv.config = &config;
	char path[300];

	/* No file set */
	g_xwm_conn = conn_token;
	g_xprop_len = -1;
	wm_xwayland_apply_resources(&srv);
	assert(g_xprop_len == -1);

	/* A file, but XWayland is not up (its connection is not there) */
	const char *text = "Xft.dpi: 96\nXft.rgba: rgb\n";
	make_resources_file(path, sizeof(path), text, 1);
	config.xwayland_resources = path;
	g_xwm_conn = NULL;
	wm_xwayland_apply_resources(&srv);
	assert(g_xprop_len == -1);

	/* Up: the root window's RESOURCE_MANAGER, a string, as it is */
	g_xwm_conn = conn_token;
	wm_xwayland_apply_resources(&srv);
	assert(g_xprop_len == (int)strlen(text));
	assert(strcmp(g_xprop_value, text) == 0);
	assert(g_xprop_window == 77);
	assert(g_xprop_atom == XCB_ATOM_RESOURCE_MANAGER);
	assert(g_xprop_type == XCB_ATOM_STRING);
	remove_resources_file(path);

	/* Gone: what is there stays */
	g_xprop_len = -1;
	wm_xwayland_apply_resources(&srv);
	assert(g_xprop_len == -1);

	/* An empty file is a resource list with nothing in it */
	make_resources_file(path, sizeof(path), "", 0);
	wm_xwayland_apply_resources(&srv);
	assert(g_xprop_len == 0);
	remove_resources_file(path);

	/* Over a megabyte is a mistake, not resources */
	g_xprop_len = -1;
	make_resources_file(path, sizeof(path),
		"! 0123456789012345678901234567890123456789\n", 30000);
	wm_xwayland_apply_resources(&srv);
	assert(g_xprop_len == -1);
	remove_resources_file(path);

	config.xwayland_resources = NULL;
	printf("  PASS: apply_resources\n");
}

int
main(void)
{
	printf("test_xwayland_logic:\n");
	test_apply_resources();

	test_classify();
	test_new_surface_routing();
	test_map_normal_window();
	test_map_keeps_client_position();
	test_map_window_types();
	test_map_motif_and_input_model();
	test_map_motif_partial_frames();
	test_map_motif_buttons();
	test_map_dockapps_go_to_slit();
	test_unmap_and_remap();
	test_associate_after_commit_maps();
	test_associate_without_buffer_waits();
	test_unmanaged_associate_after_commit_maps();
	test_configure_before_map();
	test_configure_mapped();
	test_frame_extents_told();
	test_position_gravity();
	test_requests();
	test_layer_and_taskbar_states();
	test_activate_focus_stealing();
	test_urgency_hint();
	test_property_changes();
	test_backend_ops();
	test_sync_positions();
	test_unmanaged();
	test_unmanaged_locked();
	test_raise_stacks_override_redirect_windows();
	test_override_redirect_changes();

	printf("All xwayland_logic tests passed.\n");
	return 0;
}
