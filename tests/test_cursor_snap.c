/*
 * test_cursor_snap.c - Unit tests for cursor.c snap zone detection,
 * snap geometry calculation, region-to-context mapping, and
 * interactive move/resize geometry math.
 *
 * Includes cursor.c directly with stub implementations to avoid
 * needing wlroots/wayland libraries at link time.
 */

#define WM_TOOLTIP_H
#define WM_DIALOG_H
#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stddef.h>
#include <math.h>

/* --- Block real headers via their include guards --- */

/* wayland */
#define WAYLAND_SERVER_CORE_H
#define WAYLAND_SERVER_H
#define WAYLAND_UTIL_H
#define WAYLAND_SERVER_PROTOCOL_H

/* wlroots */
#define WLR_UTIL_LOG_H
#define WLR_XCURSOR_H
#define WLR_UTIL_EDGES_H
#define WLR_UTIL_BOX_H
#define WLR_TYPES_WLR_SCENE_H
#define WLR_TYPES_WLR_CURSOR_H
#define WLR_TYPES_WLR_SEAT_H
#define WLR_TYPES_WLR_XDG_SHELL_H
#define WLR_TYPES_WLR_OUTPUT_LAYOUT_H
#define WLR_TYPES_WLR_OUTPUT_H
#define WLR_TYPES_WLR_COMPOSITOR_H
#define WLR_TYPES_WLR_SUBCOMPOSITOR_H
#define WLR_TYPES_WLR_DATA_DEVICE_H
#define WLR_TYPES_WLR_XCURSOR_MANAGER_H
#define WLR_TYPES_WLR_LAYER_SHELL_V1_H
#define WLR_TYPES_WLR_XDG_DECORATION_V1_H
#define WLR_TYPES_WLR_KEYBOARD_H
#define WLR_TYPES_WLR_TOUCH_H
#define WLR_TYPES_WLR_POINTER_GESTURES_V1_H
#define WLR_TYPES_WLR_RELATIVE_POINTER_V1_H
#define WLR_TYPES_WLR_POINTER_CONSTRAINTS_V1_H
#define WLR_UTIL_REGION_H
#define WLR_TYPES_WLR_BUFFER_H
#define WLR_INTERFACES_WLR_BUFFER_H
#define WLR_BACKEND_H
#define WLR_RENDER_ALLOCATOR_H
#define WLR_RENDER_WLR_RENDERER_H

/* fluxland */
#define WM_ANIMATION_H
#define WM_SNAP_PICKER_H
#define WM_CONFIG_H
#define WM_CURSOR_H
#define WM_DECORATION_H
#define WM_FOCUS_NAV_H
#define WM_FOREIGN_TOPLEVEL_H
#define WM_FRACTIONAL_SCALE_H
#define WM_GAMMA_CONTROL_H
#define WM_IDLE_H
#define WM_INPUT_H
#define WM_INPUT_CONFIG_H
#define WM_IPC_H
#define WM_KEYBIND_H
#define WM_MOUSEBIND_H
#define WM_MENU_H
#define WM_OUTPUT_H
#define WM_OUTPUT_MANAGEMENT_H
#define WM_PLACEMENT_H
#define WM_PROTOCOLS_H
#define WM_RENDER_H
#define WM_RULES_H
#define WM_SCREENCOPY_H
#define WM_SERVER_H
#define WM_SESSION_LOCK_H
#define WM_SLIT_H
#define WM_STYLE_H
#define WM_TABGROUP_H
#define WM_TEXT_INPUT_H
#define WM_TOOLBAR_H
#define WM_TRANSIENT_SEAT_H
#define WM_UTIL_H
#define WM_VIEW_H
#define WM_VIEWPORTER_H
#define WM_WORKSPACE_H
#define WM_XWAYLAND_H
#define WM_DRM_LEASE_H
#define WM_DRM_SYNCOBJ_H
#define WM_INPUT_CONFIG_H
#define WM_INPUT_H
#define WM_INPUT_CONFIG_H
#define WM_KEYBOARD_H
#define WM_LAYER_SHELL_H
struct wlr_surface;
struct wm_server;
static struct wlr_surface *wm_layer_shell_exclusive_surface(struct wm_server *s)
	{ (void)s; return NULL; }
static void wm_layer_shell_focus_on_click(struct wm_server *s,
	struct wlr_surface *surface) { (void)s; (void)surface; }
#define WM_CURSOR_SNAP_H
#define WM_CURSOR_ACTIONS_H
#define WM_COMMAND_H
#define WM_KEYBOARD_ACTIONS_H

/* Block linux input event codes, cairo, and drm headers */
#define _INPUT_EVENT_CODES_H
#define _LINUX_INPUT_EVENT_CODES_H
#define BTN_LEFT 272
#define BTN_RIGHT 273
#define BTN_MIDDLE 274
#define CAIRO_H

/* Block drm_fourcc.h (system header guard is DRM_FOURCC_H) */
#define DRM_FOURCC_H

/* --- Stub wayland types --- */

struct wl_display;
struct wl_event_loop;
struct wl_event_source;
struct wl_resource;
struct wl_client;

struct wl_list {
	struct wl_list *prev;
	struct wl_list *next;
};

static inline void
wl_list_init(struct wl_list *list)
{
	list->prev = list;
	list->next = list;
}

static inline void
wl_list_insert(struct wl_list *list, struct wl_list *elm)
{
	elm->prev = list;
	elm->next = list->next;
	list->next = elm;
	elm->next->prev = elm;
}

static inline void
wl_list_remove(struct wl_list *elm)
{
	elm->prev->next = elm->next;
	elm->next->prev = elm->prev;
	elm->prev = NULL;
	elm->next = NULL;
}

static inline int
wl_list_empty(const struct wl_list *list)
{
	return list->next == list;
}

struct wl_listener {
	struct wl_list link;
	void (*notify)(struct wl_listener *, void *);
};

struct wl_signal {
	struct wl_list listener_list;
};

static inline void
wl_signal_add(struct wl_signal *signal, struct wl_listener *listener)
{
	wl_list_insert(signal->listener_list.prev, &listener->link);
}

static inline int
wl_event_source_timer_update(struct wl_event_source *source, int ms_delay)
{
	(void)source;
	(void)ms_delay;
	return 0;
}

static inline struct wl_event_source *
wl_event_loop_add_timer(struct wl_event_loop *loop,
	int (*func)(void *), void *data)
{
	(void)loop; (void)func; (void)data;
	return NULL;
}

static void (*g_idle_func)(void *);
static void *g_idle_data;

static inline struct wl_event_source *
wl_event_loop_add_idle(struct wl_event_loop *loop, void (*func)(void *),
	void *data)
{
	(void)loop;
	g_idle_func = func;
	g_idle_data = data;
	return (struct wl_event_source *)&g_idle_func;
}

static inline int
wl_event_source_remove(struct wl_event_source *source)
{
	(void)source;
	return 0;
}

#define wl_container_of(ptr, sample, member) \
	(__typeof__(sample))((char *)(ptr) - \
		offsetof(__typeof__(*sample), member))

#define wl_list_for_each(pos, head, member) \
	for (pos = wl_container_of((head)->next, pos, member); \
	     &pos->member != (head); \
	     pos = wl_container_of(pos->member.next, pos, member))

#define wl_list_for_each_safe(pos, tmp, head, member) \
	for (pos = wl_container_of((head)->next, pos, member), \
	     tmp = wl_container_of((pos)->member.next, tmp, member); \
	     &(pos)->member != (head); \
	     pos = tmp, \
	     tmp = wl_container_of((pos)->member.next, tmp, member))

/* --- Stub wlr types --- */

/* wlr_log no-op */
#define wlr_log(verb, fmt, ...) ((void)0)
#define WLR_ERROR 1
#define WLR_DEBUG 7

/* Edges */
enum wlr_edges {
	WLR_EDGE_NONE   = 0,
	WLR_EDGE_TOP    = 1,
	WLR_EDGE_BOTTOM = 2,
	WLR_EDGE_LEFT   = 4,
	WLR_EDGE_RIGHT  = 8,
};

struct wlr_box {
	int x, y, width, height;
};

/* Scene graph */
enum wlr_scene_node_type {
	WLR_SCENE_NODE_TREE,
	WLR_SCENE_NODE_BUFFER,
	WLR_SCENE_NODE_RECT,
};

struct wlr_scene_tree;

struct wlr_scene_node {
	enum wlr_scene_node_type type;
	struct wlr_scene_tree *parent;
	struct wl_list link;
	bool enabled;
	int x, y;
	void *data;
};

struct wlr_scene_tree {
	struct wlr_scene_node node;
	struct wl_list children;
};

struct wlr_scene {
	struct wlr_scene_tree tree;
};

struct wlr_scene_buffer {
	struct wlr_scene_node node;
};

struct wlr_scene_rect {
	struct wlr_scene_node node;
};

struct wlr_scene_surface {
	struct wlr_surface *surface;
};

struct wlr_scene_output_layout;

/* Buffer interface */
struct wlr_buffer {
	int width, height;
	int ref_count;
};

struct wlr_buffer_impl {
	void (*destroy)(struct wlr_buffer *buffer);
	bool (*begin_data_ptr_access)(struct wlr_buffer *buffer,
		uint32_t flags, void **data, uint32_t *format, size_t *stride);
	void (*end_data_ptr_access)(struct wlr_buffer *buffer);
};

#define WLR_BUFFER_DATA_PTR_ACCESS_WRITE 2

static inline void
wlr_buffer_init(struct wlr_buffer *buffer,
	const struct wlr_buffer_impl *impl, int width, int height)
{
	(void)impl;
	buffer->width = width;
	buffer->height = height;
	buffer->ref_count = 1;
}

static inline void
wlr_buffer_drop(struct wlr_buffer *buffer)
{
	(void)buffer;
}

/* Output */
struct wlr_output {
	char *name;
};

struct wlr_output_layout {
	int dummy;
};

/* Surface */
typedef int pixman_region32_t;
struct wlr_surface {
	int dummy;
	pixman_region32_t input_region;
};

/* XDG shell */
struct wlr_xdg_surface {
	struct wlr_surface *surface;
	void *data;
};

struct wlr_xdg_toplevel {
	struct wlr_xdg_surface *base;
	char *title;
	char *app_id;
	int width, height;
};

struct wlr_xdg_popup {
	struct wlr_surface *parent;
};

/* Cursor */
struct wlr_cursor {
	double x, y;
	struct {
		struct wl_signal motion;
		struct wl_signal motion_absolute;
		struct wl_signal button;
		struct wl_signal axis;
		struct wl_signal frame;
		struct wl_signal touch_down;
		struct wl_signal touch_up;
		struct wl_signal touch_motion;
		struct wl_signal touch_cancel;
		struct wl_signal touch_frame;
		struct wl_signal swipe_begin;
		struct wl_signal swipe_update;
		struct wl_signal swipe_end;
		struct wl_signal pinch_begin;
		struct wl_signal pinch_update;
		struct wl_signal pinch_end;
		struct wl_signal hold_begin;
		struct wl_signal hold_end;
	} events;
};

struct wlr_xcursor_manager;

struct wlr_keyboard {
	int dummy;
};

/* Seat */
struct wlr_touch_point {
	struct wl_list link;
	void *client;
	struct wlr_surface *surface;
};

struct wlr_seat {
	struct {
		struct wl_list touch_points;
	} touch_state;
	struct wlr_seat_pointer_state {
		struct wlr_surface *focused_surface;
		double sx, sy;
		size_t button_count;
	} pointer_state;
	void *drag;
};

/* Input event types */
struct wlr_input_device {
	int dummy;
};

struct wlr_pointer {
	struct wlr_input_device base;
};

struct wlr_touch {
	struct wlr_input_device base;
};

struct wlr_pointer_motion_event {
	struct wlr_pointer *pointer;
	uint32_t time_msec;
	double delta_x, delta_y;
	double unaccel_dx, unaccel_dy;
};

struct wlr_pointer_motion_absolute_event {
	struct wlr_pointer *pointer;
	uint32_t time_msec;
	double x, y;
};

struct wlr_pointer_button_event {
	struct wlr_pointer *pointer;
	uint32_t time_msec;
	uint32_t button;
	uint32_t state;
};

struct wlr_pointer_axis_event {
	struct wlr_pointer *pointer;
	uint32_t time_msec;
	uint32_t orientation;
	double delta;
	int32_t delta_discrete;
	uint32_t source;
	uint32_t relative_direction;
};

struct wlr_pointer_swipe_begin_event {
	uint32_t time_msec;
	uint32_t fingers;
};
struct wlr_pointer_swipe_update_event {
	uint32_t time_msec;
	double dx, dy;
};
struct wlr_pointer_swipe_end_event {
	uint32_t time_msec;
	bool cancelled;
};
struct wlr_pointer_pinch_begin_event {
	uint32_t time_msec;
	uint32_t fingers;
};
struct wlr_pointer_pinch_update_event {
	uint32_t time_msec;
	double dx, dy, scale, rotation;
};
struct wlr_pointer_pinch_end_event {
	uint32_t time_msec;
	bool cancelled;
};
struct wlr_pointer_hold_begin_event {
	uint32_t time_msec;
	uint32_t fingers;
};
struct wlr_pointer_hold_end_event {
	uint32_t time_msec;
	bool cancelled;
};

struct wlr_touch_down_event {
	struct wlr_touch *touch;
	uint32_t time_msec;
	int32_t touch_id;
	double x, y;
};
struct wlr_touch_up_event {
	struct wlr_touch *touch;
	uint32_t time_msec;
	int32_t touch_id;
};
struct wlr_touch_motion_event {
	struct wlr_touch *touch;
	uint32_t time_msec;
	int32_t touch_id;
	double x, y;
};

/* Gesture protocol */
struct wlr_pointer_gestures_v1;
struct wlr_relative_pointer_manager_v1;

/* DRM format */
#define DRM_FORMAT_ARGB8888 0x34325241

/* Wayland protocol constants */
#define WL_POINTER_AXIS_VERTICAL_SCROLL 0
#define WL_POINTER_AXIS_HORIZONTAL_SCROLL 1
#define WL_POINTER_AXIS_SOURCE_WHEEL 0
#define WL_POINTER_BUTTON_STATE_RELEASED 0
#define WL_POINTER_BUTTON_STATE_PRESSED 1

/* Cairo stubs (just enough to compile cursor.c) */
typedef struct _cairo_surface_t cairo_surface_t;
typedef struct _cairo_t cairo_t;

typedef enum {
	CAIRO_FORMAT_ARGB32 = 0,
} cairo_format_t;

typedef enum {
	CAIRO_STATUS_SUCCESS = 0,
} cairo_status_t;

static cairo_surface_t *
cairo_image_surface_create(cairo_format_t f, int w, int h)
{
	(void)f; (void)w; (void)h;
	return NULL;
}

static cairo_status_t
cairo_surface_status(cairo_surface_t *s)
{
	(void)s;
	return CAIRO_STATUS_SUCCESS + 1; /* always fail */
}

static void cairo_surface_destroy(cairo_surface_t *s) { (void)s; }
static void cairo_surface_flush(cairo_surface_t *s) { (void)s; }
static int cairo_image_surface_get_width(cairo_surface_t *s) { (void)s; return 0; }
static int cairo_image_surface_get_height(cairo_surface_t *s) { (void)s; return 0; }
static int cairo_image_surface_get_stride(cairo_surface_t *s) { (void)s; return 0; }
static unsigned char *cairo_image_surface_get_data(cairo_surface_t *s)
	{ (void)s; return NULL; }
static cairo_t *cairo_create(cairo_surface_t *s) { (void)s; return NULL; }
static void cairo_destroy(cairo_t *cr) { (void)cr; }
static void cairo_paint(cairo_t *cr) { (void)cr; }
static void cairo_stroke(cairo_t *cr) { (void)cr; }
static void cairo_set_source_rgba(cairo_t *cr, double r, double g,
	double b, double a)
	{ (void)cr; (void)r; (void)g; (void)b; (void)a; }
static void cairo_set_source_surface(cairo_t *cr, cairo_surface_t *s,
	double x, double y)
	{ (void)cr; (void)s; (void)x; (void)y; }
static void cairo_set_line_width(cairo_t *cr, double w)
	{ (void)cr; (void)w; }
static void cairo_rectangle(cairo_t *cr, double x, double y,
	double w, double h)
	{ (void)cr; (void)x; (void)y; (void)w; (void)h; }

/* --- Stub fluxland enums and types that cursor.c needs --- */

/* From config.h */
enum wm_focus_policy {
	WM_FOCUS_CLICK,
	WM_FOCUS_SLOPPY,
	WM_FOCUS_STRICT_MOUSE,
};

enum wm_snap_zone {
	WM_SNAP_ZONE_NONE = 0,
	WM_SNAP_ZONE_LEFT_HALF,
	WM_SNAP_ZONE_RIGHT_HALF,
	WM_SNAP_ZONE_MAXIMIZE,
	WM_SNAP_ZONE_BOTTOM_HALF,
	WM_SNAP_ZONE_TOPLEFT,
	WM_SNAP_ZONE_TOPRIGHT,
	WM_SNAP_ZONE_BOTTOMLEFT,
	WM_SNAP_ZONE_BOTTOMRIGHT,
	WM_SNAP_ZONE_TILE,
};

struct wm_config {
	int workspace_count;
	enum wm_focus_policy focus_policy;
	bool raise_on_focus;
	int auto_raise_delay_ms;
	bool opaque_move;
	bool ignore_border;
	bool tabs_attach_titlebar;
	bool opaque_resize;
	int grip_margin;
	int edge_snap_threshold;
	bool enable_window_snapping;
	bool snap_layout_picker;
	int snap_zone_threshold;
	int max_pull_threshold;
	bool workspace_warping;
	bool workspace_warping_horizontal;
	bool workspace_warping_vertical;
	int workspace_warping_horizontal_offset;
	int workspace_warping_vertical_offset;
	int double_click_interval;
	bool click_raises;
	bool focus_new_windows;
	int tab_focus_model;
	bool gesture_workspace_switch;
	bool gesture_overview;
	int gesture_workspace_fingers;
	double gesture_swipe_threshold;
};

/* From decoration.h */
enum wm_decor_region {
	WM_DECOR_REGION_NONE,
	WM_DECOR_REGION_TITLEBAR,
	WM_DECOR_REGION_LABEL,
	WM_DECOR_REGION_BUTTON,
	WM_DECOR_REGION_HANDLE,
	WM_DECOR_REGION_GRIP_LEFT,
	WM_DECOR_REGION_GRIP_RIGHT,
	WM_DECOR_REGION_BORDER_TOP,
	WM_DECOR_REGION_BORDER_BOTTOM,
	WM_DECOR_REGION_BORDER_LEFT,
	WM_DECOR_REGION_BORDER_RIGHT,
	WM_DECOR_REGION_CLIENT,
};

struct wm_decoration {
	bool shaded;
	int content_width;
	int content_height;
};

/* From render.h */
enum wm_button_type {
	WM_BUTTON_CLOSE,
	WM_BUTTON_MAXIMIZE,
	WM_BUTTON_ICONIFY,
	WM_BUTTON_SHADE,
	WM_BUTTON_STICK,
	WM_BUTTON_MENUICON,
	WM_BUTTON_LHALF,
	WM_BUTTON_RHALF,
};

struct wm_decor_button {
	enum wm_button_type type;
	void *node;
	struct wlr_box box;
	bool pressed;
};

/* From mousebind.h */
enum wm_mouse_context {
	WM_MOUSE_CTX_NONE          = 0,
	WM_MOUSE_CTX_GLOBAL        = 1 << 0,
	WM_MOUSE_CTX_DESKTOP       = 1 << 1,
	WM_MOUSE_CTX_TOOLBAR       = 1 << 2,
	WM_MOUSE_CTX_TITLEBAR      = 1 << 4,
	WM_MOUSE_CTX_WINDOW        = 1 << 5,
	WM_MOUSE_CTX_WINDOW_BORDER = 1 << 6,
	WM_MOUSE_CTX_LEFT_GRIP     = 1 << 7,
	WM_MOUSE_CTX_RIGHT_GRIP    = 1 << 8,
	WM_MOUSE_CTX_TAB           = 1 << 9,
	WM_MOUSE_CTX_SLIT          = 1 << 10,
	WM_MOUSE_CTX_WINBUTTON     = 1 << 11,
	WM_MOUSE_CTX_MINBUTTON     = 1 << 12,
	WM_MOUSE_CTX_MAXBUTTON     = 1 << 13,
};
#define WM_BUTTON_WHEEL_UP     0x7f04
#define WM_BUTTON_WHEEL_DOWN   0x7f05
#define WM_BUTTON_WHEEL_LEFT   0x7f06
#define WM_BUTTON_WHEEL_RIGHT  0x7f07
#define WM_MODIFIERS_IGNORED   ((1 << 1) | (1 << 4))

enum wm_mouse_event {
	WM_MOUSE_PRESS,
	WM_MOUSE_CLICK,
	WM_MOUSE_DOUBLE,
	WM_MOUSE_MOVE,
	WM_MOUSE_FOCUS_IN,
	WM_MOUSE_FOCUS_OUT,
	WM_MOUSE_OVER,
	WM_MOUSE_OUT,
};

struct wm_mousebind {
	uint32_t context;
	enum wm_mouse_event event;
	uint32_t button;
	uint32_t modifiers;
	int action;
	char *argument;
	struct wm_command *command;
	struct wl_list link;
};

struct wm_mouse_state {
	uint32_t last_button;
	uint32_t last_time_msec;
	double press_x, press_y;
	bool button_pressed;
	uint32_t pressed_button;
	bool press_consumed;
	int pressed_decor_button;
	struct wm_view *pressed_view;
	uint32_t press_context;
	int wheel_steps[2];
	uint32_t over_context;
	struct wm_view *over_view;
};

#define WM_DOUBLE_CLICK_MS  300
#define WM_CLICK_MOVE_THRESHOLD 3

/* From keybind.h */
enum wm_action {
	WM_ACTION_NOP,
	WM_ACTION_MAXIMIZE_VERT,
	WM_ACTION_MAXIMIZE_HORIZ,
	WM_ACTION_EXEC,
	WM_ACTION_CLOSE,
	WM_ACTION_MAXIMIZE,
	WM_ACTION_MINIMIZE,
	WM_ACTION_SHADE,
	WM_ACTION_STICK,
	WM_ACTION_RAISE,
	WM_ACTION_LOWER,
	WM_ACTION_FOCUS,
	WM_ACTION_START_MOVING,
	WM_ACTION_START_RESIZING,
	WM_ACTION_START_TABBING,
	WM_ACTION_NEXT_WORKSPACE,
	WM_ACTION_PREV_WORKSPACE,
	WM_ACTION_WORKSPACE,
	WM_ACTION_ROOT_MENU,
	WM_ACTION_WINDOW_MENU,
	WM_ACTION_HIDE_MENUS,
	WM_ACTION_MACRO_CMD,
	WM_ACTION_TOGGLE_CMD,
	WM_ACTION_KILL,
	WM_ACTION_ACTIVATE_TAB,
};

struct wm_chain_state {
	struct wl_list *current_level;
	bool in_chain;
	struct wl_event_source *timeout;
};

/* From view.h */
enum wm_view_layer {
	WM_LAYER_DESKTOP = 0,
	WM_LAYER_BELOW,
	WM_LAYER_NORMAL,
	WM_LAYER_ABOVE,
};

struct wm_tab_group {
	struct wl_list views;
	int count;
	struct wm_view *active_view;
	void *server;
};

struct wm_animation;
struct wlr_foreign_toplevel_handle_v1;

struct wm_view {
	struct wl_list link;
	void *server;
	struct wlr_xdg_toplevel *xdg_toplevel;
	struct wlr_scene_tree *scene_tree;
	uint32_t id;
	int x, y;
	struct wlr_box saved_geometry;
	bool maximized;
	bool fullscreen;
	bool maximized_vert;
	bool maximized_horiz;
	bool lhalf;
	bool rhalf;
	struct wm_tile { bool active; int x, y, w, h; } tile;
	struct wm_tile snap_return;
	bool show_decoration;
	char *title;
	char *app_id;
	void *workspace;
	bool sticky;
	int layer;
	struct wm_tab_group *tab_group;
	struct wl_list tab_link;
	int focus_alpha;
	int unfocus_alpha;
	struct wm_animation *animation;
	struct wm_decoration *decoration;
	int focus_protection;
	bool ignore_size_hints;
	int pseudo_rule;
	struct wlr_scene_tree *pseudo_tree;
	struct wlr_box pseudo_box;
	unsigned pseudo_generation;
	struct wlr_foreign_toplevel_handle_v1 *foreign_toplevel_handle;
	struct wl_listener foreign_toplevel_request_activate;
	struct wl_listener foreign_toplevel_request_maximize;
	struct wl_listener foreign_toplevel_request_minimize;
	struct wl_listener foreign_toplevel_request_fullscreen;
	struct wl_listener foreign_toplevel_request_close;
	struct wl_listener map;
	struct wl_listener unmap;
	struct wl_listener commit;
	struct wl_listener destroy;
	struct wl_listener request_move;
	struct wl_listener request_resize;
	struct wl_listener request_maximize;
	struct wl_listener request_fullscreen;
	struct wl_listener request_minimize;
	struct wl_listener set_title;
	struct wl_listener set_app_id;
};

/* From output.h */
struct wm_output {
	struct wl_list link;
	void *server;
	struct wlr_output *wlr_output;
	void *scene_output;
	struct wlr_box full_area;
	struct wlr_box usable_area;
	void *active_workspace;
	struct wl_listener frame;
	struct wl_listener request_state;
	struct wl_listener destroy_listener;
};

/* From style.h / render.h */
struct wm_color { uint8_t r, g, b, a; };
struct wm_font {
	char *family;
	int size;
	bool bold;
	bool italic;
	int shadow_x;
	int shadow_y;
	struct wm_color shadow_color;
};

enum wm_justify { WM_JUSTIFY_LEFT, WM_JUSTIFY_CENTER, WM_JUSTIFY_RIGHT };

struct wm_style {
	struct wm_font toolbar_font;
	struct wm_color toolbar_text_color;
};

/* From session_lock.h */
struct wm_session_lock {
	void *server;
	void *manager;
	void *active_lock;
	bool locked;
};

/* From ipc.h */
struct wm_ipc_server { int dummy; };
enum wm_ipc_event { WM_IPC_EVENT_DUMMY };

/* From idle.h */
struct wm_idle { int dummy; };

/* From focus_nav.h */
struct wm_focus_nav { int zone; int toolbar_index; int slit_index; };

/* From output_management.h */
struct wm_output_management { int dummy; };

/* From text_input.h */
struct wm_text_input_relay { int dummy; };

/* From rules.h */
struct wm_rules { int dummy; };

/* From toolbar.h */
struct wm_toolbar_tool {
	int type;
	int x;
	int width;
};

struct wm_toolbar {
	bool visible;
	int x, y;
	int width, height;
	struct wm_toolbar_tool *tools;
	int tool_count;
	void *server;
};

/* From slit.h */
struct wm_slit {
	bool visible;
	bool hidden;
	int x, y;
	int width, height;
};

/* From systray.h */
struct wm_systray;

/* From atspi_bridge.h */
struct wm_atspi_bridge;

/* From menu.h */
struct wm_menu;

/* --- Stub server type (from server.h) --- */

enum wm_cursor_mode {
	WM_CURSOR_PASSTHROUGH = 0,
	WM_CURSOR_MOVE,
	WM_CURSOR_RESIZE,
	WM_CURSOR_TABBING,
};

#define WM_XCURSOR_SIZE 24

struct wm_workspace { int index; };

struct wm_server {
	int grab_head_x, grab_head_y;
	double grab_pointer_x, grab_pointer_y;
	bool grab_pulled;
	struct wlr_box grab_start;
	bool grab_start_plain;
	struct wl_display *wl_display;
	struct wl_event_loop *wl_event_loop;

	void *backend;
	void *session;
	void *renderer;
	void *allocator;
	void *compositor;

	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;

	struct wlr_scene_tree *layer_background;
	struct wlr_scene_tree *layer_bottom;
	struct wlr_scene_tree *view_tree;
	struct wlr_scene_tree *view_layer_desktop;
	struct wlr_scene_tree *view_layer_below;
	struct wlr_scene_tree *view_layer_normal;
	struct wlr_scene_tree *view_layer_above;
	struct wlr_scene_tree *xdg_popup_tree;
	struct wlr_scene_tree *layer_top;
	struct wlr_scene_tree *layer_overlay;

	void *xdg_shell;
	struct wl_listener new_xdg_toplevel;
	struct wl_listener new_xdg_popup;

	void *xdg_decoration_mgr;
	struct wl_listener new_xdg_decoration;

	void *layer_shell;
	struct wl_listener new_layer_surface;
	struct wl_list layer_surfaces;

	struct wm_style *style;

	struct wl_list outputs;
	struct wl_listener new_output;
	struct wlr_output_layout *output_layout;

	struct wlr_seat *seat;
	struct wl_listener new_input;
	struct wl_listener request_cursor;
	struct wl_listener request_set_selection;

	struct wl_listener request_start_drag;
	struct wl_listener start_drag;
	struct wlr_scene_tree *drag_icon_tree;

	struct wlr_cursor *cursor;
	struct wlr_xcursor_manager *cursor_mgr;
	struct wl_listener cursor_motion;
	struct wl_listener cursor_motion_absolute;
	struct wl_listener cursor_button;
	struct wl_listener cursor_axis;
	struct wl_listener cursor_frame;

	struct wl_listener cursor_touch_down;
	struct wl_listener cursor_touch_up;
	struct wl_listener cursor_touch_motion;
	struct wl_listener cursor_touch_cancel;
	struct wl_listener cursor_touch_frame;

	void *tablet_manager;
	struct wl_list tablets;
	struct wl_list tablet_pads;

	enum wm_cursor_mode cursor_mode;
	struct wm_view *grabbed_view;
	double grab_x, grab_y;
	struct wlr_box grab_geobox;
	uint32_t resize_edges;

	bool show_position;
	struct wlr_scene_buffer *position_overlay;

	int snap_zone;
	struct wlr_box snap_preview_box;
	struct wlr_scene_buffer *snap_preview;
	struct wlr_scene_buffer *snap_picker;
	bool snap_picker_shown;
	int snap_picker_layout, snap_picker_cell;
	struct wlr_box snap_picker_usable;
	int snap_tile[4];

	struct wlr_scene_rect *wireframe_rects[4];
	bool wireframe_active;
	int wireframe_x, wireframe_y, wireframe_w, wireframe_h;

	int focus_policy;
	struct wm_view *focused_view;
	bool focus_user_initiated;

	struct wl_event_source *auto_raise_timer;
	struct wl_event_source *cursor_rebase_idle;
	struct {
		struct wl_event_source *idle;
		int fingers;
		struct wlr_pointer_button_event press;
	} held_tap;
	struct wm_view *auto_raise_view;

	struct wl_list views;

	struct wl_list workspaces;
	struct wm_workspace *current_workspace;
	int workspace_count;
	struct wlr_scene_tree *sticky_tree;

	struct wl_list keyboards;

	struct wm_config *config;
	struct wl_list keybindings;
	struct wl_list keymodes;
	char *current_keymode;
	struct wm_chain_state chain_state;

	struct wl_list mousebindings;
	struct wm_mouse_state mouse_state;

	struct wm_rules rules;
	struct wm_ipc_server ipc;
	struct wm_focus_nav focus_nav;
	struct wm_atspi_bridge *atspi_bridge;

	void *foreign_toplevel_manager;
	struct wm_output_management output_mgmt;
	struct wm_idle idle;

	void *primary_selection_mgr;
	struct wl_listener request_set_primary_selection;
	void *data_control_mgr;
	void *pointer_constraints;
	struct wlr_pointer_constraint_v1 *active_constraint;
	struct wl_listener new_pointer_constraint;
	struct wl_listener pointer_constraint_destroy;

	struct wlr_relative_pointer_manager_v1 *relative_pointer_mgr;

	struct wlr_pointer_gestures_v1 *pointer_gestures;
	struct wl_listener cursor_swipe_begin;
	struct wl_listener cursor_swipe_update;
	struct wl_listener cursor_swipe_end;
	struct wl_listener cursor_pinch_begin;
	struct wl_listener cursor_pinch_update;
	struct wl_listener cursor_pinch_end;
	struct wl_listener cursor_hold_begin;
	struct wl_listener cursor_hold_end;

	/* Compositor gesture interception state */
	struct {
		bool active;
		uint32_t fingers;
		double dx_accum, dy_accum;
		bool consumed;
	} gesture_state;

	void *fractional_scale_mgr;
	void *cursor_shape_mgr;
	struct wl_listener cursor_shape_request;
	void *viewporter;
	void *single_pixel_buffer_mgr;
	void *gamma_control_mgr;
	struct wl_listener gamma_set_gamma;
	void *presentation;

	struct wm_text_input_relay text_input_relay;

	void *virtual_keyboard_mgr;
	struct wl_listener new_virtual_keyboard;
	void *virtual_pointer_mgr;
	struct wl_listener new_virtual_pointer;
	void *kb_shortcuts_inhibit_mgr;
	struct wl_listener new_kb_shortcuts_inhibitor;
	void *active_kb_inhibitor;
	struct wl_listener kb_inhibitor_destroy;
	void *xdg_activation;
	struct wl_listener xdg_activation_request;
	void *tearing_control_mgr;
	struct wl_listener tearing_new_object;
	void *output_power_mgr;
	struct wl_listener output_power_set_mode;
	void *content_type_mgr;
	void *alpha_modifier;
	void *security_context_mgr;
	void *linux_dmabuf;
	void *xdg_output_mgr;
	void *xdg_foreign_registry;
	void *xdg_foreign_v1;
	void *xdg_foreign_v2;
	void *ext_foreign_toplevel_list;

	struct wm_session_lock session_lock;

	void *drm_lease_mgr;
	struct wl_listener drm_lease_request;
	void *transient_seat_mgr;
	struct wl_listener transient_seat_create;
	void *syncobj_mgr;

	struct wm_toolbar *toolbar;
	struct wm_slit *slit;

	/* System tray (WM_HAS_SYSTRAY) */
	struct wm_systray *systray;

	struct wm_menu *root_menu;
	struct wm_menu *window_menu;
	struct wm_menu *window_list_menu;
	struct wm_menu *workspace_menu;
	struct wm_menu *client_menu;
	struct wm_menu *custom_menu;

	struct wl_event_source *sigint_source;
	struct wl_event_source *sigterm_source;
	struct wl_event_source *sighup_source;
	struct wl_event_source *sigchld_source;

	const char *socket;
	bool ipc_no_exec;
};

/* --- Stub function tracking --- */

static int g_view_raise_count;
static int g_focus_view_count;
static int g_begin_interactive_count;
static const char *g_xcursor;	/* the last cursor set by name */
static int g_clear_focus_count;
static enum wm_decor_region g_region;	/* what a frame says is there */
static int g_set_position_count;
static int g_set_size_count;
static int g_scene_node_destroy_count;

/* --- Stub wlroots functions used by cursor.c --- */

/* What is under the cursor: nothing, unless a test puts something there */
static struct wlr_scene_node *g_node_at;
static struct wlr_scene_surface *g_scene_surface;

static struct wlr_scene_node *
wlr_scene_node_at(struct wlr_scene_node *node, double lx, double ly,
	double *sx, double *sy)
{
	(void)node; (void)lx; (void)ly;
	if (sx) *sx = 0;
	if (sy) *sy = 0;
	return g_node_at;
}

static struct wlr_scene_buffer *
wlr_scene_buffer_from_node(struct wlr_scene_node *node)
{
	return (struct wlr_scene_buffer *)node;
}

static struct wlr_scene_surface *
wlr_scene_surface_try_from_buffer(struct wlr_scene_buffer *buffer)
{
	(void)buffer;
	return g_scene_surface;
}

static void
wlr_scene_node_set_position(struct wlr_scene_node *node, int x, int y)
{
	if (node) { node->x = x; node->y = y; }
	g_set_position_count++;
}

static void
wlr_scene_node_set_enabled(struct wlr_scene_node *node, bool enabled)
{
	if (node) node->enabled = enabled;
}

static int g_node_place_below_count;
static void
wlr_scene_node_reparent(struct wlr_scene_node *node,
	struct wlr_scene_tree *parent)
{
	node->parent = parent;
}
static void
wlr_scene_node_place_below(struct wlr_scene_node *node,
	struct wlr_scene_node *sibling)
{
	(void)node; (void)sibling;
	g_node_place_below_count++;
}

static void
wlr_scene_node_destroy(struct wlr_scene_node *node)
{
	(void)node;
	g_scene_node_destroy_count++;
}

static struct wlr_scene_buffer *
wlr_scene_buffer_create(struct wlr_scene_tree *parent,
	struct wlr_buffer *buf)
{
	(void)parent; (void)buf;
	return NULL;
}

static void
wlr_scene_buffer_set_buffer(struct wlr_scene_buffer *sbuf,
	struct wlr_buffer *buf)
{
	(void)sbuf; (void)buf;
}

static bool g_rect_create_fail;

static struct wlr_scene_rect *
wlr_scene_rect_create(struct wlr_scene_tree *parent, int w, int h,
	const float color[4])
{
	static struct wlr_scene_rect rects[16];
	static int next;
	(void)parent; (void)w; (void)h; (void)color;
	if (g_rect_create_fail)
		return NULL;
	struct wlr_scene_rect *r = &rects[next++ % 16];
	memset(r, 0, sizeof(*r));
	return r;
}

static void
wlr_scene_rect_set_size(struct wlr_scene_rect *rect, int w, int h)
{
	(void)rect; (void)w; (void)h;
}

static struct wlr_output *
wlr_output_layout_output_at(struct wlr_output_layout *layout,
	double x, double y)
{
	(void)layout; (void)x; (void)y;
	return NULL;
}

static void
wlr_output_layout_get_box(struct wlr_output_layout *layout,
	struct wlr_output *output, struct wlr_box *box)
{
	(void)layout; (void)output;
	memset(box, 0, sizeof(*box));
	if (!output) {
		/* The whole layout */
		box->width = 1920;
		box->height = 1080;
	}
}

static bool
wlr_box_empty(const struct wlr_box *box)
{
	return !box || box->width <= 0 || box->height <= 0;
}

static void
wlr_cursor_set_xcursor(struct wlr_cursor *cursor,
	struct wlr_xcursor_manager *mgr, const char *name)
{
	(void)cursor; (void)mgr;
	g_xcursor = name;
}

static const char *
wlr_xcursor_get_resize_name(uint32_t edges)
{
	return edges == (WLR_EDGE_BOTTOM | WLR_EDGE_LEFT) ? "sw-resize" :
		"se-resize";
}

static void
wlr_cursor_move(struct wlr_cursor *cursor, struct wlr_input_device *dev,
	double dx, double dy)
{
	(void)cursor; (void)dev; (void)dx; (void)dy;
}

static void
wlr_cursor_warp_absolute(struct wlr_cursor *cursor,
	struct wlr_input_device *dev, double x, double y)
{
	(void)cursor; (void)dev; (void)x; (void)y;
}

static void
wlr_cursor_warp(struct wlr_cursor *cursor, struct wlr_input_device *dev,
	double x, double y)
{
	(void)dev;
	cursor->x = x;
	cursor->y = y;
}

static void
wlr_cursor_absolute_to_layout_coords(struct wlr_cursor *cursor,
	struct wlr_input_device *dev, double x, double y,
	double *lx, double *ly)
{
	(void)cursor; (void)dev;
	*lx = x;
	*ly = y;
}

static struct wlr_keyboard *
wlr_seat_get_keyboard(struct wlr_seat *seat)
{
	(void)seat;
	return NULL;
}

static uint32_t
wlr_keyboard_get_modifiers(struct wlr_keyboard *keyboard)
{
	(void)keyboard;
	return 0;
}

static uint32_t
wlr_xdg_toplevel_set_size(struct wlr_xdg_toplevel *toplevel,
	int w, int h)
{
	if (toplevel) { toplevel->width = w; toplevel->height = h; }
	g_set_size_count++;
	return 0;
}

static void
wlr_xdg_toplevel_send_close(struct wlr_xdg_toplevel *toplevel)
{
	(void)toplevel;
}

static void
wlr_seat_pointer_notify_enter(struct wlr_seat *seat,
	struct wlr_surface *surf, double sx, double sy)
{
	(void)seat; (void)surf; (void)sx; (void)sy;
}

static void wm_view_clear_maximized(struct wm_view *v) { (void)v; }
static bool
wm_view_pull_restore(struct wm_view *v, double px, double py, double *gx,
	double *gy)
{
	(void)v; (void)px; (void)py; (void)gx; (void)gy;
	return false;
}
static void
wm_view_snap_maximize(struct wm_view *v, const struct wlr_box *area,
	const struct wlr_box *prev, int x, int y)
{
	(void)v; (void)area; (void)prev; (void)x; (void)y;
}
static int stub_snap_tile_count;
static int stub_snap_tile_cell[4];
static struct wlr_box stub_snap_tile_prev;
static void
wm_view_snap_tile(struct wm_view *v, const struct wlr_box *area,
	const int cell[4], const struct wlr_box *prev, int x, int y)
{
	(void)v; (void)area; (void)x; (void)y;
	stub_snap_tile_count++;
	memcpy(stub_snap_tile_cell, cell, sizeof(stub_snap_tile_cell));
	if (prev)
		stub_snap_tile_prev = *prev;
}
static void
wm_view_settle_on_head(struct wm_view *v, int x, int y)
{ (void)v; (void)x; (void)y; }

static void
wlr_seat_pointer_notify_motion(struct wlr_seat *seat, uint32_t time,
	double sx, double sy)
{
	(void)seat; (void)time; (void)sx; (void)sy;
}

static void
wlr_seat_pointer_notify_button(struct wlr_seat *seat, uint32_t time,
	uint32_t button, uint32_t state)
{
	(void)seat; (void)time; (void)button; (void)state;
}

static int g_axis_notify_count;

static void
wlr_seat_pointer_notify_axis(struct wlr_seat *seat, uint32_t time,
	uint32_t orient, double delta, int32_t delta_d,
	uint32_t src, uint32_t rel_dir)
{
	g_axis_notify_count++;
	(void)seat; (void)time; (void)orient; (void)delta;
	(void)delta_d; (void)src; (void)rel_dir;
}

static void
wlr_seat_pointer_notify_frame(struct wlr_seat *seat) { (void)seat; }

static void
wlr_seat_pointer_clear_focus(struct wlr_seat *seat)
{
	(void)seat;
	g_clear_focus_count++;
}

static void
wlr_seat_touch_notify_down(struct wlr_seat *seat, struct wlr_surface *surf,
	uint32_t time, int32_t id, double sx, double sy)
{
	(void)seat; (void)surf; (void)time; (void)id; (void)sx; (void)sy;
}

static void
wlr_seat_touch_notify_up(struct wlr_seat *seat, uint32_t time,
	int32_t id)
{
	(void)seat; (void)time; (void)id;
}

static struct wlr_touch_point *
wlr_seat_touch_get_point(struct wlr_seat *seat, int32_t id)
{
	(void)seat; (void)id;
	return NULL;
}

static void
wlr_scene_node_for_each_buffer(struct wlr_scene_node *node,
	void (*iter)(struct wlr_scene_buffer *, int, int, void *), void *data)
{
	(void)node; (void)iter; (void)data;
}

static void
wlr_seat_touch_notify_motion(struct wlr_seat *seat, uint32_t time,
	int32_t id, double sx, double sy)
{
	(void)seat; (void)time; (void)id; (void)sx; (void)sy;
}

static void
wlr_seat_touch_notify_cancel(struct wlr_seat *seat, void *client)
{
	(void)seat; (void)client;
}

static void
wlr_seat_touch_notify_frame(struct wlr_seat *seat) { (void)seat; }

/* Pointer gesture stubs */
static void
wlr_pointer_gestures_v1_send_swipe_begin(void *g, void *s,
	uint32_t t, uint32_t f)
{ (void)g; (void)s; (void)t; (void)f; }
static void
wlr_pointer_gestures_v1_send_swipe_update(void *g, void *s,
	uint32_t t, double dx, double dy)
{ (void)g; (void)s; (void)t; (void)dx; (void)dy; }
static void
wlr_pointer_gestures_v1_send_swipe_end(void *g, void *s,
	uint32_t t, bool c)
{ (void)g; (void)s; (void)t; (void)c; }
static void
wlr_pointer_gestures_v1_send_pinch_begin(void *g, void *s,
	uint32_t t, uint32_t f)
{ (void)g; (void)s; (void)t; (void)f; }
static void
wlr_pointer_gestures_v1_send_pinch_update(void *g, void *s,
	uint32_t t, double dx, double dy, double sc, double rot)
{ (void)g; (void)s; (void)t; (void)dx; (void)dy; (void)sc; (void)rot; }
static void
wlr_pointer_gestures_v1_send_pinch_end(void *g, void *s,
	uint32_t t, bool c)
{ (void)g; (void)s; (void)t; (void)c; }
static void
wlr_pointer_gestures_v1_send_hold_begin(void *g, void *s,
	uint32_t t, uint32_t f)
{ (void)g; (void)s; (void)t; (void)f; }
static void
wlr_pointer_gestures_v1_send_hold_end(void *g, void *s,
	uint32_t t, bool c)
{ (void)g; (void)s; (void)t; (void)c; }

/* Pointer constraints stubs */
enum wlr_pointer_constraint_v1_type {
	WLR_POINTER_CONSTRAINT_V1_LOCKED,
	WLR_POINTER_CONSTRAINT_V1_CONFINED,
};
static int pixman_region32_not_empty(const pixman_region32_t *r)
	{ return *r; }
struct wlr_pointer_constraint_v1 {
	struct wlr_surface *surface;
	enum wlr_pointer_constraint_v1_type type;
	pixman_region32_t region;
};
static bool
wlr_region_confine(const void *region, double x1, double y1, double x2,
	double y2, double *x2_out, double *y2_out)
{
	(void)region; (void)x1; (void)y1;
	*x2_out = x2;
	*y2_out = y2;
	return true;
}

/* Relative pointer stub */
static void
wlr_relative_pointer_manager_v1_send_relative_motion(void *mgr,
	void *seat, uint64_t time, double dx, double dy,
	double udx, double udy)
{
	(void)mgr; (void)seat; (void)time;
	(void)dx; (void)dy; (void)udx; (void)udy;
}

/* --- Stub fluxland functions used by cursor.c --- */

void wm_spawn_command(const char *cmd) { (void)cmd; }

static void wm_view_raise(struct wm_view *view)
	{ (void)view; g_view_raise_count++; }
static void wm_view_lower(struct wm_view *view)
	{ (void)view; }
static void wm_view_toggle_maximize(struct wm_view *view)
	{ (void)view; }
static void wm_view_minimize(struct wm_view *view)
	{ (void)view; }
static void wm_focus_view(struct wm_view *view, struct wlr_surface *surface)
	{ (void)view; (void)surface; g_focus_view_count++; }
static void wm_unfocus_current(struct wm_server *server)
	{ (void)server; }
static void wm_view_begin_interactive(struct wm_view *view,
	enum wm_cursor_mode mode, uint32_t edges)
	{ (void)view; (void)mode; (void)edges; g_begin_interactive_count++; }
static void wm_view_get_geometry(struct wm_view *view, struct wlr_box *box)
	{ (void)view; box->x = 0; box->y = 0;
	  box->width = 800; box->height = 600; }
static void wm_view_set_sticky(struct wm_view *view, bool sticky)
	{ (void)view; (void)sticky; }
static struct wm_workspace g_workspaces[4] = { {0}, {1}, {2}, {3} };
static int g_active_ws;
static int g_take_to_ws = -1, g_send_to_ws = -1, g_switch_to_ws = -1;
static int g_switch_next_count;
static void wm_workspace_switch_next(struct wm_server *server)
	{ (void)server; g_switch_next_count++; }
static void wm_workspace_switch_prev(struct wm_server *server)
	{ (void)server; }
static void wm_workspace_switch(struct wm_server *server, int idx)
	{ (void)server; g_switch_to_ws = idx; g_active_ws = idx; }
static struct wm_workspace *wm_workspace_get_active(struct wm_server *server)
	{ (void)server; return &g_workspaces[g_active_ws]; }
static void wm_view_take_to_workspace(struct wm_server *server,
	struct wm_view *view, int idx)
	{ (void)server; (void)view; g_take_to_ws = idx; g_active_ws = idx; }
static void wm_view_send_to_workspace(struct wm_server *server,
	struct wm_view *view, int idx)
	{ (void)server; (void)view; g_send_to_ws = idx; }
static struct wm_decor_button *wm_decoration_button_at(
	struct wm_decoration *d, double x, double y)
	{ (void)d; (void)x; (void)y; return NULL; }
static enum wm_decor_region wm_decoration_region_at(
	struct wm_decoration *d, double x, double y)
	{ (void)d; (void)x; (void)y; return g_region; }
static struct wm_decoration *g_in_margin[2];
static bool wm_decoration_in_grip_margin(struct wm_decoration *d,
	double x, double y)
	{ (void)x; (void)y; return d == g_in_margin[0] || d == g_in_margin[1]; }
static bool wm_decoration_has_titlebar(struct wm_decoration *d)
	{ (void)d; return true; }
static int wm_decoration_tab_at(struct wm_decoration *d, double x, double y)
	{ (void)d; (void)x; (void)y; return -1; }
static bool wm_decoration_tab_size(struct wm_decoration *d, int *w, int *h)
	{ (void)d; *w = 100; *h = 20; return true; }
static void wm_decoration_get_extents(struct wm_decoration *d,
	int *top, int *bottom, int *left, int *right)
	{ (void)d; *top = 20; *bottom = 6; *left = *right = 1; }
static void wm_decoration_set_shaded(struct wm_decoration *d, bool s,
	struct wm_style *st) { (void)d; (void)s; (void)st; }
static void wm_decoration_set_pressed(struct wm_decoration *d,
	struct wm_decor_button *b, struct wm_style *st)
	{ (void)d; (void)b; (void)st; }
static bool wm_session_is_locked(struct wm_server *server)
	{ return server->session_lock.locked; }
static struct wlr_surface *wm_session_lock_surface_at(
	struct wm_server *server, double lx, double ly,
	double *sx, double *sy)
	{ (void)server; *sx = lx; *sy = ly; return NULL; }
static void wm_idle_notify_activity(struct wm_server *server)
	{ (void)server; }
static void wm_toolbar_notify_pointer_motion(struct wm_toolbar *tb,
	double x, double y) { (void)tb; (void)x; (void)y; }
static void wm_slit_notify_pointer_motion(struct wm_slit *slit,
	double x, double y) { (void)slit; (void)x; (void)y; }
static int g_toolbar_scroll_count;
static bool wm_toolbar_handle_scroll(struct wm_toolbar *tb, double x,
	double y, double delta) { (void)tb; (void)x; (void)y; (void)delta;
	g_toolbar_scroll_count++; return true; }
static bool wm_toolbar_handle_button(struct wm_toolbar *tb, double x,
	double y, uint32_t button) { (void)tb; (void)x; (void)y;
	(void)button; return false; }
static void wm_menu_show_slit_menu(struct wm_server *s, int x, int y)
	{ (void)s; (void)x; (void)y; }
static bool wm_toolbar_handle_release(struct wm_toolbar *tb, double x,
	double y, uint32_t button) { (void)tb; (void)x; (void)y;
	(void)button; return false; }
static bool wm_menu_handle_motion(struct wm_server *s, double x, double y)
	{ (void)s; (void)x; (void)y; return false; }
static bool wm_menu_handle_button(struct wm_server *s, double x, double y,
	uint32_t btn, bool p) { (void)s; (void)x; (void)y; (void)btn;
	(void)p; return false; }
static void wm_menu_show_root(struct wm_server *s, int x, int y)
	{ (void)s; (void)x; (void)y; }
static void wm_menu_show_window(struct wm_server *s, int x, int y)
	{ (void)s; (void)x; (void)y; }
static void wm_menu_show_window_list(struct wm_server *s, int x, int y)
	{ (void)s; (void)x; (void)y; }
static void wm_menu_hide_all(struct wm_server *s) { (void)s; }
static struct wm_mousebind *mousebind_find(struct wl_list *bindings,
	uint32_t ctx, enum wm_mouse_event event,
	uint32_t button, uint32_t mods)
	{ (void)bindings; (void)ctx; (void)event; (void)button;
	  (void)mods; return NULL; }
static bool mousebind_has_move(struct wl_list *bindings, uint32_t ctx,
	uint32_t button, uint32_t mods)
	{ (void)bindings; (void)ctx; (void)button; (void)mods; return false; }
/* Whether the pointer is in the toolbar's rectangle */
static bool g_toolbar_contains;
static bool wm_toolbar_contains(struct wm_toolbar *tb, double x, double y)
	{ (void)tb; (void)x; (void)y; return g_toolbar_contains; }
static void wm_toolbar_set_hovered(struct wm_toolbar *tb, bool h)
	{ (void)tb; (void)h; }
static void wm_tooltip_update(struct wm_server *s) { (void)s; }
static void wm_slit_set_hovered(struct wm_slit *s, bool h)
	{ (void)s; (void)h; }
static void wm_snap_edges(struct wm_server *s, struct wm_view *v,
	int *sx, int *sy) { (void)s; (void)v; (void)sx; (void)sy; }
struct wm_size_hints {
	int min_w, min_h, max_w, max_h;
	int base_w, base_h;
	int inc_w, inc_h;
	int min_aspect_x, min_aspect_y, max_aspect_x, max_aspect_y;
};
static void wm_view_size_hints(struct wm_view *v, struct wm_size_hints *h)
	{ (void)v; memset(h, 0, sizeof(*h)); h->inc_w = h->inc_h = 1; }
static void wm_size_hints_apply(const struct wm_size_hints *h, int *w, int *ht,
	bool fit) { (void)h; (void)w; (void)ht; (void)fit; }
static void wm_size_hints_display(const struct wm_size_hints *h, int w, int ht,
	int *dw, int *dh) { (void)h; *dw = w; *dh = ht; }
static void wm_snap_resize(struct wm_server *s, struct wm_view *v,
	uint32_t edges, int *x, int *y, int *w, int *h)
	{ (void)s; (void)v; (void)edges; (void)x; (void)y; (void)w; (void)h; }
static void wm_focus_update_for_cursor(struct wm_server *s,
	double cx, double cy) { (void)s; (void)cx; (void)cy; }
static void wm_tab_group_activate(struct wm_tab_group *g,
	struct wm_view *v) { (void)g; (void)v; }
static struct wm_tab_group *wm_tab_group_create(struct wm_view *v)
	{ (void)v; return NULL; }
static void wm_tab_group_add(struct wm_tab_group *g,
	struct wm_view *v) { (void)g; (void)v; }
static struct wm_view *wm_tab_group_remove(struct wm_view *v)
	{ (void)v; return NULL; }
static void wm_tab_group_move_right(struct wm_tab_group *g,
	struct wm_view *v) { (void)g; (void)v; }
static void wm_tab_group_move_left(struct wm_tab_group *g,
	struct wm_view *v) { (void)g; (void)v; }
static void wm_view_activate_tab(struct wm_view *v, int idx)
	{ (void)v; (void)idx; }
static cairo_surface_t *wm_render_text(const char *text,
	const struct wm_font *f, const struct wm_color *c,
	int max_w, int *ow, int *oh, enum wm_justify j, float sc)
{
	(void)text; (void)f; (void)c; (void)max_w; (void)j; (void)sc;
	if (ow)
		*ow = 0;
	if (oh)
		*oh = 0;
	return NULL;
}
static bool safe_atoi(const char *s, int *out)
	{ if (!s || !*s) return false; char *end;
	  long val = strtol(s, &end, 10);
	  if (end == s || *end != '\0') return false;
	  *out = (int)val; return true; }

static int wm_systray_get_width(struct wm_systray *systray)
	{ (void)systray; return 0; }
static bool wm_systray_handle_click(struct wm_systray *systray,
	double x, double y, uint32_t button)
	{ (void)systray; (void)x; (void)y; (void)button; return false; }

#ifdef closefrom
#undef closefrom
#endif
static void closefrom(int fd) { (void)fd; }

/* --- Include cursor source files directly --- */

/* view.c backend accessors (xdg-only stand-ins) */
#define VIEW_STUB_SET_SIZE
#define VIEW_STUB_SET_FRAME_BOX
#include "view_backend_stubs.c"

/* The layout picker has its own tests (test_snap_picker.c) */
struct wm_snap_picker_geom { struct wlr_box panel; int count; };
static bool wm_snap_picker_geometry(const struct wm_config *c,
	const struct wlr_box *u, struct wm_snap_picker_geom *g)
{ (void)c; (void)u; (void)g; return false; }
static bool wm_snap_picker_hit(const struct wm_snap_picker_geom *g,
	const struct wm_config *c, double x, double y, int *l, int *k)
{ (void)g; (void)c; (void)x; (void)y; (void)l; (void)k; return false; }
static bool wm_snap_picker_contains(const struct wm_snap_picker_geom *g,
	const struct wlr_box *u, double x, double y)
{ (void)g; (void)u; (void)x; (void)y; return false; }
static void wm_snap_picker_target(const struct wm_config *c,
	const struct wlr_box *u, int l, int k, int out[4], struct wlr_box *b)
{ (void)c; (void)u; (void)l; (void)k; (void)out; (void)b; }
static void snap_picker_show(struct wm_server *s, const struct wlr_box *u,
	int l, int c) { (void)s; (void)u; (void)l; (void)c; }
static void snap_picker_destroy(struct wm_server *s) { (void)s; }

/* --- input.c: horizontalScroll of the device --- */
static bool g_horizontal_scroll = true;

static bool
wm_input_horizontal_scroll(struct wm_server *server,
	struct wlr_input_device *device)
{
	(void)server; (void)device;
	return g_horizontal_scroll;
}

/* --- input.c, input_config.c: tapFingers of the device --- */
static int g_tap_dropped;	/* the fingers of the taps left out */
static bool g_is_tap;

static int
wm_input_tap_dropped(struct wm_server *server,
	struct wlr_input_device *device, uint32_t button)
{
	(void)server; (void)device;
	return button == 0x110 ? g_tap_dropped : 0;
}

static bool
wm_input_is_tap(int fingers, uint32_t press, uint32_t release, uint32_t now)
{
	(void)press; (void)release; (void)now;
	assert(fingers == g_tap_dropped);
	return g_is_tap;
}

#include "pixel_buffer.c"
#include "cursor_snap.c"
/* --- command.c / keyboard_actions.c: record what mouse bindings run --- */
struct wm_command {
	int action;
	char *argument;
};
static int g_command_execute_count;
static struct wm_command *g_last_command;
static struct wm_view *g_last_command_target;
static bool
wm_command_execute(struct wm_server *server, struct wm_command *cmd,
	struct wm_view *target)
{
	(void)server;
	g_command_execute_count++;
	g_last_command = cmd;
	g_last_command_target = target;
	return true;
}
static struct wm_command *
wm_command_parse(const char *str)
{
	(void)str;
	return NULL;
}
static void wm_command_destroy(struct wm_command *cmd) { (void)cmd; }
static int g_action_on_count;
static int g_last_action_on;
static struct wm_view *g_last_action_target;
static bool
wm_execute_action_on(struct wm_server *server, int action,
	const char *argument, struct wm_view *target)
{
	(void)server; (void)argument;
	g_action_on_count++;
	g_last_action_on = action;
	g_last_action_target = target;
	return true;
}

/* cursor.h, blocked above */
void wm_cursor_rebase(struct wm_server *server);
void wm_cursor_show_grab(struct wm_server *server);

#include "cursor_actions.c"
#include "cursor.c"

/* --- Signal init helper (mirrors wl_signal_init) --- */

static inline void
wl_signal_init_stub(struct wl_signal *signal)
{
	wl_list_init(&signal->listener_list);
}

/* --- Test helpers --- */

static struct wm_server test_server;
static struct wlr_cursor test_cursor;
static struct wlr_seat test_seat;
static struct wm_config test_config;

static void
reset_globals(void)
{
	g_view_raise_count = 0;
	g_focus_view_count = 0;
	g_xcursor = NULL;
	g_clear_focus_count = 0;
	g_region = WM_DECOR_REGION_NONE;
	g_begin_interactive_count = 0;
	g_set_position_count = 0;
	g_set_size_count = 0;
	g_scene_node_destroy_count = 0;
	g_take_to_ws = g_send_to_ws = g_switch_to_ws = -1;
}

static void
setup(void)
{
	memset(&test_server, 0, sizeof(test_server));
	memset(&test_cursor, 0, sizeof(test_cursor));
	memset(&test_seat, 0, sizeof(test_seat));
	memset(&test_config, 0, sizeof(test_config));

	test_server.cursor = &test_cursor;
	test_server.seat = &test_seat;
	test_server.config = &test_config;

	static struct wlr_scene test_scene;
	memset(&test_scene, 0, sizeof(test_scene));
	test_server.scene = &test_scene;

	wl_list_init(&test_server.outputs);
	wl_list_init(&test_server.views);
	wl_list_init(&test_server.workspaces);
	wl_list_init(&test_server.keybindings);
	wl_list_init(&test_server.keymodes);
	wl_list_init(&test_server.mousebindings);
	wl_list_init(&test_server.keyboards);
	wl_list_init(&test_server.layer_surfaces);
	wl_list_init(&test_server.tablets);
	wl_list_init(&test_server.tablet_pads);
	wl_list_init(&test_seat.touch_state.touch_points);

	test_config.snap_zone_threshold = 10;
	test_config.enable_window_snapping = true;
	test_config.opaque_move = true;
	test_config.opaque_resize = true;

	reset_globals();
}

/* ===== Tests ===== */

/*
 * Test 1: the titlebar is OnTitlebar, its label (the tabs) OnTab too,
 * and a button nothing until it is released.
 */
static void
test_region_to_context_titlebar(void)
{
	assert(region_to_context(WM_DECOR_REGION_TITLEBAR) ==
		WM_MOUSE_CTX_TITLEBAR);
	assert(region_to_context(WM_DECOR_REGION_LABEL) ==
		(WM_MOUSE_CTX_TITLEBAR | WM_MOUSE_CTX_TAB));
	assert(region_to_context(WM_DECOR_REGION_BUTTON) == 0);
	printf("  PASS: region_to_context_titlebar\n");
}

/*
 * Test 2: region_to_context maps handle and all border regions
 * to WM_MOUSE_CTX_WINDOW_BORDER.
 */
static void
test_region_to_context_borders(void)
{
	assert(region_to_context(WM_DECOR_REGION_HANDLE) ==
		(WM_MOUSE_CTX_WINDOW_BORDER | WM_MOUSE_CTX_WINDOW));
	assert(region_to_context(WM_DECOR_REGION_BORDER_TOP) ==
		WM_MOUSE_CTX_WINDOW_BORDER);
	assert(region_to_context(WM_DECOR_REGION_BORDER_BOTTOM) ==
		WM_MOUSE_CTX_WINDOW_BORDER);
	assert(region_to_context(WM_DECOR_REGION_BORDER_LEFT) ==
		WM_MOUSE_CTX_WINDOW_BORDER);
	assert(region_to_context(WM_DECOR_REGION_BORDER_RIGHT) ==
		WM_MOUSE_CTX_WINDOW_BORDER);
	printf("  PASS: region_to_context_borders\n");
}

/*
 * Test 3: region_to_context maps grip regions to LEFT_GRIP/RIGHT_GRIP.
 */
static void
test_region_to_context_grips(void)
{
	assert(region_to_context(WM_DECOR_REGION_GRIP_LEFT) ==
		WM_MOUSE_CTX_LEFT_GRIP);
	assert(region_to_context(WM_DECOR_REGION_GRIP_RIGHT) ==
		WM_MOUSE_CTX_RIGHT_GRIP);
	printf("  PASS: region_to_context_grips\n");
}

/*
 * Test 4: region_to_context maps CLIENT to WINDOW and NONE to NONE.
 */
static void
test_region_to_context_client_and_none(void)
{
	assert(region_to_context(WM_DECOR_REGION_CLIENT) ==
		WM_MOUSE_CTX_WINDOW);
	assert(region_to_context(WM_DECOR_REGION_NONE) ==
		WM_MOUSE_CTX_NONE);
	printf("  PASS: region_to_context_client_and_none\n");
}

/*
 * Test 5: snap_zone_detect returns NONE when cursor is in center
 * of output, far from any edge.
 */
static void
test_snap_zone_detect_center(void)
{
	setup();
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };
	test_cursor.x = 960;
	test_cursor.y = 540;

	enum wm_snap_zone zone = snap_zone_detect(&test_server, &usable);
	assert(zone == WM_SNAP_ZONE_NONE);
	printf("  PASS: snap_zone_detect_center\n");
}

/*
 * Test 6: snap_zone_detect detects all four edge snap zones.
 */
static void
test_snap_zone_detect_edges(void)
{
	setup();
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };

	/* Left edge */
	test_cursor.x = 5;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_LEFT_HALF);

	/* Right edge */
	test_cursor.x = 1915;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_RIGHT_HALF);

	/* Top edge */
	test_cursor.x = 960;
	test_cursor.y = 3;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_MAXIMIZE);

	/* Bottom edge */
	test_cursor.x = 960;
	test_cursor.y = 1075;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_BOTTOM_HALF);

	printf("  PASS: snap_zone_detect_edges\n");
}

/*
 * Test 7: snap_zone_detect detects all four corner snap zones.
 * Corners take priority over edges when cursor is in both zones.
 */
static void
test_snap_zone_detect_corners(void)
{
	setup();
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };

	/* Top-left corner */
	test_cursor.x = 3;
	test_cursor.y = 3;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_TOPLEFT);

	/* Top-right corner */
	test_cursor.x = 1915;
	test_cursor.y = 3;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_TOPRIGHT);

	/* Bottom-left corner */
	test_cursor.x = 3;
	test_cursor.y = 1075;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_BOTTOMLEFT);

	/* Bottom-right corner */
	test_cursor.x = 1915;
	test_cursor.y = 1075;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_BOTTOMRIGHT);

	printf("  PASS: snap_zone_detect_corners\n");
}

/*
 * Test 8: snap_zone_detect respects configurable threshold.
 */
static void
test_snap_zone_detect_threshold(void)
{
	setup();
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };

	/* Default threshold is 10. Cursor at x=5 should trigger. */
	test_cursor.x = 5;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_LEFT_HALF);

	/* Set threshold to 3. Cursor at x=5 should NOT trigger. */
	test_config.snap_zone_threshold = 3;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_NONE);

	/* Cursor at x=1 should still trigger with threshold=3 */
	test_cursor.x = 1;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_LEFT_HALF);

	printf("  PASS: snap_zone_detect_threshold\n");
}

/*
 * Test 9: snap_zone_detect works when usable area has non-zero offset
 * (e.g., toolbar/panel reserves top space).
 */
static void
test_snap_zone_detect_offset_usable(void)
{
	setup();
	struct wlr_box usable = { .x = 100, .y = 50,
		.width = 1720, .height = 980 };

	/* Near the left edge of usable area */
	test_cursor.x = 103;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_LEFT_HALF);

	/* Well inside, no snap */
	test_cursor.x = 200;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_NONE);

	printf("  PASS: snap_zone_detect_offset_usable\n");
}

/*
 * Test 10: snap_zone_detect boundary: at exactly threshold distance
 * does NOT trigger (strict less-than comparison).
 */
static void
test_snap_zone_detect_boundary(void)
{
	setup();
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };
	test_config.snap_zone_threshold = 10;

	/* threshold-1 from left: triggers */
	test_cursor.x = 9;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_LEFT_HALF);

	/* Exactly at threshold from left: does NOT trigger */
	test_cursor.x = 10;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_NONE);

	/* Exactly at threshold from right: does NOT trigger */
	test_cursor.x = 1910;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_NONE);

	/* One pixel closer to right edge: triggers */
	test_cursor.x = 1911;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_RIGHT_HALF);

	printf("  PASS: snap_zone_detect_boundary\n");
}

/*
 * Test 11: snap_zone_detect uses default threshold=10 when config is NULL.
 */
static void
test_snap_zone_detect_null_config(void)
{
	setup();
	test_server.config = NULL;

	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };

	/* cursor at x=5 should trigger with default threshold=10 */
	test_cursor.x = 5;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_LEFT_HALF);

	/* cursor at x=15 should NOT trigger */
	test_cursor.x = 15;
	test_cursor.y = 540;
	assert(snap_zone_detect(&test_server, &usable) ==
		WM_SNAP_ZONE_NONE);

	printf("  PASS: snap_zone_detect_null_config\n");
}

/*
 * Test 12: snap_zone_geometry computes correct left-half geometry.
 */
static void
test_snap_zone_geometry_left_half(void)
{
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };

	struct wlr_box box = snap_zone_geometry(WM_SNAP_ZONE_LEFT_HALF,
		&usable);

	assert(box.x == 0);
	assert(box.y == 0);
	assert(box.width == 960);
	assert(box.height == 1080);
	printf("  PASS: snap_zone_geometry_left_half\n");
}

/*
 * Test 13: snap_zone_geometry computes correct right-half geometry.
 */
static void
test_snap_zone_geometry_right_half(void)
{
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };

	struct wlr_box box = snap_zone_geometry(WM_SNAP_ZONE_RIGHT_HALF,
		&usable);

	assert(box.x == 960);
	assert(box.y == 0);
	assert(box.width == 960);
	assert(box.height == 1080);
	printf("  PASS: snap_zone_geometry_right_half\n");
}

/*
 * Test 14: snap_zone_geometry computes all four quarter zones.
 */
static void
test_snap_zone_geometry_quarters(void)
{
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };

	struct wlr_box tl = snap_zone_geometry(WM_SNAP_ZONE_TOPLEFT,
		&usable);
	assert(tl.x == 0 && tl.y == 0);
	assert(tl.width == 960 && tl.height == 540);

	struct wlr_box tr = snap_zone_geometry(WM_SNAP_ZONE_TOPRIGHT,
		&usable);
	assert(tr.x == 960 && tr.y == 0);
	assert(tr.width == 960 && tr.height == 540);

	struct wlr_box bl = snap_zone_geometry(WM_SNAP_ZONE_BOTTOMLEFT,
		&usable);
	assert(bl.x == 0 && bl.y == 540);
	assert(bl.width == 960 && bl.height == 540);

	struct wlr_box br = snap_zone_geometry(WM_SNAP_ZONE_BOTTOMRIGHT,
		&usable);
	assert(br.x == 960 && br.y == 540);
	assert(br.width == 960 && br.height == 540);

	printf("  PASS: snap_zone_geometry_quarters\n");
}

/*
 * Test 15: snap_zone_geometry with non-zero offset usable area.
 */
static void
test_snap_zone_geometry_offset(void)
{
	struct wlr_box usable = { .x = 100, .y = 30,
		.width = 1720, .height = 1020 };

	struct wlr_box left = snap_zone_geometry(WM_SNAP_ZONE_LEFT_HALF,
		&usable);
	assert(left.x == 100);
	assert(left.y == 30);
	assert(left.width == 860);
	assert(left.height == 1020);

	struct wlr_box right = snap_zone_geometry(WM_SNAP_ZONE_RIGHT_HALF,
		&usable);
	assert(right.x == 960);
	assert(right.y == 30);
	assert(right.width == 860);
	assert(right.height == 1020);

	printf("  PASS: snap_zone_geometry_offset\n");
}

/*
 * Test 16: snap_zone_geometry with odd dimensions ensures full
 * coverage (left + right widths = total width).
 */
static void
test_snap_zone_geometry_odd_dimensions(void)
{
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1921, .height = 1081 };

	struct wlr_box left = snap_zone_geometry(WM_SNAP_ZONE_LEFT_HALF,
		&usable);
	struct wlr_box right = snap_zone_geometry(WM_SNAP_ZONE_RIGHT_HALF,
		&usable);

	assert(left.width == 960);
	assert(right.width == 961);
	assert(left.width + right.width == usable.width);

	struct wlr_box bottom = snap_zone_geometry(WM_SNAP_ZONE_BOTTOM_HALF,
		&usable);

	assert(bottom.height == 541);

	printf("  PASS: snap_zone_geometry_odd_dimensions\n");
}

/*
 * Test 17: snap_zone_geometry returns zeroed box for NONE zone.
 */
static void
test_snap_zone_geometry_none(void)
{
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };

	struct wlr_box box = snap_zone_geometry(WM_SNAP_ZONE_NONE, &usable);
	assert(box.x == 0 && box.y == 0);
	assert(box.width == 0 && box.height == 0);
	printf("  PASS: snap_zone_geometry_none\n");
}

/*
 * Test 18: snap_zone_geometry computes top and bottom halves.
 */
static void
test_snap_zone_geometry_top_bottom(void)
{
	struct wlr_box usable = { .x = 0, .y = 0,
		.width = 1920, .height = 1080 };

	/* The top edge maximizes: the whole usable area */
	struct wlr_box top = snap_zone_geometry(WM_SNAP_ZONE_MAXIMIZE,
		&usable);
	assert(top.x == 0 && top.y == 0);
	assert(top.width == 1920 && top.height == 1080);

	struct wlr_box bottom = snap_zone_geometry(WM_SNAP_ZONE_BOTTOM_HALF,
		&usable);
	assert(bottom.x == 0 && bottom.y == 540);
	assert(bottom.width == 1920 && bottom.height == 540);

	printf("  PASS: snap_zone_geometry_top_bottom\n");
}

/*
 * Test 19: process_cursor_move computes correct position in opaque mode.
 */
static void
test_process_cursor_move_opaque(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 100;
	view.y = 200;

	test_server.grabbed_view = &view;
	test_server.cursor_mode = WM_CURSOR_MOVE;
	test_server.grab_x = 50;
	test_server.grab_y = 60;
	test_server.grab_geobox = (struct wlr_box){100, 200, 800, 600};
	test_config.opaque_move = true;

	/* Move cursor to (150, 180) — view should move to (200, 320) */
	test_cursor.x = 150;
	test_cursor.y = 180;
	reset_globals();
	process_cursor_move(&test_server, 0);

	/* new_x = 150 - 50 + 100 = 200, new_y = 180 - 60 + 200 = 320 */
	assert(view.x == 200);
	assert(view.y == 320);
	assert(g_set_position_count > 0);
	printf("  PASS: process_cursor_move_opaque\n");
}

/*
 * Workspace warping (Window.cc moveResize): within the edge snap
 * threshold of the layout's edge, moving towards it, with the offsets.
 */
static void
test_workspace_warping(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	test_server.grabbed_view = &view;
	test_server.cursor_mode = WM_CURSOR_MOVE;
	test_server.grab_geobox = (struct wlr_box){100, 200, 800, 600};
	test_server.workspace_count = 4;
	test_config.workspace_warping = true;
	test_config.workspace_warping_horizontal = true;
	test_config.workspace_warping_vertical = true;
	test_config.workspace_warping_horizontal_offset = 1;
	test_config.workspace_warping_vertical_offset = 2;
	test_config.edge_snap_threshold = 10;
	test_config.opaque_move = true;
	g_active_ws = 0;

	/* Moving right, short of the pad: nothing */
	test_cursor.x = 1800; test_cursor.y = 500;
	process_cursor_move(&test_server, 0);
	test_cursor.x = 1900;
	process_cursor_move(&test_server, 0);
	assert(g_take_to_ws == -1);
	/* Into it: the window goes to the next one, the pointer to the
	 * left edge */
	test_cursor.x = 1915;
	process_cursor_move(&test_server, 0);
	assert(g_take_to_ws == 1 && g_active_ws == 1);
	assert(test_cursor.x == 0);
	/* Moving right from the left edge doesn't warp back */
	test_cursor.x = 5;
	process_cursor_move(&test_server, 0);
	assert(g_take_to_ws == 1);
	/* Moving left into it: back, wrapping from 0 to 3 */
	g_active_ws = 0;
	test_cursor.x = 2;
	process_cursor_move(&test_server, 0);
	assert(g_take_to_ws == 3 && test_cursor.x == 1919);
	/* Up, by the vertical offset */
	g_active_ws = 0;
	test_cursor.x = 900; test_cursor.y = 300;
	process_cursor_move(&test_server, 0);
	test_cursor.y = 8;
	process_cursor_move(&test_server, 0);
	assert(g_take_to_ws == 2 && test_cursor.y == 1079);
	/* Vertical off: nothing */
	test_config.workspace_warping_vertical = false;
	g_take_to_ws = -1;
	test_cursor.y = 300;
	process_cursor_move(&test_server, 0);
	test_cursor.y = 3;
	process_cursor_move(&test_server, 0);
	assert(g_take_to_ws == -1);

	/* A wireframe move only changes the workspace */
	test_config.opaque_move = false;
	g_active_ws = 0;
	test_cursor.x = 1800;
	process_cursor_move(&test_server, 0);
	test_cursor.x = 1919;
	process_cursor_move(&test_server, 0);
	assert(g_take_to_ws == -1 && g_switch_to_ws == 1);

	test_server.workspace_count = 0;
	test_config.workspace_warping = false;
	test_server.grabbed_view = NULL;
	printf("  PASS: workspace_warping\n");
}

/*
 * Test 20: process_cursor_move with no grabbed view is a no-op.
 */
static void
test_process_cursor_move_no_view(void)
{
	setup();
	test_server.grabbed_view = NULL;
	reset_globals();
	process_cursor_move(&test_server, 0);
	assert(g_set_position_count == 0);
	printf("  PASS: process_cursor_move_no_view\n");
}

/*
 * Test 21: process_cursor_move in wireframe (non-opaque) mode
 * does NOT move the view directly, but sets wireframe state.
 */
static void
test_process_cursor_move_wireframe(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 100;
	view.y = 200;

	test_server.grabbed_view = &view;
	test_server.cursor_mode = WM_CURSOR_MOVE;
	test_server.grab_x = 50;
	test_server.grab_y = 60;
	test_server.grab_geobox = (struct wlr_box){100, 200, 800, 600};
	test_config.opaque_move = false; /* wireframe mode */

	test_cursor.x = 200;
	test_cursor.y = 300;
	process_cursor_move(&test_server, 0);

	/* View position should NOT change in wireframe mode */
	assert(view.x == 100);
	assert(view.y == 200);
	printf("  PASS: process_cursor_move_wireframe\n");
}

/*
 * Test 22: process_cursor_resize with right+bottom edges (opaque mode).
 */
static void
test_process_cursor_resize_right_bottom(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 100;
	view.y = 200;

	test_server.grabbed_view = &view;
	test_server.cursor_mode = WM_CURSOR_RESIZE;
	test_server.resize_edges = WLR_EDGE_RIGHT | WLR_EDGE_BOTTOM;
	test_server.grab_x = 500;
	test_server.grab_y = 400;
	test_server.grab_geobox = (struct wlr_box){100, 200, 800, 600};
	test_config.opaque_resize = true;

	/* Move cursor 50px right and 30px down from grab point */
	test_cursor.x = 550;
	test_cursor.y = 430;
	reset_globals();
	process_cursor_resize(&test_server, 0);

	/* Width should grow by 50, height by 30 */
	assert(toplevel.width == 850);
	assert(toplevel.height == 630);
	/* Position should NOT change for right+bottom resize */
	assert(view.x == 100);
	assert(view.y == 200);
	printf("  PASS: process_cursor_resize_right_bottom\n");
}

/*
 * Test 23: process_cursor_resize with left+top edges moves origin.
 */
static void
test_process_cursor_resize_left_top(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 100;
	view.y = 200;

	test_server.grabbed_view = &view;
	test_server.cursor_mode = WM_CURSOR_RESIZE;
	test_server.resize_edges = WLR_EDGE_LEFT | WLR_EDGE_TOP;
	test_server.grab_x = 100;
	test_server.grab_y = 200;
	test_server.grab_geobox = (struct wlr_box){100, 200, 800, 600};
	test_config.opaque_resize = true;

	/* Drag 30px left and 20px up */
	test_cursor.x = 70;
	test_cursor.y = 180;
	reset_globals();
	process_cursor_resize(&test_server, 0);

	/* x/y should shift left/up, w/h should grow */
	assert(view.x == 70);
	assert(view.y == 180);
	assert(toplevel.width == 830);   /* 800 - (-30) = 830 */
	assert(toplevel.height == 620);  /* 600 - (-20) = 620 */
	printf("  PASS: process_cursor_resize_left_top\n");
}

/*
 * Test 24: process_cursor_resize clamps minimum size to 1x1.
 */
static void
test_process_cursor_resize_min_size(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;

	test_server.grabbed_view = &view;
	test_server.cursor_mode = WM_CURSOR_RESIZE;
	test_server.resize_edges = WLR_EDGE_RIGHT | WLR_EDGE_BOTTOM;
	test_server.grab_x = 500;
	test_server.grab_y = 400;
	test_server.grab_geobox = (struct wlr_box){100, 200, 100, 80};
	test_config.opaque_resize = true;

	/* Drag way past origin — would produce negative size */
	test_cursor.x = 200;   /* dx = -300, w = 100 + (-300) = -200 */
	test_cursor.y = 100;   /* dy = -300, h = 80 + (-300) = -220 */
	reset_globals();
	process_cursor_resize(&test_server, 0);

	/* Should be clamped to 1x1 minimum */
	assert(toplevel.width == 1);
	assert(toplevel.height == 1);
	printf("  PASS: process_cursor_resize_min_size\n");
}

/*
 * Test 25: process_cursor_resize with no grabbed view is a no-op.
 */
static void
test_process_cursor_resize_no_view(void)
{
	setup();
	test_server.grabbed_view = NULL;
	reset_globals();
	process_cursor_resize(&test_server, 0);
	assert(g_set_size_count == 0);
	assert(g_set_position_count == 0);
	printf("  PASS: process_cursor_resize_no_view\n");
}












/*
 * Test 37: cancel_auto_raise clears auto_raise_view.
 */
static void
test_cancel_auto_raise(void)
{
	setup();
	struct wm_view view = {0};
	test_server.auto_raise_view = &view;
	cancel_auto_raise(&test_server);
	assert(test_server.auto_raise_view == NULL);
	printf("  PASS: cancel_auto_raise\n");
}

/*
 * Test 38: auto_raise_timer_callback raises view if it matches
 * focused_view, clears auto_raise_view.
 */
static void
test_auto_raise_timer_callback_match(void)
{
	setup();
	struct wm_view view = {0};
	test_server.auto_raise_view = &view;
	test_server.focused_view = &view;

	reset_globals();
	int ret = auto_raise_timer_callback(&test_server);
	assert(ret == 0);
	assert(g_view_raise_count == 1);
	assert(test_server.auto_raise_view == NULL);
	printf("  PASS: auto_raise_timer_callback_match\n");
}

/*
 * Test 39: auto_raise_timer_callback does NOT raise if view
 * doesn't match focused_view.
 */
static void
test_auto_raise_timer_callback_mismatch(void)
{
	setup();
	struct wm_view view1 = {0};
	struct wm_view view2 = {0};
	test_server.auto_raise_view = &view1;
	test_server.focused_view = &view2;

	reset_globals();
	auto_raise_timer_callback(&test_server);
	assert(g_view_raise_count == 0);
	assert(test_server.auto_raise_view == NULL);
	printf("  PASS: auto_raise_timer_callback_mismatch\n");
}

/*
 * Test 40: schedule_auto_raise with raise_on_focus=false is a no-op.
 */
static void
test_schedule_auto_raise_disabled(void)
{
	setup();
	struct wm_view view = {0};
	test_config.raise_on_focus = false;
	reset_globals();
	schedule_auto_raise(&test_server, &view);
	assert(g_view_raise_count == 0);
	printf("  PASS: schedule_auto_raise_disabled\n");
}

/*
 * Test 41: schedule_auto_raise with delay=0 raises immediately.
 */
static void
test_schedule_auto_raise_immediate(void)
{
	setup();
	struct wm_view view = {0};
	test_config.raise_on_focus = true;
	test_config.auto_raise_delay_ms = 0;
	reset_globals();
	schedule_auto_raise(&test_server, &view);
	assert(g_view_raise_count == 1);
	printf("  PASS: schedule_auto_raise_immediate\n");
}

/*
 * Test 42: schedule_auto_raise with delay>0 stores the view for later.
 */
static void
test_schedule_auto_raise_delayed(void)
{
	setup();
	struct wm_view view = {0};
	test_config.raise_on_focus = true;
	test_config.auto_raise_delay_ms = 200;
	reset_globals();
	schedule_auto_raise(&test_server, &view);
	/* Timer stub returns NULL, so fallback raises immediately */
	assert(g_view_raise_count == 1);
	printf("  PASS: schedule_auto_raise_delayed\n");
}

/*
 * Test 43: snap_preview_destroy resets snap state.
 */
static void
test_snap_preview_destroy(void)
{
	setup();
	test_server.snap_zone = WM_SNAP_ZONE_LEFT_HALF;
	test_server.snap_preview = NULL; /* already NULL, should not crash */
	snap_preview_destroy(&test_server);
	assert(test_server.snap_zone == WM_SNAP_ZONE_NONE);
	assert(test_server.snap_preview == NULL);
	printf("  PASS: snap_preview_destroy\n");
}

/*
 * Test 44: pixel_buffer_begin_data_ptr_access denies write access.
 */
static void
test_pixel_buffer_write_denied(void)
{
	struct wm_pixel_buffer buf = {0};
	buf.data = (void *)0x1234;
	buf.format = DRM_FORMAT_ARGB8888;
	buf.stride = 100;

	void *data;
	uint32_t format;
	size_t stride;
	bool ok = pixel_buffer_begin_data_ptr_access(
		&buf.base, WLR_BUFFER_DATA_PTR_ACCESS_WRITE,
		&data, &format, &stride);
	assert(!ok);
	printf("  PASS: pixel_buffer_write_denied\n");
}

/*
 * Test 45: pixel_buffer_begin_data_ptr_access allows read access.
 */
static void
test_pixel_buffer_read_allowed(void)
{
	struct wm_pixel_buffer buf = {0};
	buf.data = (void *)0x5678;
	buf.format = DRM_FORMAT_ARGB8888;
	buf.stride = 256;

	void *data;
	uint32_t format;
	size_t stride;
	bool ok = pixel_buffer_begin_data_ptr_access(
		&buf.base, 0, &data, &format, &stride);
	assert(ok);
	assert(data == (void *)0x5678);
	assert(format == DRM_FORMAT_ARGB8888);
	assert(stride == 256);
	printf("  PASS: pixel_buffer_read_allowed\n");
}

/*
 * Test 46: wlr_buffer_from_cairo returns NULL for NULL surface.
 */
static void
test_cursor_wlr_buffer_from_cairo_null(void)
{
	struct wlr_buffer *result = wlr_buffer_from_cairo(NULL);
	assert(result == NULL);
	printf("  PASS: cursor_wlr_buffer_from_cairo_null\n");
}

/*
 * Test 47: wireframe_hide resets wireframe state.
 */
static void
test_wireframe_hide(void)
{
	setup();
	test_server.wireframe_active = true;
	/* All rects are NULL (never created), hide should handle it */
	wireframe_hide(&test_server);
	assert(test_server.wireframe_active == false);
	printf("  PASS: wireframe_hide\n");
}

/*
 * Test 48: wireframe_show creates the outline and records its geometry.
 */
static void
test_wireframe_show_state(void)
{
	setup();
	test_server.wireframe_active = false;
	wireframe_show(&test_server, 10, 20, 300, 400);
	assert(test_server.wireframe_active == true);
	assert(test_server.wireframe_x == 10);
	assert(test_server.wireframe_y == 20);
	assert(test_server.wireframe_w == 300);
	assert(test_server.wireframe_h == 400);
	printf("  PASS: wireframe_show_state\n");
}

/* Test 48b: if the rects can't be allocated, nothing is drawn */
static void
test_wireframe_show_alloc_failure(void)
{
	setup();
	memset(test_server.wireframe_rects, 0,
		sizeof(test_server.wireframe_rects));
	test_server.wireframe_active = false;
	g_rect_create_fail = true;
	wireframe_show(&test_server, 10, 20, 300, 400);
	g_rect_create_fail = false;
	assert(test_server.wireframe_rects[0] == NULL);
	assert(test_server.wireframe_active == false);
	printf("  PASS: wireframe_show_alloc_failure\n");
}

/*
 * Test 49: wireframe_show clamps minimum size to 1x1.
 */
static void
test_wireframe_show_min_size(void)
{
	setup();
	wireframe_show(&test_server, 0, 0, -5, 0);
	assert(test_server.wireframe_w == 1);
	assert(test_server.wireframe_h == 1);
	printf("  PASS: wireframe_show_min_size\n");
}

/*
 * Test 50: process_cursor_motion dispatches to move handler when
 * cursor_mode is WM_CURSOR_MOVE.
 */
static void
test_process_cursor_motion_move_mode(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 50;
	view.y = 50;

	test_server.cursor_mode = WM_CURSOR_MOVE;
	test_server.grabbed_view = &view;
	test_server.grab_x = 10;
	test_server.grab_y = 10;
	test_server.grab_geobox = (struct wlr_box){50, 50, 400, 300};
	test_config.opaque_move = true;

	test_cursor.x = 100;
	test_cursor.y = 100;
	reset_globals();
	process_cursor_motion(&test_server, 1000);

	/* Should have moved the view */
	assert(view.x == 140); /* 100 - 10 + 50 = 140 */
	assert(view.y == 140); /* 100 - 10 + 50 = 140 */
	printf("  PASS: process_cursor_motion_move_mode\n");
}

/*
 * Test 51: process_cursor_motion dispatches to resize handler when
 * cursor_mode is WM_CURSOR_RESIZE.
 */
static void
test_process_cursor_motion_resize_mode(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;

	test_server.cursor_mode = WM_CURSOR_RESIZE;
	test_server.grabbed_view = &view;
	test_server.resize_edges = WLR_EDGE_RIGHT | WLR_EDGE_BOTTOM;
	test_server.grab_x = 400;
	test_server.grab_y = 300;
	test_server.grab_geobox = (struct wlr_box){0, 0, 400, 300};
	test_config.opaque_resize = true;

	test_cursor.x = 450;
	test_cursor.y = 350;
	reset_globals();
	process_cursor_motion(&test_server, 1000);

	assert(toplevel.width == 450);
	assert(toplevel.height == 350);
	printf("  PASS: process_cursor_motion_resize_mode\n");
}

/*
 * Test 52: process_cursor_motion returns early when session is locked.
 */
static void
test_process_cursor_motion_locked(void)
{
	setup();
	test_server.session_lock.locked = true;
	test_server.cursor_mode = WM_CURSOR_PASSTHROUGH;
	reset_globals();
	process_cursor_motion(&test_server, 1000);
	/* Should return after clearing focus, no move/resize */
	assert(g_set_position_count == 0);
	printf("  PASS: process_cursor_motion_locked\n");
}

/*
 * Test 53: wm_cursor_init hooks up all listener notify functions.
 */
static void
test_wm_cursor_init(void)
{
	setup();
	/* Initialize cursor signal lists */
	wl_signal_init_stub(&test_cursor.events.motion);
	wl_signal_init_stub(&test_cursor.events.motion_absolute);
	wl_signal_init_stub(&test_cursor.events.button);
	wl_signal_init_stub(&test_cursor.events.axis);
	wl_signal_init_stub(&test_cursor.events.frame);
	wl_signal_init_stub(&test_cursor.events.touch_down);
	wl_signal_init_stub(&test_cursor.events.touch_up);
	wl_signal_init_stub(&test_cursor.events.touch_motion);
	wl_signal_init_stub(&test_cursor.events.touch_cancel);
	wl_signal_init_stub(&test_cursor.events.touch_frame);
	wl_signal_init_stub(&test_cursor.events.swipe_begin);
	wl_signal_init_stub(&test_cursor.events.swipe_update);
	wl_signal_init_stub(&test_cursor.events.swipe_end);
	wl_signal_init_stub(&test_cursor.events.pinch_begin);
	wl_signal_init_stub(&test_cursor.events.pinch_update);
	wl_signal_init_stub(&test_cursor.events.pinch_end);
	wl_signal_init_stub(&test_cursor.events.hold_begin);
	wl_signal_init_stub(&test_cursor.events.hold_end);

	wm_cursor_init(&test_server);

	/* Verify all notify functions are set */
	assert(test_server.cursor_motion.notify != NULL);
	assert(test_server.cursor_motion_absolute.notify != NULL);
	assert(test_server.cursor_button.notify != NULL);
	assert(test_server.cursor_axis.notify != NULL);
	assert(test_server.cursor_frame.notify != NULL);
	assert(test_server.cursor_touch_down.notify != NULL);
	assert(test_server.cursor_touch_up.notify != NULL);
	assert(test_server.cursor_touch_motion.notify != NULL);
	assert(test_server.cursor_touch_cancel.notify != NULL);
	assert(test_server.cursor_touch_frame.notify != NULL);
	assert(test_server.cursor_swipe_begin.notify != NULL);
	assert(test_server.cursor_swipe_update.notify != NULL);
	assert(test_server.cursor_swipe_end.notify != NULL);
	assert(test_server.cursor_pinch_begin.notify != NULL);
	assert(test_server.cursor_pinch_update.notify != NULL);
	assert(test_server.cursor_pinch_end.notify != NULL);
	assert(test_server.cursor_hold_begin.notify != NULL);
	assert(test_server.cursor_hold_end.notify != NULL);

	/* Clean up: wm_cursor_finish removes listeners */
	wm_cursor_finish(&test_server);
	printf("  PASS: wm_cursor_init\n");
}



/*
 * Test 56: position_overlay_update is a no-op when show_position is false.
 */
static void
test_position_overlay_not_shown(void)
{
	setup();
	struct wm_view view = {0};
	test_server.grabbed_view = &view;
	test_server.show_position = false;
	position_overlay_update(&test_server, "100, 200");
	/* No crash, no overlay created */
	assert(test_server.position_overlay == NULL);
	printf("  PASS: position_overlay_not_shown\n");
}

/*
 * Test 57: position_overlay_destroy with NULL overlay is safe.
 */
static void
test_position_overlay_destroy_null(void)
{
	setup();
	test_server.position_overlay = NULL;
	position_overlay_destroy(&test_server);
	assert(test_server.position_overlay == NULL);
	printf("  PASS: position_overlay_destroy_null\n");
}

/*
 * Test 58: snap_zone_check with snapping disabled destroys preview.
 */
static void
test_snap_zone_check_disabled(void)
{
	setup();
	test_config.enable_window_snapping = false;
	test_server.snap_zone = WM_SNAP_ZONE_LEFT_HALF;
	snap_zone_check(&test_server);
	assert(test_server.snap_zone == WM_SNAP_ZONE_NONE);
	printf("  PASS: snap_zone_check_disabled\n");
}

/*
 * Test 59: snap_zone_check with NULL config destroys preview.
 */
static void
test_snap_zone_check_null_config(void)
{
	setup();
	test_server.config = NULL;
	test_server.snap_zone = WM_SNAP_ZONE_RIGHT_HALF;
	snap_zone_check(&test_server);
	assert(test_server.snap_zone == WM_SNAP_ZONE_NONE);
	printf("  PASS: snap_zone_check_null_config\n");
}

/*
 * Test 60: process_cursor_resize wireframe mode does NOT resize view.
 */
static void
test_process_cursor_resize_wireframe(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;

	test_server.grabbed_view = &view;
	test_server.cursor_mode = WM_CURSOR_RESIZE;
	test_server.resize_edges = WLR_EDGE_RIGHT | WLR_EDGE_BOTTOM;
	test_server.grab_x = 400;
	test_server.grab_y = 300;
	test_server.grab_geobox = (struct wlr_box){0, 0, 400, 300};
	test_config.opaque_resize = false; /* wireframe mode */

	test_cursor.x = 500;
	test_cursor.y = 400;
	reset_globals();
	process_cursor_resize(&test_server, 0);

	/* In wireframe mode, xdg_toplevel should NOT get resized */
	assert(g_set_size_count == 0);
	printf("  PASS: process_cursor_resize_wireframe\n");
}


/*
 * Test 62: schedule_auto_raise with NULL config is a no-op.
 */
static void
test_schedule_auto_raise_null_config(void)
{
	setup();
	test_server.config = NULL;
	struct wm_view view = {0};
	reset_globals();
	schedule_auto_raise(&test_server, &view);
	assert(g_view_raise_count == 0);
	printf("  PASS: schedule_auto_raise_null_config\n");
}

/* Helper: init cursor signals and call wm_cursor_init for handler tests */
static void
setup_with_cursor_init(void)
{
	setup();
	wl_signal_init_stub(&test_cursor.events.motion);
	wl_signal_init_stub(&test_cursor.events.motion_absolute);
	wl_signal_init_stub(&test_cursor.events.button);
	wl_signal_init_stub(&test_cursor.events.axis);
	wl_signal_init_stub(&test_cursor.events.frame);
	wl_signal_init_stub(&test_cursor.events.touch_down);
	wl_signal_init_stub(&test_cursor.events.touch_up);
	wl_signal_init_stub(&test_cursor.events.touch_motion);
	wl_signal_init_stub(&test_cursor.events.touch_cancel);
	wl_signal_init_stub(&test_cursor.events.touch_frame);
	wl_signal_init_stub(&test_cursor.events.swipe_begin);
	wl_signal_init_stub(&test_cursor.events.swipe_update);
	wl_signal_init_stub(&test_cursor.events.swipe_end);
	wl_signal_init_stub(&test_cursor.events.pinch_begin);
	wl_signal_init_stub(&test_cursor.events.pinch_update);
	wl_signal_init_stub(&test_cursor.events.pinch_end);
	wl_signal_init_stub(&test_cursor.events.hold_begin);
	wl_signal_init_stub(&test_cursor.events.hold_end);
	wm_cursor_init(&test_server);
}

static void
teardown_cursor_init(void)
{
	wm_cursor_finish(&test_server);
}

/*
 * Test 63: handle_cursor_motion forwards relative motion event.
 */
static void
test_handle_cursor_motion(void)
{
	setup_with_cursor_init();
	struct wlr_pointer ptr = {0};
	struct wlr_pointer_motion_event event = {
		.pointer = &ptr,
		.time_msec = 1000,
		.delta_x = 10.0,
		.delta_y = 5.0,
		.unaccel_dx = 10.0,
		.unaccel_dy = 5.0,
	};

	test_server.cursor_mode = WM_CURSOR_PASSTHROUGH;
	test_server.cursor_motion.notify(&test_server.cursor_motion, &event);
	/* No crash — motion processed in passthrough */
	teardown_cursor_init();
	printf("  PASS: handle_cursor_motion\n");
}

/*
 * Test 64: handle_cursor_motion_absolute warps and processes.
 */
static void
test_handle_cursor_motion_absolute(void)
{
	setup_with_cursor_init();
	struct wlr_pointer ptr = {0};
	struct wlr_pointer_motion_absolute_event event = {
		.pointer = &ptr,
		.time_msec = 2000,
		.x = 0.5,
		.y = 0.5,
	};

	test_server.cursor_mode = WM_CURSOR_PASSTHROUGH;
	test_server.cursor_motion_absolute.notify(
		&test_server.cursor_motion_absolute, &event);
	teardown_cursor_init();
	printf("  PASS: handle_cursor_motion_absolute\n");
}

/*
 * Test 65: handle_cursor_button press records mouse state.
 */
static void
test_handle_cursor_button_press(void)
{
	setup_with_cursor_init();
	struct wlr_pointer ptr = {0};
	struct wlr_pointer_button_event event = {
		.pointer = &ptr,
		.time_msec = 3000,
		.button = 0x110, /* BTN_LEFT */
		.state = WL_POINTER_BUTTON_STATE_PRESSED,
	};

	test_cursor.x = 500;
	test_cursor.y = 400;
	reset_globals();
	test_server.cursor_button.notify(
		&test_server.cursor_button, &event);

	/* Button press should record state */
	assert(test_server.mouse_state.button_pressed == true);
	assert(test_server.mouse_state.pressed_button == 0x110);
	assert(test_server.mouse_state.press_x == 500.0);
	assert(test_server.mouse_state.press_y == 400.0);
	teardown_cursor_init();
	printf("  PASS: handle_cursor_button_press\n");
}

/*
 * tapFingers: a press and release that are a tap left out never get
 * anywhere; any other press is only kept till what comes next.
 */
static void
test_handle_cursor_button_tap(void)
{
	setup_with_cursor_init();
	struct wlr_pointer ptr = {0};
	struct wlr_pointer_button_event press = {
		.pointer = &ptr, .time_msec = 3000, .button = 0x110,
		.state = WL_POINTER_BUTTON_STATE_PRESSED,
	}, release = press;
	release.time_msec = 3090;
	release.state = WL_POINTER_BUTTON_STATE_RELEASED;
	struct wl_listener *button = &test_server.cursor_button;
	struct wm_mouse_state *ms = &test_server.mouse_state;
	test_server.wl_event_loop = (struct wl_event_loop *)&ptr;
	test_cursor.x = 500;
	test_cursor.y = 400;
	reset_globals();
	g_tap_dropped = 1;

	/* A tap */
	g_is_tap = true;
	button->notify(button, &press);
	assert(!ms->button_pressed && test_server.held_tap.idle);
	button->notify(button, &release);
	assert(ms->pressed_button == 0 && !test_server.held_tap.idle);

	/* The button: nothing else comes with the press */
	button->notify(button, &press);
	assert(!ms->button_pressed);
	g_idle_func(g_idle_data);
	assert(ms->button_pressed && ms->pressed_button == 0x110);
	assert(!test_server.held_tap.idle);
	button->notify(button, &release);
	assert(!ms->button_pressed);

	/* A motion after the press finds it done */
	struct wlr_pointer_motion_event motion = {
		.pointer = &ptr, .time_msec = 3010, .delta_x = 1 };
	button->notify(button, &press);
	test_server.cursor_motion.notify(&test_server.cursor_motion, &motion);
	assert(ms->button_pressed && !test_server.held_tap.idle);
	button->notify(button, &release);
	assert(!ms->button_pressed);

	/* A click that came together, but isn't a tap */
	g_is_tap = false;
	ms->pressed_button = 0;
	button->notify(button, &press);
	button->notify(button, &release);
	assert(ms->pressed_button == 0x110 && !ms->button_pressed);
	assert(!test_server.held_tap.idle);

	/* Taps that click aren't held */
	g_tap_dropped = 0;
	button->notify(button, &press);
	assert(ms->button_pressed);
	test_server.wl_event_loop = NULL;
	teardown_cursor_init();
	printf("  PASS: handle_cursor_button_tap\n");
}

/*
 * Test 66: handle_cursor_button release clears mouse state.
 */
static void
test_handle_cursor_button_release(void)
{
	setup_with_cursor_init();
	struct wlr_pointer ptr = {0};

	/* First, press */
	test_server.mouse_state.button_pressed = true;
	test_server.mouse_state.pressed_button = 0x110;
	test_server.mouse_state.press_x = 500;
	test_server.mouse_state.press_y = 400;
	test_server.cursor_mode = WM_CURSOR_PASSTHROUGH;

	struct wlr_pointer_button_event release_event = {
		.pointer = &ptr,
		.time_msec = 3100,
		.button = 0x110,
		.state = WL_POINTER_BUTTON_STATE_RELEASED,
	};

	test_cursor.x = 500;
	test_cursor.y = 400;
	reset_globals();
	test_server.cursor_button.notify(
		&test_server.cursor_button, &release_event);

	/* After release, button_pressed should be cleared */
	assert(test_server.mouse_state.button_pressed == false);
	teardown_cursor_init();
	printf("  PASS: handle_cursor_button_release\n");
}

/*
 * Test 67: handle_cursor_button blocked when session is locked.
 */
static void
test_handle_cursor_button_locked(void)
{
	setup_with_cursor_init();
	test_server.session_lock.locked = true;

	struct wlr_pointer ptr = {0};
	struct wlr_pointer_button_event event = {
		.pointer = &ptr,
		.time_msec = 4000,
		.button = 0x110,
		.state = WL_POINTER_BUTTON_STATE_PRESSED,
	};

	test_server.mouse_state.button_pressed = false;
	test_server.cursor_button.notify(
		&test_server.cursor_button, &event);

	/* Should not record state when locked */
	assert(test_server.mouse_state.button_pressed == false);
	teardown_cursor_init();
	printf("  PASS: handle_cursor_button_locked\n");
}

/*
 * Test 68: handle_cursor_axis forwards scroll event.
 */
static void
test_handle_cursor_axis(void)
{
	setup_with_cursor_init();
	struct wlr_pointer ptr = {0};
	struct wlr_pointer_axis_event event = {
		.pointer = &ptr,
		.time_msec = 5000,
		.orientation = WL_POINTER_AXIS_VERTICAL_SCROLL,
		.delta = 15.0,
		.delta_discrete = 1,
		.source = 0,
		.relative_direction = 0,
	};

	test_server.cursor_axis.notify(
		&test_server.cursor_axis, &event);
	/* No crash — forwarded to seat */
	teardown_cursor_init();
	printf("  PASS: handle_cursor_axis\n");
}

/* Over the toolbar: it takes the wheel, unless the screen is locked */
static void
test_handle_cursor_axis_locked(void)
{
	setup_with_cursor_init();
	struct wlr_pointer ptr = {0};
	struct wlr_pointer_axis_event event = {
		.pointer = &ptr,
		.time_msec = 5000,
		.orientation = WL_POINTER_AXIS_VERTICAL_SCROLL,
		.delta = 15.0,
	};
	g_toolbar_contains = true;
	g_toolbar_scroll_count = 0;
	g_axis_notify_count = 0;
	test_server.cursor_axis.notify(&test_server.cursor_axis, &event);
	assert(g_toolbar_scroll_count == 1 && g_axis_notify_count == 0);

	test_server.session_lock.locked = true;
	test_server.cursor_axis.notify(&test_server.cursor_axis, &event);
	assert(g_toolbar_scroll_count == 1 && g_axis_notify_count == 1);

	test_server.session_lock.locked = false;
	g_toolbar_contains = false;
	teardown_cursor_init();
	printf("  PASS: handle_cursor_axis_locked\n");
}

/* horizontalScroll: false drops sideways scrolling, and only that */
static void
test_handle_cursor_axis_horizontal_off(void)
{
	setup_with_cursor_init();
	struct wlr_pointer ptr = {0};
	struct wlr_pointer_axis_event event = {
		.pointer = &ptr,
		.time_msec = 5000,
		.orientation = WL_POINTER_AXIS_HORIZONTAL_SCROLL,
		.delta = 15.0,
		.source = 1, /* finger */
	};

	g_axis_notify_count = 0;
	test_server.cursor_axis.notify(&test_server.cursor_axis, &event);
	assert(g_axis_notify_count == 1);

	g_horizontal_scroll = false;
	test_server.cursor_axis.notify(&test_server.cursor_axis, &event);
	assert(g_axis_notify_count == 1);

	event.orientation = WL_POINTER_AXIS_VERTICAL_SCROLL;
	test_server.cursor_axis.notify(&test_server.cursor_axis, &event);
	assert(g_axis_notify_count == 2);

	g_horizontal_scroll = true;
	teardown_cursor_init();
	printf("  PASS: handle_cursor_axis_horizontal_off\n");
}

/*
 * Test 69: handle_cursor_frame forwards frame event.
 */
static void
test_handle_cursor_frame(void)
{
	setup_with_cursor_init();
	test_server.cursor_frame.notify(
		&test_server.cursor_frame, NULL);
	teardown_cursor_init();
	printf("  PASS: handle_cursor_frame\n");
}

/*
 * Test 70: touch event handlers (touch_down, touch_up, touch_motion).
 */
static void
test_handle_touch_events(void)
{
	setup_with_cursor_init();

	/* Touch down */
	struct wlr_touch touch = {0};
	struct wlr_touch_down_event down_event = {
		.touch = &touch,
		.time_msec = 6000,
		.touch_id = 1,
		.x = 0.5,
		.y = 0.5,
	};
	test_server.cursor_touch_down.notify(
		&test_server.cursor_touch_down, &down_event);

	/* Touch motion */
	struct wlr_touch_motion_event motion_event = {
		.touch = &touch,
		.time_msec = 6100,
		.touch_id = 1,
		.x = 0.6,
		.y = 0.6,
	};
	test_server.cursor_touch_motion.notify(
		&test_server.cursor_touch_motion, &motion_event);

	/* Touch up */
	struct wlr_touch_up_event up_event = {
		.touch = &touch,
		.time_msec = 6200,
		.touch_id = 1,
	};
	test_server.cursor_touch_up.notify(
		&test_server.cursor_touch_up, &up_event);

	/* Touch frame */
	test_server.cursor_touch_frame.notify(
		&test_server.cursor_touch_frame, NULL);

	teardown_cursor_init();
	printf("  PASS: handle_touch_events\n");
}

/*
 * Test 71: touch cancel handler.
 */
static void
test_handle_touch_cancel(void)
{
	setup_with_cursor_init();

	test_server.cursor_touch_cancel.notify(
		&test_server.cursor_touch_cancel, NULL);
	/* No touch points in list, no crash */
	teardown_cursor_init();
	printf("  PASS: handle_touch_cancel\n");
}

/* The workspace swipe: not on the lock screen */
static void
test_handle_swipe_locked(void)
{
	setup_with_cursor_init();
	struct wm_config *saved = test_server.config, config = {0};
	config.gesture_workspace_switch = true;
	config.gesture_workspace_fingers = 3;
	config.gesture_swipe_threshold = 100.0;
	test_server.config = &config;
	struct wlr_pointer_swipe_begin_event begin = { .fingers = 3 };
	struct wlr_pointer_swipe_update_event update = { .dx = 150.0 };
	struct wlr_pointer_swipe_end_event end = {0};

	for (int locked = 0; locked < 2; locked++) {
		g_switch_next_count = 0;
		test_server.session_lock.locked = locked;
		test_server.cursor_swipe_begin.notify(
			&test_server.cursor_swipe_begin, &begin);
		test_server.cursor_swipe_update.notify(
			&test_server.cursor_swipe_update, &update);
		test_server.cursor_swipe_end.notify(
			&test_server.cursor_swipe_end, &end);
		assert(g_switch_next_count == (locked ? 0 : 1));
	}

	test_server.session_lock.locked = false;
	test_server.config = saved;
	teardown_cursor_init();
	printf("  PASS: handle_swipe_locked\n");
}

/*
 * Test 72: gesture handlers (swipe, pinch, hold).
 */
static void
test_handle_gesture_events(void)
{
	setup_with_cursor_init();

	/* Swipe begin */
	struct wlr_pointer_swipe_begin_event swipe_begin = {
		.time_msec = 7000, .fingers = 3,
	};
	test_server.cursor_swipe_begin.notify(
		&test_server.cursor_swipe_begin, &swipe_begin);

	/* Swipe update */
	struct wlr_pointer_swipe_update_event swipe_update = {
		.time_msec = 7100, .dx = 10.0, .dy = 5.0,
	};
	test_server.cursor_swipe_update.notify(
		&test_server.cursor_swipe_update, &swipe_update);

	/* Swipe end */
	struct wlr_pointer_swipe_end_event swipe_end = {
		.time_msec = 7200, .cancelled = false,
	};
	test_server.cursor_swipe_end.notify(
		&test_server.cursor_swipe_end, &swipe_end);

	/* Pinch begin */
	struct wlr_pointer_pinch_begin_event pinch_begin = {
		.time_msec = 8000, .fingers = 2,
	};
	test_server.cursor_pinch_begin.notify(
		&test_server.cursor_pinch_begin, &pinch_begin);

	/* Pinch update */
	struct wlr_pointer_pinch_update_event pinch_update = {
		.time_msec = 8100, .dx = 1.0, .dy = 2.0,
		.scale = 1.5, .rotation = 0.1,
	};
	test_server.cursor_pinch_update.notify(
		&test_server.cursor_pinch_update, &pinch_update);

	/* Pinch end */
	struct wlr_pointer_pinch_end_event pinch_end = {
		.time_msec = 8200, .cancelled = false,
	};
	test_server.cursor_pinch_end.notify(
		&test_server.cursor_pinch_end, &pinch_end);

	/* Hold begin */
	struct wlr_pointer_hold_begin_event hold_begin = {
		.time_msec = 9000, .fingers = 3,
	};
	test_server.cursor_hold_begin.notify(
		&test_server.cursor_hold_begin, &hold_begin);

	/* Hold end */
	struct wlr_pointer_hold_end_event hold_end = {
		.time_msec = 9100, .cancelled = true,
	};
	test_server.cursor_hold_end.notify(
		&test_server.cursor_hold_end, &hold_end);

	teardown_cursor_init();
	printf("  PASS: handle_gesture_events\n");
}

/*
 * Test 73: handle_cursor_button release ends interactive move mode.
 */
static void
test_handle_button_release_ends_move(void)
{
	setup_with_cursor_init();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 100;
	view.y = 200;

	test_server.cursor_mode = WM_CURSOR_MOVE;
	test_server.grabbed_view = &view;
	test_server.snap_zone = WM_SNAP_ZONE_NONE;

	struct wlr_pointer ptr = {0};
	struct wlr_pointer_button_event event = {
		.pointer = &ptr,
		.time_msec = 10000,
		.button = 0x110,
		.state = WL_POINTER_BUTTON_STATE_RELEASED,
	};

	test_server.cursor_button.notify(
		&test_server.cursor_button, &event);

	/* Interactive mode should be cleared */
	assert(test_server.cursor_mode == WM_CURSOR_PASSTHROUGH);
	assert(test_server.grabbed_view == NULL);
	/* The client under it is entered again, to set its cursor */
	assert(g_clear_focus_count == 1);
	teardown_cursor_init();
	printf("  PASS: handle_button_release_ends_move\n");
}

/* gripMargin: the grip of the window on top, unless something is over it */
static void
test_view_at_grip_margin(void)
{
	setup();
	/* scene > layer > a, b (over a); scene > panel (over the layer) */
	struct wlr_scene_tree *scene = &test_server.scene->tree;
	struct wlr_scene_tree layer = {0}, a_tree = {0}, b_tree = {0};
	struct wlr_scene_tree panel = {0};
	wl_list_init(&scene->children);
	wl_list_init(&layer.children);
	layer.node.parent = panel.node.parent = scene;
	a_tree.node.parent = b_tree.node.parent = &layer;
	wl_list_insert(scene->children.prev, &layer.node.link);
	wl_list_insert(scene->children.prev, &panel.node.link);
	wl_list_insert(layer.children.prev, &a_tree.node.link);
	wl_list_insert(layer.children.prev, &b_tree.node.link);
	struct wm_decoration da = {0}, db = {0};
	struct wm_view a = { .server = &test_server, .decoration = &da,
		.scene_tree = &a_tree };
	struct wm_view b = { .server = &test_server, .decoration = &db,
		.scene_tree = &b_tree };
	a_tree.node.data = &a;
	b_tree.node.data = &b;
	wl_list_insert(&test_server.views, &a.link);
	wl_list_insert(&test_server.views, &b.link);
	struct wlr_scene_buffer in_a = {0}, in_b = {0}, in_panel = {0};
	in_a.node.type = in_b.node.type = in_panel.node.type =
		WLR_SCENE_NODE_RECT;
	in_a.node.parent = &a_tree;
	in_b.node.parent = &b_tree;
	in_panel.node.parent = &panel;

	struct wlr_surface *surface = NULL;
	double sx, sy;
#define AT() view_at(&test_server, 10, 10, &surface, &sx, &sy)
	g_in_margin[0] = &da;
	g_node_at = NULL;
	assert(AT() == NULL);		/* off */
	test_config.grip_margin = 8;
	assert(AT() == &a);		/* over the desktop */
	g_node_at = &in_b.node;
	assert(AT() == &b);		/* b covers it */
	g_node_at = &in_panel.node;
	assert(AT() == NULL);		/* so does the panel */
	g_in_margin[0] = &db;
	g_node_at = &in_a.node;
	assert(AT() == &b);		/* b's, over a */
	g_in_margin[1] = &da;
	g_node_at = NULL;
	assert(AT() == &b);		/* both: the one on top */
	wl_list_remove(&a.link);
	wl_list_insert(&test_server.views, &a.link);
	assert(AT() == &b);
#undef AT
	g_in_margin[0] = g_in_margin[1] = NULL;
	wl_list_remove(&a.link);
	wl_list_remove(&b.link);
	printf("  PASS: view_at_grip_margin\n");
}

/* The cursor over a frame: a corner on the grips, else the arrow; the
 * client's own over its surface */
static void
test_cursor_image(void)
{
	setup();
	struct wm_decoration deco = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.decoration = &deco;

	g_region = WM_DECOR_REGION_GRIP_RIGHT;
	show_cursor_over(&test_server, &view, NULL);
	assert(strcmp(g_xcursor, "se-resize") == 0);
	g_region = WM_DECOR_REGION_GRIP_LEFT;
	show_cursor_over(&test_server, &view, NULL);
	assert(strcmp(g_xcursor, "sw-resize") == 0);
	g_region = WM_DECOR_REGION_TITLEBAR;
	show_cursor_over(&test_server, &view, NULL);
	assert(strcmp(g_xcursor, "default") == 0);
	g_xcursor = NULL;
	show_cursor_over(&test_server, NULL, NULL);
	assert(strcmp(g_xcursor, "default") == 0);

	/* Entering a surface: the arrow, until its client says; moving on
	 * it leaves the client's alone */
	struct wlr_surface surface = {0};
	g_xcursor = NULL;
	show_cursor_over(&test_server, &view, &surface);
	assert(strcmp(g_xcursor, "default") == 0);
	test_seat.pointer_state.focused_surface = &surface;
	g_xcursor = NULL;
	show_cursor_over(&test_server, &view, &surface);
	assert(g_xcursor == NULL);
	test_seat.pointer_state.focused_surface = NULL;

	test_server.cursor_mode = WM_CURSOR_MOVE;
	wm_cursor_show_grab(&test_server);
	assert(strcmp(g_xcursor, "all-scroll") == 0);
	test_server.cursor_mode = WM_CURSOR_RESIZE;
	test_server.resize_edges = WLR_EDGE_BOTTOM | WLR_EDGE_LEFT;
	wm_cursor_show_grab(&test_server);
	assert(strcmp(g_xcursor, "sw-resize") == 0);
	test_server.cursor_mode = WM_CURSOR_PASSTHROUGH;
	g_region = WM_DECOR_REGION_NONE;
	printf("  PASS: cursor_image\n");
}

/*
 * Test 74: handle_cursor_button release ends interactive resize
 * with wireframe, applying the wireframe geometry.
 */
static void
test_handle_button_release_wireframe_resize(void)
{
	setup_with_cursor_init();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 0;
	view.y = 0;

	test_server.cursor_mode = WM_CURSOR_RESIZE;
	test_server.grabbed_view = &view;
	test_server.snap_zone = WM_SNAP_ZONE_NONE;
	test_server.wireframe_active = true;
	test_server.wireframe_x = 50;
	test_server.wireframe_y = 60;
	test_server.wireframe_w = 500;
	test_server.wireframe_h = 400;

	struct wlr_pointer ptr = {0};
	struct wlr_pointer_button_event event = {
		.pointer = &ptr,
		.time_msec = 11000,
		.button = 0x110,
		.state = WL_POINTER_BUTTON_STATE_RELEASED,
	};

	reset_globals();
	test_server.cursor_button.notify(
		&test_server.cursor_button, &event);

	/* Wireframe geometry should be applied to view */
	assert(view.x == 50);
	assert(view.y == 60);
	assert(toplevel.width == 500);
	assert(toplevel.height == 400);
	assert(test_server.cursor_mode == WM_CURSOR_PASSTHROUGH);
	assert(test_server.wireframe_active == false);
	teardown_cursor_init();
	printf("  PASS: handle_button_release_wireframe_resize\n");
}

/*
 * Test 75: handle_cursor_button release with snap zone applies snap geometry.
 */
static void
test_handle_button_release_snap_zone(void)
{
	setup_with_cursor_init();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 100;
	view.y = 100;

	test_server.cursor_mode = WM_CURSOR_MOVE;
	test_server.grabbed_view = &view;
	test_server.snap_zone = WM_SNAP_ZONE_LEFT_HALF;
	test_server.snap_preview_box = (struct wlr_box){0, 0, 960, 1080};
	test_server.grab_start_plain = true;
	test_server.grab_start = (struct wlr_box){30, 40, 300, 200};
	stub_snap_tile_count = 0;

	struct wlr_pointer ptr = {0};
	struct wlr_pointer_button_event event = {
		.pointer = &ptr,
		.time_msec = 12000,
		.button = 0x110,
		.state = WL_POINTER_BUTTON_STATE_RELEASED,
	};

	reset_globals();
	test_server.cursor_button.notify(
		&test_server.cursor_button, &event);

	/* The zone is a cell of the head, and what it is restored to is what
	 * the drag began with, not where it took the window */
	assert(stub_snap_tile_count == 1);
	assert(stub_snap_tile_cell[0] == 0 && stub_snap_tile_cell[1] == 0);
	assert(stub_snap_tile_cell[2] == 500 && stub_snap_tile_cell[3] == 1000);
	assert(stub_snap_tile_prev.x == 30 && stub_snap_tile_prev.y == 40);
	assert(stub_snap_tile_prev.width == 300);
	assert(test_server.cursor_mode == WM_CURSOR_PASSTHROUGH);
	assert(test_server.snap_zone == WM_SNAP_ZONE_NONE);
	teardown_cursor_init();
	printf("  PASS: handle_button_release_snap_zone\n");
}

/*
 * Test 76: get_cursor_context returns DESKTOP when no view under cursor.
 */
static void
test_get_cursor_context_desktop(void)
{
	setup();
	test_cursor.x = 500;
	test_cursor.y = 400;
	struct wm_view *view = NULL;
	uint32_t ctx = get_cursor_context(&test_server, &view);
	assert(ctx == (WM_MOUSE_CTX_GLOBAL | WM_MOUSE_CTX_DESKTOP));
	assert(view == NULL);
	printf("  PASS: get_cursor_context_desktop\n");
}

/*
 * A surface that belongs to no managed window (an X11 popup menu, an xdg
 * popup, a layer-shell panel) is the application's: no desktop binding
 * (OnDesktop Mouse1 :HideMenus) is for it.  A buffer that is no surface (the
 * wallpaper) is still the desktop.
 */
static void
test_get_cursor_context_popup_surface(void)
{
	setup();
	test_cursor.x = 500;
	test_cursor.y = 400;

	struct wlr_surface popup = {0};
	struct wlr_scene_buffer buffer = {0};
	buffer.node.type = WLR_SCENE_NODE_BUFFER;
	struct wlr_scene_surface scene_surface = { .surface = &popup };
	g_node_at = &buffer.node;
	g_scene_surface = &scene_surface;

	struct wm_view *view = (struct wm_view *)&buffer;
	uint32_t ctx = get_cursor_context(&test_server, &view);
	assert(ctx == 0);
	assert(view == NULL);

	/* a buffer of no surface: the desktop */
	g_scene_surface = NULL;
	view = NULL;
	ctx = get_cursor_context(&test_server, &view);
	assert(ctx == (WM_MOUSE_CTX_GLOBAL | WM_MOUSE_CTX_DESKTOP));

	g_node_at = NULL;
	printf("  PASS: get_cursor_context_popup_surface\n");
}

/*
 * The toolbar (and its tray, tooltips and wheel) is not under the pointer
 * when a fullscreen window is drawn over it: that window's clicks are its.
 */
static void
test_pointer_on_toolbar_not_under_fullscreen(void)
{
	setup();
	g_toolbar_contains = true;

	/* Nothing over it, or the toolbar's own node: it is */
	g_node_at = NULL;
	assert(wm_pointer_on_toolbar(&test_server, 10, 10));
	struct wlr_scene_tree own_tree = {0};
	struct wlr_scene_buffer own = {0};
	own.node.type = WLR_SCENE_NODE_BUFFER;
	own.node.parent = &own_tree;
	g_node_at = &own.node;
	assert(wm_pointer_on_toolbar(&test_server, 10, 10));

	/* A window over it: only a fullscreen one covers it */
	struct wm_view view = {0};
	view.server = &test_server;
	wl_list_insert(&test_server.views, &view.link);
	struct wlr_scene_tree tree = {0};
	tree.node.data = &view;
	struct wlr_scene_buffer buffer = {0};
	buffer.node.type = WLR_SCENE_NODE_BUFFER;
	buffer.node.parent = &tree;
	g_node_at = &buffer.node;

	view.fullscreen = false;
	assert(wm_pointer_on_toolbar(&test_server, 10, 10));
	view.fullscreen = true;
	assert(!wm_pointer_on_toolbar(&test_server, 10, 10));

	/* Outside the toolbar's rectangle it never is */
	view.fullscreen = false;
	g_toolbar_contains = false;
	assert(!wm_pointer_on_toolbar(&test_server, 10, 10));

	wl_list_remove(&view.link);
	g_node_at = NULL;
	printf("  PASS: pointer_on_toolbar_not_under_fullscreen\n");
}

/*
 * Test 77: get_cursor_context returns SLIT when cursor over slit.
 */
static void
test_get_cursor_context_slit(void)
{
	setup();
	struct wm_slit slit = {0};
	slit.visible = true;
	slit.hidden = false;
	slit.x = 100;
	slit.y = 200;
	slit.width = 64;
	slit.height = 400;
	test_server.slit = &slit;

	test_cursor.x = 130;
	test_cursor.y = 350;
	struct wm_view *view = NULL;
	uint32_t ctx = get_cursor_context(&test_server, &view);
	assert(ctx == WM_MOUSE_CTX_SLIT);
	assert(view == NULL);
	printf("  PASS: get_cursor_context_slit\n");
}

/*
 * Test 78: get_cursor_context returns DESKTOP when slit is hidden.
 */
static void
test_get_cursor_context_slit_hidden(void)
{
	setup();
	struct wm_slit slit = {0};
	slit.visible = true;
	slit.hidden = true;
	slit.x = 100;
	slit.y = 200;
	slit.width = 64;
	slit.height = 400;
	test_server.slit = &slit;

	test_cursor.x = 130;
	test_cursor.y = 350;
	struct wm_view *view = NULL;
	uint32_t ctx = get_cursor_context(&test_server, &view);
	assert(ctx == (WM_MOUSE_CTX_GLOBAL | WM_MOUSE_CTX_DESKTOP));
	printf("  PASS: get_cursor_context_slit_hidden\n");
}

/*
 * Test 79: get_cursor_context cursor outside slit returns DESKTOP.
 */
static void
test_get_cursor_context_slit_outside(void)
{
	setup();
	struct wm_slit slit = {0};
	slit.visible = true;
	slit.hidden = false;
	slit.x = 100;
	slit.y = 200;
	slit.width = 64;
	slit.height = 400;
	test_server.slit = &slit;

	test_cursor.x = 50; /* outside slit */
	test_cursor.y = 350;
	struct wm_view *view = NULL;
	uint32_t ctx = get_cursor_context(&test_server, &view);
	assert(ctx == (WM_MOUSE_CTX_GLOBAL | WM_MOUSE_CTX_DESKTOP));
	printf("  PASS: get_cursor_context_slit_outside\n");
}

/*
 * Test 80: process_cursor_motion passthrough with sloppy focus policy.
 */
static void
test_process_cursor_motion_sloppy_focus(void)
{
	setup();
	test_server.cursor_mode = WM_CURSOR_PASSTHROUGH;
	test_config.focus_policy = WM_FOCUS_SLOPPY;
	test_cursor.x = 500;
	test_cursor.y = 400;

	reset_globals();
	process_cursor_motion(&test_server, 1000);
	/* No view found (stub), so no focus change occurs */
	assert(g_focus_view_count == 0);
	printf("  PASS: process_cursor_motion_sloppy_focus\n");
}

/*
 * Test 81: process_cursor_motion with drag icon tree set.
 */
static void
test_process_cursor_motion_drag_icon(void)
{
	setup();
	struct wlr_scene_tree drag_tree = {0};
	test_server.drag_icon_tree = &drag_tree;
	test_server.cursor_mode = WM_CURSOR_PASSTHROUGH;
	test_cursor.x = 200;
	test_cursor.y = 300;

	reset_globals();
	process_cursor_motion(&test_server, 1000);

	/* Drag icon position should be updated */
	assert(drag_tree.node.x == 200);
	assert(drag_tree.node.y == 300);

	test_server.drag_icon_tree = NULL;
	printf("  PASS: process_cursor_motion_drag_icon\n");
}






/*
 * Test 87: handle_cursor_button release ends wireframe move mode.
 */
static void
test_handle_button_release_wireframe_move(void)
{
	setup_with_cursor_init();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 0;
	view.y = 0;

	test_server.cursor_mode = WM_CURSOR_MOVE;
	test_server.grabbed_view = &view;
	test_server.snap_zone = WM_SNAP_ZONE_NONE;
	test_server.wireframe_active = true;
	test_server.wireframe_x = 150;
	test_server.wireframe_y = 250;
	test_server.wireframe_w = 800;
	test_server.wireframe_h = 600;

	struct wlr_pointer ptr = {0};
	struct wlr_pointer_button_event event = {
		.pointer = &ptr,
		.time_msec = 13000,
		.button = 0x110,
		.state = WL_POINTER_BUTTON_STATE_RELEASED,
	};

	test_server.cursor_button.notify(
		&test_server.cursor_button, &event);

	/* Wireframe position applied to view */
	assert(view.x == 150);
	assert(view.y == 250);
	assert(test_server.wireframe_active == false);
	assert(test_server.cursor_mode == WM_CURSOR_PASSTHROUGH);
	teardown_cursor_init();
	printf("  PASS: handle_button_release_wireframe_move\n");
}

/*
 * Test 88: snap_zone_check with snapping enabled but no output
 * destroys any existing preview.
 */
static void
test_snap_zone_check_no_output(void)
{
	setup();
	test_config.enable_window_snapping = true;
	test_server.snap_zone = WM_SNAP_ZONE_LEFT_HALF;
	/* wlr_output_layout_output_at returns NULL, so no output found */
	snap_zone_check(&test_server);
	assert(test_server.snap_zone == WM_SNAP_ZONE_NONE);
	printf("  PASS: snap_zone_check_no_output\n");
}

/*
 * Test 89: handle_cursor_button press with double-click timing.
 */
static void
test_handle_cursor_button_double_click(void)
{
	setup_with_cursor_init();
	struct wlr_pointer ptr = {0};

	/* First click */
	struct wlr_pointer_button_event click1 = {
		.pointer = &ptr,
		.time_msec = 14000,
		.button = 0x110,
		.state = WL_POINTER_BUTTON_STATE_PRESSED,
	};
	test_cursor.x = 500;
	test_cursor.y = 400;
	test_server.cursor_button.notify(
		&test_server.cursor_button, &click1);

	/* Second click within double-click interval */
	struct wlr_pointer_button_event click2 = {
		.pointer = &ptr,
		.time_msec = 14100, /* 100ms later */
		.button = 0x110,
		.state = WL_POINTER_BUTTON_STATE_PRESSED,
	};
	test_server.cursor_button.notify(
		&test_server.cursor_button, &click2);

	/* Double-click detected but no binding matched,
	 * so default action still runs */
	assert(test_server.mouse_state.last_button == 0x110);
	teardown_cursor_init();
	printf("  PASS: handle_cursor_button_double_click\n");
}

/*
 * Test 90: handle_cursor_button release saves snap geometry for
 * view that wasn't already maximized.
 */
static void
test_handle_button_release_snap_saves_geometry(void)
{
	setup_with_cursor_init();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wlr_xdg_surface xdg_surface = {0};
	toplevel.base = &xdg_surface;
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 100;
	view.y = 150;
	view.maximized = false;
	view.fullscreen = false;
	view.lhalf = false;
	view.rhalf = false;

	test_server.cursor_mode = WM_CURSOR_MOVE;
	test_server.grabbed_view = &view;
	test_server.snap_zone = WM_SNAP_ZONE_RIGHT_HALF;
	test_server.snap_preview_box = (struct wlr_box){960, 0, 960, 1080};
	test_server.grab_start_plain = true;
	test_server.grab_start = (struct wlr_box){100, 150, 800, 600};
	stub_snap_tile_count = 0;

	struct wlr_pointer ptr = {0};
	struct wlr_pointer_button_event event = {
		.pointer = &ptr,
		.time_msec = 15000,
		.button = 0x110,
		.state = WL_POINTER_BUTTON_STATE_RELEASED,
	};

	test_server.cursor_button.notify(
		&test_server.cursor_button, &event);

	/* Original geometry should have been saved */
	assert(view.saved_geometry.x == 100);
	assert(view.saved_geometry.y == 150);
	assert(view.saved_geometry.width == 800);
	assert(view.saved_geometry.height == 600);
	/* It is tiled to the right half, with that to go back to */
	assert(stub_snap_tile_count == 1);
	assert(stub_snap_tile_cell[0] == 500 && stub_snap_tile_cell[2] == 500);
	assert(stub_snap_tile_prev.x == 100 && stub_snap_tile_prev.width == 800);
	teardown_cursor_init();
	printf("  PASS: handle_button_release_snap_saves_geometry\n");
}

/*
 * Test 91: process_cursor_resize with left-only edge.
 */
static void
test_process_cursor_resize_left_only(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 200;
	view.y = 100;

	test_server.grabbed_view = &view;
	test_server.cursor_mode = WM_CURSOR_RESIZE;
	test_server.resize_edges = WLR_EDGE_LEFT;
	test_server.grab_x = 200;
	test_server.grab_y = 300;
	test_server.grab_geobox = (struct wlr_box){200, 100, 600, 400};
	test_config.opaque_resize = true;

	test_cursor.x = 150; /* dx = -50 */
	test_cursor.y = 300;
	reset_globals();
	process_cursor_resize(&test_server, 0);

	/* x should shift left by 50, width should grow by 50 */
	assert(view.x == 150);
	assert(toplevel.width == 650);
	/* y and height unchanged (no vertical edge) */
	assert(view.y == 100);
	assert(toplevel.height == 400);
	printf("  PASS: process_cursor_resize_left_only\n");
}

/*
 * Test 92: process_cursor_resize with top-only edge.
 */
static void
test_process_cursor_resize_top_only(void)
{
	setup();
	struct wlr_scene_tree tree = {0};
	struct wlr_xdg_toplevel toplevel = {0};
	struct wm_view view = {0};
	view.server = &test_server;
	view.scene_tree = &tree;
	view.xdg_toplevel = &toplevel;
	view.x = 100;
	view.y = 200;

	test_server.grabbed_view = &view;
	test_server.cursor_mode = WM_CURSOR_RESIZE;
	test_server.resize_edges = WLR_EDGE_TOP;
	test_server.grab_x = 300;
	test_server.grab_y = 200;
	test_server.grab_geobox = (struct wlr_box){100, 200, 500, 400};
	test_config.opaque_resize = true;

	test_cursor.x = 300;
	test_cursor.y = 170; /* dy = -30 */
	reset_globals();
	process_cursor_resize(&test_server, 0);

	/* y should shift up by 30, height should grow by 30 */
	assert(view.y == 170);
	assert(toplevel.height == 430);
	/* x and width unchanged (no horizontal edge) */
	assert(view.x == 100);
	assert(toplevel.width == 500);
	printf("  PASS: process_cursor_resize_top_only\n");
}

/*
 * Test 93: position_overlay_destroy with non-NULL overlay.
 */
static void
test_position_overlay_destroy_with_overlay(void)
{
	setup();
	struct wlr_scene_buffer fake_buf = {0};
	test_server.position_overlay = &fake_buf;
	reset_globals();
	position_overlay_destroy(&test_server);
	assert(test_server.position_overlay == NULL);
	assert(g_scene_node_destroy_count == 1);
	printf("  PASS: position_overlay_destroy_with_overlay\n");
}

/*
 * Test 94: snap_preview_destroy with non-NULL preview.
 */
static void
test_snap_preview_destroy_with_preview(void)
{
	setup();
	struct wlr_scene_buffer fake_buf = {0};
	test_server.snap_preview = &fake_buf;
	test_server.snap_zone = WM_SNAP_ZONE_RIGHT_HALF;
	reset_globals();
	snap_preview_destroy(&test_server);
	assert(test_server.snap_preview == NULL);
	assert(test_server.snap_zone == WM_SNAP_ZONE_NONE);
	assert(g_scene_node_destroy_count == 1);
	printf("  PASS: snap_preview_destroy_with_preview\n");
}

/*
 * Test 95: wireframe_show called twice reuses existing rects.
 */
static void
test_wireframe_show_reuse(void)
{
	setup();
	/* First call creates, second resizes */
	wireframe_show(&test_server, 10, 20, 100, 100);
	assert(test_server.wireframe_active == true);
	wireframe_show(&test_server, 20, 30, 200, 200);
	assert(test_server.wireframe_x == 20);
	assert(test_server.wireframe_y == 30);
	assert(test_server.wireframe_w == 200);
	assert(test_server.wireframe_h == 200);
	printf("  PASS: wireframe_show_reuse\n");
}

/*
 * Test 96: pixel_buffer_destroy frees memory (exercise code path).
 */
static void
test_pixel_buffer_destroy(void)
{
	struct wm_pixel_buffer *buf =
		calloc(1, sizeof(*buf));
	assert(buf);
	buf->data = malloc(256);
	assert(buf->data);
	buf->format = DRM_FORMAT_ARGB8888;
	buf->stride = 16;

	/* Call destroy - should free data and the buffer struct */
	pixel_buffer_destroy(&buf->base);
	/* No crash or leak */
	printf("  PASS: pixel_buffer_destroy\n");
}

/*
 * Mouse bindings run their command against the clicked window, through
 * the dispatcher shared with keys and IPC.
 */
static void
test_execute_mousebind_targets_clicked_view(void)
{
	setup();
	struct wm_view view = {0};
	struct wm_command cmd = { .action = WM_ACTION_RAISE };
	struct wm_mousebind bind = { .action = WM_ACTION_RAISE,
		.command = &cmd };
	g_command_execute_count = 0;
	execute_mousebind(&test_server, &bind, &view);
	assert(g_command_execute_count == 1);
	assert(g_last_command == &cmd);
	assert(g_last_command_target == &view);
	printf("  PASS: execute_mousebind_targets_clicked_view\n");
}

static void
test_execute_mouse_action_forwards(void)
{
	setup();
	struct wm_view view = {0};
	g_action_on_count = 0;
	execute_mouse_action(&test_server, WM_ACTION_CLOSE, NULL, &view);
	assert(g_action_on_count == 1);
	assert(g_last_action_on == WM_ACTION_CLOSE);
	assert(g_last_action_target == &view);
	printf("  PASS: execute_mouse_action_forwards\n");
}

int
main(void)
{
	test_execute_mousebind_targets_clicked_view();
	test_execute_mouse_action_forwards();
	printf("test_cursor_snap:\n");

	/* region_to_context mapping tests */
	test_region_to_context_titlebar();
	test_region_to_context_borders();
	test_region_to_context_grips();
	test_region_to_context_client_and_none();

	/* snap_zone_detect tests */
	test_snap_zone_detect_center();
	test_snap_zone_detect_edges();
	test_snap_zone_detect_corners();
	test_snap_zone_detect_threshold();
	test_snap_zone_detect_offset_usable();
	test_snap_zone_detect_boundary();
	test_snap_zone_detect_null_config();

	/* snap_zone_geometry tests */
	test_snap_zone_geometry_left_half();
	test_snap_zone_geometry_right_half();
	test_snap_zone_geometry_quarters();
	test_snap_zone_geometry_offset();
	test_snap_zone_geometry_odd_dimensions();
	test_snap_zone_geometry_none();
	test_snap_zone_geometry_top_bottom();

	/* process_cursor_move tests */
	test_process_cursor_move_opaque();
	test_process_cursor_move_no_view();
	test_process_cursor_move_wireframe();

	/* process_cursor_resize tests */
	test_process_cursor_resize_right_bottom();
	test_process_cursor_resize_left_top();
	test_process_cursor_resize_min_size();
	test_process_cursor_resize_no_view();
	test_process_cursor_resize_wireframe();

	/* execute_mouse_action tests */

	/* execute_mousebind tests */

	/* auto-raise tests */
	test_cancel_auto_raise();
	test_auto_raise_timer_callback_match();
	test_auto_raise_timer_callback_mismatch();
	test_schedule_auto_raise_disabled();
	test_schedule_auto_raise_immediate();
	test_schedule_auto_raise_delayed();
	test_schedule_auto_raise_null_config();

	/* snap preview/wireframe tests */
	test_snap_preview_destroy();
	test_wireframe_hide();
	test_wireframe_show_state();
	test_wireframe_show_alloc_failure();
	test_wireframe_show_min_size();

	/* pixel buffer tests */
	test_pixel_buffer_write_denied();
	test_pixel_buffer_read_allowed();
	test_cursor_wlr_buffer_from_cairo_null();

	/* process_cursor_motion dispatch tests */
	test_process_cursor_motion_move_mode();
	test_process_cursor_motion_resize_mode();
	test_process_cursor_motion_locked();

	/* cursor init/overlay tests */
	test_wm_cursor_init();
	test_position_overlay_not_shown();
	test_position_overlay_destroy_null();

	/* snap_zone_check tests */
	test_snap_zone_check_disabled();
	test_snap_zone_check_null_config();
	test_snap_zone_check_no_output();

	/* event handler tests */
	test_handle_cursor_motion();
	test_handle_cursor_motion_absolute();
	test_handle_cursor_button_press();
	test_handle_cursor_button_tap();
	test_handle_cursor_button_release();
	test_handle_cursor_button_locked();
	test_handle_cursor_button_double_click();
	test_handle_cursor_axis();
	test_handle_cursor_axis_locked();
	test_handle_cursor_axis_horizontal_off();
	test_handle_cursor_frame();
	test_handle_touch_events();
	test_handle_touch_cancel();
	test_handle_swipe_locked();
	test_handle_gesture_events();

	/* button release with interactive modes */
	test_handle_button_release_ends_move();
	test_cursor_image();
	test_view_at_grip_margin();
	test_handle_button_release_wireframe_resize();
	test_handle_button_release_wireframe_move();
	test_handle_button_release_snap_zone();
	test_handle_button_release_snap_saves_geometry();

	/* get_cursor_context tests */
	test_get_cursor_context_desktop();
	test_get_cursor_context_slit();
	test_get_cursor_context_slit_hidden();
	test_get_cursor_context_popup_surface();
	test_pointer_on_toolbar_not_under_fullscreen();
	test_get_cursor_context_slit_outside();

	/* passthrough motion tests */
	test_process_cursor_motion_sloppy_focus();
	test_process_cursor_motion_drag_icon();

	/* additional execute_mouse_action tests */

	/* additional resize edge combinations */
	test_process_cursor_resize_left_only();
	test_process_cursor_resize_top_only();

	/* overlay/wireframe lifecycle tests */
	test_position_overlay_destroy_with_overlay();
	test_snap_preview_destroy_with_preview();
	test_wireframe_show_reuse();
	test_pixel_buffer_destroy();
	test_workspace_warping();

	printf("All cursor_snap tests passed.\n");
	return 0;
}
