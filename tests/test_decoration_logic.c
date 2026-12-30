/*
 * test_decoration_logic.c - Unit tests for decoration hit-testing and layout
 *
 * Includes decoration.c directly with stub implementations to avoid
 * needing wlroots/wayland/Pango/Cairo libraries at link time.
 */

#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* --- Block real headers via their include guards --- */
#define CAIRO_H
#define DRM_FOURCC_H
#define WAYLAND_SERVER_CORE_H
#define WAYLAND_SERVER_H
#define WAYLAND_UTIL_H
#define WLR_UTIL_LOG_H
#define WLR_TYPES_WLR_SCENE_H
#define WLR_TYPES_WLR_BUFFER_H
#define WLR_INTERFACES_WLR_BUFFER_H
#define WLR_TYPES_WLR_XDG_SHELL_H
#define WLR_TYPES_WLR_XDG_DECORATION_V1
#define WLR_UTIL_BOX_H
#define WM_VIEW_H
#define WM_SERVER_H
#define WM_RENDER_H
#define WM_CONFIG_H
#define WM_STYLE_H
#define WM_TABGROUP_H

/* Constants from drm_fourcc.h */
#define DRM_FORMAT_ARGB8888 0x34325241

/* --- Stub wayland types --- */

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

#include <stddef.h>
#define wl_container_of(ptr, sample, member) \
	((void *)((char *)(ptr) - offsetof(__typeof__(*sample), member)))

#define wl_list_for_each(pos, head, member)				\
	for (pos = wl_container_of((head)->next, pos, member);		\
	     &(pos)->member != (head);					\
	     pos = wl_container_of((pos)->member.next, pos, member))

#define wl_list_for_each_safe(pos, tmp, head, member)			\
	for (pos = wl_container_of((head)->next, pos, member),		\
	     tmp = wl_container_of((pos)->member.next, tmp, member);	\
	     &(pos)->member != (head);					\
	     pos = tmp,							\
	     tmp = wl_container_of((pos)->member.next, tmp, member))

struct wl_listener {
	struct wl_list link;
	void (*notify)(struct wl_listener *, void *);
};

struct wl_signal {
	struct wl_list listener_list;
};

struct wl_display {
	int dummy;
};

/* wlr types */
struct wlr_buffer {
	int width, height;
	int ref_count;
};

struct wlr_buffer_impl {
	void (*destroy)(struct wlr_buffer *);
	bool (*begin_data_ptr_access)(struct wlr_buffer *, uint32_t,
		void **, uint32_t *, size_t *);
	void (*end_data_ptr_access)(struct wlr_buffer *);
};

#define WLR_BUFFER_DATA_PTR_ACCESS_WRITE 2

struct wlr_scene_node {
	int enabled;
	int x, y;
	struct wl_list link;
	struct wlr_scene_tree *parent;
	int type;
};

#define WLR_SCENE_NODE_TREE 0

struct wlr_scene_tree {
	struct wlr_scene_node node;
	struct wl_list children;
};

struct wlr_scene_rect {
	struct wlr_scene_node node;
	int width, height;
};

struct wlr_scene_buffer {
	struct wlr_scene_node node;
	struct wlr_buffer *buffer;
};

struct wlr_box {
	int x, y, width, height;
};

struct wlr_surface {
	int dummy;
	struct {
		struct wl_signal commit;
	} events;
};

struct wlr_xdg_surface {
	struct wlr_surface *surface;
	bool initialized;
	bool initial_commit;
};

struct wlr_xdg_toplevel {
	struct wlr_xdg_surface *base;
	int width, height;
};

struct wlr_xdg_toplevel_decoration_v1 {
	struct wlr_xdg_toplevel *toplevel;
	int requested_mode;
	struct {
		struct wl_signal destroy;
		struct wl_signal request_mode;
	} events;
};

#define WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE 1
#define WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE 2

struct wlr_xdg_decoration_manager_v1 {
	struct {
		struct wl_signal new_toplevel_decoration;
	} events;
};

/* wlr_log no-op */
enum wlr_log_importance { WLR_SILENT = 0, WLR_ERROR = 1, WLR_INFO = 2, WLR_DEBUG = 3 };
#define wlr_log(verb, fmt, ...) ((void)0)

/* --- Stub style types --- */

enum wm_texture_appearance { WM_TEX_FLAT, WM_TEX_RAISED, WM_TEX_SUNKEN };
enum wm_texture_fill { WM_TEX_SOLID, WM_TEX_GRADIENT, WM_TEX_PIXMAP, WM_TEX_PARENT_RELATIVE };
enum wm_gradient_type { WM_GRAD_HORIZONTAL };
enum wm_bevel_type { WM_BEVEL_NONE };

struct wm_texture {
	enum wm_texture_appearance appearance;
	enum wm_texture_fill fill;
	enum wm_gradient_type gradient;
	enum wm_bevel_type bevel;
	bool interlaced;
	uint32_t color;
	uint32_t color_to;
	char *pixmap_path;
};

struct wm_color {
	uint8_t r, g, b, a;
};

struct wm_font {
	char *family;
	int size;
	bool bold;
	bool italic;
	int shadow_x, shadow_y;
	struct wm_color shadow_color;
	bool halo;
	struct wm_color halo_color;
};

enum wm_justify {
	WM_JUSTIFY_LEFT,
	WM_JUSTIFY_CENTER,
	WM_JUSTIFY_RIGHT,
};

#define WM_CORNER_TOP_LEFT     (1 << 0)
#define WM_CORNER_TOP_RIGHT    (1 << 1)
#define WM_CORNER_BOTTOM_LEFT  (1 << 2)
#define WM_CORNER_BOTTOM_RIGHT (1 << 3)

enum wm_window_pixmap {
	WM_PIXMAP_CLOSE, WM_PIXMAP_MAXIMIZE, WM_PIXMAP_ICONIFY,
	WM_PIXMAP_SHADE, WM_PIXMAP_UNSHADE, WM_PIXMAP_STICK, WM_PIXMAP_STUCK,
	WM_PIXMAP_MENUICON, WM_PIXMAP_LHALF, WM_PIXMAP_RHALF,
	WM_WINDOW_PIXMAPS,
};
enum wm_pixmap_state {
	WM_PIXMAP_FOCUS, WM_PIXMAP_UNFOCUS, WM_PIXMAP_PRESSED,
	WM_PIXMAP_STATES,
};

/* The window part of style.h's wm_style */
struct wm_style {
	struct wm_texture window_title_focus;
	struct wm_texture window_title_unfocus;
	int window_title_height;
	struct wm_texture window_label_focus;
	struct wm_texture window_label_unfocus;
	struct wm_texture window_label_active;
	struct wm_color window_label_focus_text_color;
	struct wm_color window_label_unfocus_text_color;
	struct wm_color window_label_active_text_color;
	struct wm_font window_label_focus_font;
	struct wm_font window_label_unfocus_font;
	enum wm_justify window_justify;
	int window_label_focus_border_width;
	int window_label_unfocus_border_width;
	struct wm_color window_label_focus_border_color;
	struct wm_color window_label_unfocus_border_color;
	struct wm_font window_font;
	struct wm_texture window_button_focus;
	struct wm_texture window_button_unfocus;
	struct wm_texture window_button_pressed;
	struct wm_color window_button_focus_pic_color;
	struct wm_color window_button_unfocus_pic_color;
	struct wm_color window_button_pressed_pic_color;
	char *window_pixmaps[WM_WINDOW_PIXMAPS][WM_PIXMAP_STATES];
	struct wm_texture window_handle_focus;
	struct wm_texture window_handle_unfocus;
	int window_handle_width;
	struct wm_texture window_grip_focus;
	struct wm_texture window_grip_unfocus;
	struct wm_color window_frame_focus_color;
	struct wm_color window_frame_unfocus_color;
	struct wm_color window_border_color;
	struct wm_color window_border_unfocus_color;
	int window_border_width;
	int window_bevel_width;
	uint8_t window_round_corners;
	int window_focus_border_width;
	struct wm_color window_focus_border_color;
};

/* --- Button types --- */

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

/* --- Tab group --- */

/* enum wm_tab_bar_placement comes from decoration.h (not blocked) */

struct wm_tab_group {
	struct wl_list views;
	struct wm_view *active_view;
	int count;
	struct wm_server *server;
};

/* --- Config --- */

enum wm_tab_placement {
	WM_TAB_TOP_LEFT, WM_TAB_TOP, WM_TAB_TOP_RIGHT,
	WM_TAB_BOTTOM_LEFT, WM_TAB_BOTTOM, WM_TAB_BOTTOM_RIGHT,
	WM_TAB_LEFT_TOP, WM_TAB_LEFT, WM_TAB_LEFT_BOTTOM,
	WM_TAB_RIGHT_TOP, WM_TAB_RIGHT, WM_TAB_RIGHT_BOTTOM,
};

struct wm_config {
	char *titlebar_left;
	char *titlebar_right;
	bool tabs_intitlebar;
	bool tabs_use_pixmap;
	int tab_padding;
	int grip_margin;
	int tab_width;
	int tab_placement;
};

/* --- View --- */

struct wm_decoration;

struct wm_view {
	struct wl_list link;
	struct wm_server *server;
	struct _cairo_surface *icon;
	struct wlr_xdg_toplevel *xdg_toplevel;
	struct wlr_scene_tree *scene_tree;
	char *title;
	char *app_id;
	struct wm_tab_group *tab_group;
	struct wl_list tab_link;
	struct wm_decoration *decoration;
	bool sticky, fullscreen, maximized;
	bool no_decoration;
	int deco_hint;
	bool motif_buttons_set;
	uint32_t motif_decor;
};

/* A window's size hints, as the test sets them */
struct wm_size_hints {
	int min_w, min_h, max_w, max_h;
	int base_w, base_h;
	int inc_w, inc_h;
	int min_aspect_x, min_aspect_y, max_aspect_x, max_aspect_y;
};
static struct wm_size_hints g_test_hints;
static void
wm_view_size_hints(struct wm_view *view, struct wm_size_hints *hints)
{
	(void)view;
	*hints = g_test_hints;
}

/* --- Server --- */

struct wm_server {
	struct wl_display *wl_display;
	struct wm_config *config;
	struct wm_style *style;
	struct wlr_xdg_decoration_manager_v1 *xdg_decoration_mgr;
	struct wlr_server_decoration_manager *kde_decoration_mgr;
	struct wl_listener new_xdg_decoration;
};

/* --- Stub wlroots functions --- */

static bool wlr_scene_node_coords(struct wlr_scene_node *node, int *lx, int *ly)
{
	*lx = *ly = 0;
	return node->enabled;
}

static void wlr_buffer_init(struct wlr_buffer *buf,
	const struct wlr_buffer_impl *impl, int w, int h)
{
	(void)impl;
	buf->width = w;
	buf->height = h;
	buf->ref_count = 1;
}

static void wlr_buffer_drop(struct wlr_buffer *buf)
{
	if (buf) buf->ref_count--;
}

static struct wlr_scene_tree *
wlr_scene_tree_create(struct wlr_scene_tree *parent)
{
	(void)parent;
	struct wlr_scene_tree *tree = calloc(1, sizeof(*tree));
	if (tree) {
		wl_list_init(&tree->children);
		wl_list_init(&tree->node.link);
	}
	return tree;
}

static struct wlr_scene_rect *
wlr_scene_rect_create(struct wlr_scene_tree *parent, int w, int h,
	const float color[4])
{
	(void)parent; (void)color;
	struct wlr_scene_rect *rect = calloc(1, sizeof(*rect));
	if (rect) {
		rect->width = w;
		rect->height = h;
		wl_list_init(&rect->node.link);
	}
	return rect;
}

static struct wlr_scene_buffer *
wlr_scene_buffer_create(struct wlr_scene_tree *parent, struct wlr_buffer *buf)
{
	(void)parent; (void)buf;
	struct wlr_scene_buffer *sb = calloc(1, sizeof(*sb));
	if (sb) {
		wl_list_init(&sb->node.link);
	}
	return sb;
}

static void wlr_scene_buffer_set_buffer(struct wlr_scene_buffer *sb,
	struct wlr_buffer *buf)
{
	if (sb) sb->buffer = buf;
}

static void wlr_scene_rect_set_size(struct wlr_scene_rect *rect, int w, int h)
{
	if (rect) { rect->width = w; rect->height = h; }
}

static void wlr_scene_rect_set_color(struct wlr_scene_rect *rect,
	const float color[4])
{
	(void)rect; (void)color;
}

static void wlr_scene_node_set_enabled(struct wlr_scene_node *node, bool en)
{
	if (node) node->enabled = en ? 1 : 0;
}

static void wlr_scene_node_set_position(struct wlr_scene_node *node,
	int x, int y)
{
	if (node) { node->x = x; node->y = y; }
}

static void wlr_scene_node_raise_to_top(struct wlr_scene_node *node)
{
	(void)node;
}

static void wlr_scene_node_lower_to_bottom(struct wlr_scene_node *node)
{
	(void)node;
}

static void wlr_scene_node_destroy(struct wlr_scene_node *node)
{
	(void)node;
}

static struct wlr_scene_tree *
wlr_scene_tree_from_node(struct wlr_scene_node *node)
{
	return (struct wlr_scene_tree *)node;
}

static void test_xdg_geometry(struct wlr_xdg_surface *surface,
	struct wlr_box *box)
{
	(void)surface;
	box->x = 0;
	box->y = 0;
	box->width = 800;
	box->height = 600;
}

static uint32_t wlr_xdg_toplevel_set_size(struct wlr_xdg_toplevel *tl,
	int w, int h)
{
	(void)tl; (void)w; (void)h;
	return 0;
}

static void wl_signal_add(struct wl_signal *signal, struct wl_listener *listener)
{
	(void)signal; (void)listener;
}

static int g_deco_set_mode_count;
static int g_deco_last_mode;
static void wlr_xdg_toplevel_decoration_v1_set_mode(
	struct wlr_xdg_toplevel_decoration_v1 *deco, int mode)
{
	(void)deco;
	g_deco_last_mode = mode;
	g_deco_set_mode_count++;
}

/* The window the decoration is of, and what it was told about it */
static struct wm_view *g_deco_view;
static struct wm_view *g_deco_told_view;
static int g_deco_told_count;
static bool g_deco_told_client_side;
static struct wm_view *wm_view_from_surface(struct wm_server *server,
	struct wlr_surface *surface)
{
	(void)server; (void)surface;
	return g_deco_view;
}
static void wm_view_set_client_decorated(struct wm_view *view,
	bool client_side)
{
	g_deco_told_view = view;
	g_deco_told_client_side = client_side;
	g_deco_told_count++;
}

static struct wlr_xdg_decoration_manager_v1 *
wlr_xdg_decoration_manager_v1_create(struct wl_display *display)
{
	(void)display;
	return NULL;
}

/* --- Stub Cairo functions --- */

typedef struct _cairo_surface { int dummy; } cairo_surface_t;
typedef struct { int dummy; } cairo_t;
typedef enum { CAIRO_FORMAT_ARGB32 = 0 } cairo_format_t;
typedef enum { CAIRO_STATUS_SUCCESS = 0 } cairo_status_t;

static cairo_surface_t g_stub_surface;

static cairo_surface_t *
cairo_image_surface_create(cairo_format_t fmt, int w, int h)
{
	(void)fmt; (void)w; (void)h;
	return &g_stub_surface;
}

static cairo_status_t cairo_surface_status(cairo_surface_t *s)
{
	(void)s; return CAIRO_STATUS_SUCCESS;
}

static void cairo_surface_flush(cairo_surface_t *s) { (void)s; }
static void cairo_surface_destroy(cairo_surface_t *s) { (void)s; }

static int cairo_image_surface_get_width(cairo_surface_t *s)
{
	(void)s; return 100;
}

static int cairo_image_surface_get_height(cairo_surface_t *s)
{
	(void)s; return 100;
}

static int cairo_image_surface_get_stride(cairo_surface_t *s)
{
	(void)s; return 400;
}

static unsigned char *cairo_image_surface_get_data(cairo_surface_t *s)
{
	(void)s;
	static unsigned char dummy_data[400 * 100];
	return dummy_data;
}

static cairo_t g_stub_cairo;

static cairo_t *cairo_create(cairo_surface_t *s) { (void)s; return &g_stub_cairo; }
static void cairo_destroy(cairo_t *cr) { (void)cr; }
static void cairo_set_source_rgba(cairo_t *cr, double r, double g, double b, double a)
{
	(void)cr; (void)r; (void)g; (void)b; (void)a;
}
static void cairo_paint(cairo_t *cr) { (void)cr; }
static void cairo_set_source_surface(cairo_t *cr, cairo_surface_t *s, double x, double y)
{
	(void)cr; (void)s; (void)x; (void)y;
}
static void cairo_rectangle(cairo_t *cr, double x, double y, double w, double h)
{
	(void)cr; (void)x; (void)y; (void)w; (void)h;
}
static void cairo_fill(cairo_t *cr) { (void)cr; }
static void cairo_set_fill_rule(cairo_t *cr, int rule) { (void)cr; (void)rule; }
static void cairo_new_sub_path(cairo_t *cr) { (void)cr; }
static void cairo_save(cairo_t *cr) { (void)cr; }
static void cairo_restore(cairo_t *cr) { (void)cr; }
static void cairo_translate(cairo_t *cr, double x, double y) { (void)cr; (void)x; (void)y; }
static void cairo_rotate(cairo_t *cr, double angle) { (void)cr; (void)angle; }
static void cairo_scale(cairo_t *cr, double x, double y) { (void)cr; (void)x; (void)y; }
static void *cairo_get_source(cairo_t *cr) { (void)cr; return NULL; }
static void cairo_pattern_set_filter(void *p, int f) { (void)p; (void)f; }
#define CAIRO_FILTER_GOOD 1

#define CAIRO_FILL_RULE_EVEN_ODD 1

/* --- Stub render functions --- */

static cairo_surface_t *
wm_render_texture(const struct wm_texture *tex, int w, int h, float scale)
{
	(void)tex; (void)w; (void)h; (void)scale;
	return NULL;
}

static int g_text_max_w;	/* the room of the last text drawn */
static cairo_surface_t *
wm_render_text(const char *text, const struct wm_font *font,
	const struct wm_color *color, int max_w, int *out_w, int *out_h,
	enum wm_justify justify, float scale)
{
	(void)text; (void)font; (void)color;
	g_text_max_w = max_w;
	(void)justify; (void)scale;
	if (out_w) *out_w = 50;
	if (out_h) *out_h = 12;
	return &g_stub_surface;
}

/* Six pixels a character */
static int
wm_measure_text_width(const char *text, const struct wm_font *font,
	float scale)
{
	(void)font; (void)scale;
	return text ? 6 * (int)strlen(text) : 0;
}

static void wm_cut_corners(cairo_surface_t *s, int x, int y, int w, int h,
	uint8_t c) { (void)s; (void)x; (void)y; (void)w; (void)h; (void)c; }

static cairo_surface_t *
wm_render_button_glyph(enum wm_button_type type, bool toggled,
	const struct wm_color *color, int w, int h)
{
	(void)type; (void)toggled; (void)color; (void)w; (void)h;
	return NULL;
}

/* A 12 pixel font: titlebars are 12 + 2 bevels + 2 high */
static int
wm_font_height(const struct wm_font *font, float scale)
{
	(void)font; (void)scale;
	return 12;
}

static cairo_surface_t *
wm_load_pixmap(const char *path, int width, int height)
{
	(void)path; (void)width; (void)height;
	return NULL;
}

static void
wm_render_rounded_rect_path(cairo_t *cr, double x, double y,
	double w, double h, double r, uint8_t corners)
{
	(void)cr; (void)x; (void)y; (void)w; (void)h; (void)r; (void)corners;
}

/* --- Perf stubs (decoration.c includes perf.h) --- */
#include "perf.h"
#ifdef WM_PERF_ENABLE
void wm_perf_probe_init(struct wm_perf_probe *probe, const char *label) {
	(void)probe; (void)label;
}
void wm_perf_probe_record(struct wm_perf_probe *probe, uint64_t ns) {
	(void)probe; (void)ns;
}
void wm_perf_probe_report(struct wm_perf_probe *probe) {
	(void)probe;
}
void wm_perf_probe_reset(struct wm_perf_probe *probe) {
	(void)probe;
}
#endif

/* --- view.c stub --- */
void wm_view_place_content(struct wm_view *view) { (void)view; }

/* --- Include decoration.c --- */

/* We need decoration.h declarations before including .c */
/* view.c backend accessors (xdg-only stand-ins) */
#define VIEW_STUB_CONTENT_GEOMETRY
#define VIEW_STUB_GEOMETRY_FN test_xdg_geometry
#include "view_backend_stubs.c"

#include "pixel_buffer.c"
#include "decoration.c"

/* ===================== Test helpers ===================== */

static struct wm_server test_server;
static struct wm_style test_style;
static struct wm_config test_config;
static struct wlr_scene_tree test_scene_tree;
static struct wlr_xdg_toplevel test_toplevel;
static struct wlr_xdg_surface test_xdg_surface;
static struct wlr_surface test_surface;

static void
setup(void)
{
	memset(&test_server, 0, sizeof(test_server));
	memset(&test_style, 0, sizeof(test_style));
	memset(&test_config, 0, sizeof(test_config));
	memset(&test_scene_tree, 0, sizeof(test_scene_tree));

	wl_list_init(&test_scene_tree.children);
	wl_list_init(&test_scene_tree.node.link);

	test_server.config = &test_config;
	test_server.style = &test_style;

	test_xdg_surface.surface = &test_surface;
	test_toplevel.base = &test_xdg_surface;
	test_toplevel.width = 800;
	test_toplevel.height = 600;

	/* Default style dimensions */
	test_style.window_title_height = 20;
	test_style.window_handle_width = 6;
	test_style.window_border_width = 1;
	test_style.window_label_focus_font.size = 12;
	/* Fluxbox's defaults */
	test_config.tabs_intitlebar = true;
	test_config.tab_width = 64;
}

static struct wm_view test_view;

static void
setup_view(void)
{
	memset(&test_view, 0, sizeof(test_view));
	test_view.server = &test_server;
	test_view.xdg_toplevel = &test_toplevel;
	test_view.scene_tree = &test_scene_tree;
	test_view.title = "Test Window";
	test_view.tab_group = NULL;
	wl_list_init(&test_view.tab_link);
}

/*
 * Create a decoration with specified dimensions without needing wlroots
 * scene graph. Used for testing hit-test functions that only check
 * geometry fields.
 */
static struct wm_decoration *
make_test_decoration(enum wm_decor_preset preset, int cw, int ch)
{
	struct wm_decoration *deco = calloc(1, sizeof(*deco));
	assert(deco != NULL);

	setup_view();
	deco->view = &test_view;
	deco->server = &test_server;
	deco->focused = true;
	deco->preset = preset;
	deco->titlebar_height = 20;
	deco->handle_height = 6;
	deco->border_width = 1;
	deco->grip_width = 20;
	deco->content_width = cw;
	deco->content_height = ch;
	deco->tab_bar_size = 0;
	deco->content_area = (struct wlr_box){
		.x = 1, .y = 21, .width = cw, .height = ch};
	deco->buttons_left = NULL;
	deco->buttons_left_count = 0;
	deco->buttons_right = NULL;
	deco->buttons_right_count = 0;

	return deco;
}

static void
free_test_decoration(struct wm_decoration *deco)
{
	free(deco->buttons_left);
	free(deco->buttons_right);
	free(deco);
}

/* ===================== Tests ===================== */

/* --- parse_button_type --- */

static void
test_parse_button_type_close(void)
{
	enum wm_button_type type;
	bool ok = parse_button_type("Close", &type);
	assert(ok == true);
	assert(type == WM_BUTTON_CLOSE);
	printf("  PASS: parse_button_type_close\n");
}

static void
test_parse_button_type_maximize(void)
{
	enum wm_button_type type;
	bool ok = parse_button_type("Maximize", &type);
	assert(ok == true);
	assert(type == WM_BUTTON_MAXIMIZE);
	printf("  PASS: parse_button_type_maximize\n");
}

static void
test_parse_button_type_minimize(void)
{
	enum wm_button_type type;
	bool ok = parse_button_type("Minimize", &type);
	assert(ok == true);
	assert(type == WM_BUTTON_ICONIFY);

	ok = parse_button_type("Iconify", &type);
	assert(ok == true);
	assert(type == WM_BUTTON_ICONIFY);
	printf("  PASS: parse_button_type_minimize\n");
}

static void
test_parse_button_type_shade(void)
{
	enum wm_button_type type;
	bool ok = parse_button_type("Shade", &type);
	assert(ok == true);
	assert(type == WM_BUTTON_SHADE);
	printf("  PASS: parse_button_type_shade\n");
}

static void
test_parse_button_type_stick(void)
{
	enum wm_button_type type;
	bool ok = parse_button_type("Stick", &type);
	assert(ok == true);
	assert(type == WM_BUTTON_STICK);
	printf("  PASS: parse_button_type_stick\n");
}

static void
test_parse_button_type_case_insensitive(void)
{
	enum wm_button_type type;
	bool ok = parse_button_type("cLoSe", &type);
	assert(ok == true);
	assert(type == WM_BUTTON_CLOSE);
	printf("  PASS: parse_button_type_case_insensitive\n");
}

static void
test_parse_button_type_unknown(void)
{
	enum wm_button_type type;
	bool ok = parse_button_type("Foobar", &type);
	assert(ok == false);
	printf("  PASS: parse_button_type_unknown\n");
}

/* --- parse_button_layout --- */

static void
test_parse_button_layout_single(void)
{
	int count = 0;
	struct wm_decor_button *buttons = parse_button_layout("Close", &count);
	assert(buttons != NULL);
	assert(count == 1);
	assert(buttons[0].type == WM_BUTTON_CLOSE);
	free(buttons);
	printf("  PASS: parse_button_layout_single\n");
}

static void
test_parse_button_layout_multiple(void)
{
	int count = 0;
	struct wm_decor_button *buttons = parse_button_layout(
		"Shade Minimize Maximize Close", &count);
	assert(buttons != NULL);
	assert(count == 4);
	assert(buttons[0].type == WM_BUTTON_SHADE);
	assert(buttons[1].type == WM_BUTTON_ICONIFY);
	assert(buttons[2].type == WM_BUTTON_MAXIMIZE);
	assert(buttons[3].type == WM_BUTTON_CLOSE);
	free(buttons);
	printf("  PASS: parse_button_layout_multiple\n");
}

static void
test_parse_button_layout_empty(void)
{
	int count = 0;
	struct wm_decor_button *buttons = parse_button_layout("", &count);
	assert(buttons == NULL);
	assert(count == 0);
	printf("  PASS: parse_button_layout_empty\n");
}

static void
test_parse_button_layout_null(void)
{
	int count = 0;
	struct wm_decor_button *buttons = parse_button_layout(NULL, &count);
	assert(buttons == NULL);
	assert(count == 0);
	printf("  PASS: parse_button_layout_null\n");
}

static void
test_parse_button_layout_invalid_tokens(void)
{
	int count = 0;
	struct wm_decor_button *buttons = parse_button_layout(
		"Foo Bar Baz", &count);
	assert(buttons == NULL);
	assert(count == 0);
	printf("  PASS: parse_button_layout_invalid_tokens\n");
}

static void
test_parse_button_layout_mixed_valid_invalid(void)
{
	int count = 0;
	struct wm_decor_button *buttons = parse_button_layout(
		"Close Blah Shade", &count);
	assert(buttons != NULL);
	assert(count == 2);
	assert(buttons[0].type == WM_BUTTON_CLOSE);
	assert(buttons[1].type == WM_BUTTON_SHADE);
	free(buttons);
	printf("  PASS: parse_button_layout_mixed_valid_invalid\n");
}

/* --- configure_buttons --- */

static void
test_configure_buttons(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	wm_decoration_configure_buttons(deco, "Stick", "Shade Minimize Maximize Close");

	assert(deco->buttons_left_count == 1);
	assert(deco->buttons_left[0].type == WM_BUTTON_STICK);
	assert(deco->buttons_right_count == 4);
	assert(deco->buttons_right[3].type == WM_BUTTON_CLOSE);

	free_test_decoration(deco);
	printf("  PASS: configure_buttons\n");
}

/*
 * Buttons a window can't use are left off, as Fluxbox does: a window of one
 * size has no maximize; one whose Motif decorations name the buttons it
 * wants has those.
 */
static void
test_configure_buttons_fixed_size_and_motif(void)
{
	setup();
	struct wm_decoration *deco =
		make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* One size: no maximize */
	deco->fixed_size = true;
	wm_decoration_configure_buttons(deco, "Stick",
		"Shade Minimize Maximize Close");
	assert(deco->buttons_left_count == 1);
	assert(deco->buttons_right_count == 3);
	assert(deco->buttons_right[0].type == WM_BUTTON_SHADE);
	assert(deco->buttons_right[1].type == WM_BUTTON_ICONIFY);
	assert(deco->buttons_right[2].type == WM_BUTTON_CLOSE);

	/* Resizable again: it is back */
	deco->fixed_size = false;
	wm_decoration_configure_buttons(deco, "Stick",
		"Shade Minimize Maximize Close");
	assert(deco->buttons_right_count == 4);

	/* Motif's title only: no minimize, no maximize */
	test_view.motif_buttons_set = true;
	test_view.motif_decor = 8;
	wm_decoration_configure_buttons(deco, "Stick",
		"Shade Minimize Maximize Close");
	assert(deco->buttons_right_count == 2);
	assert(deco->buttons_right[0].type == WM_BUTTON_SHADE);
	assert(deco->buttons_right[1].type == WM_BUTTON_CLOSE);

	/* ...and a title with minimize (32) and maximize (64) */
	test_view.motif_decor = 8 | 32;
	wm_decoration_configure_buttons(deco, "Stick",
		"Shade Minimize Maximize Close");
	assert(deco->buttons_right_count == 3);
	assert(deco->buttons_right[1].type == WM_BUTTON_ICONIFY);
	test_view.motif_decor = 8 | 32 | 64;
	wm_decoration_configure_buttons(deco, "Stick",
		"Shade Minimize Maximize Close");
	assert(deco->buttons_right_count == 4);

	/* Both gone, and a fixed size too: still the others */
	test_view.motif_decor = 8;
	deco->fixed_size = true;
	wm_decoration_configure_buttons(deco, "Minimize Maximize", "Close");
	assert(deco->buttons_left == NULL && deco->buttons_left_count == 0);
	assert(deco->buttons_right_count == 1);

	test_view.motif_buttons_set = false;
	free_test_decoration(deco);
	printf("  PASS: configure_buttons_fixed_size_and_motif\n");
}

/* A window of one size: its minimum and maximum the same (and set) */
static void
test_view_is_fixed_size(void)
{
	setup();
	memset(&g_test_hints, 0, sizeof(g_test_hints));
	assert(!view_is_fixed_size(&test_view));		/* none set */

	g_test_hints = (struct wm_size_hints){ .min_w = 400, .min_h = 300,
		.max_w = 400, .max_h = 300 };
	assert(view_is_fixed_size(&test_view));

	g_test_hints.max_w = 800;				/* free to widen */
	assert(!view_is_fixed_size(&test_view));
	g_test_hints.max_w = 400;
	g_test_hints.max_h = 0;					/* no maximum */
	assert(!view_is_fixed_size(&test_view));

	memset(&g_test_hints, 0, sizeof(g_test_hints));
	printf("  PASS: view_is_fixed_size\n");
}

static void
test_configure_buttons_null(void)
{
	setup();
	/* Should not crash */
	wm_decoration_configure_buttons(NULL, "Close", "Close");
	printf("  PASS: configure_buttons_null\n");
}

/* --- button_at --- */

static void
test_button_at_hit(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Set up a left button with known box */
	free(deco->buttons_left);
	deco->buttons_left = calloc(1, sizeof(struct wm_decor_button));
	deco->buttons_left_count = 1;
	deco->buttons_left[0].type = WM_BUTTON_STICK;
	deco->buttons_left[0].box = (struct wlr_box){5, 5, 12, 12};

	struct wm_decor_button *btn = wm_decoration_button_at(deco, 10, 10);
	assert(btn != NULL);
	assert(btn->type == WM_BUTTON_STICK);

	free_test_decoration(deco);
	printf("  PASS: button_at_hit\n");
}

static void
test_button_at_miss(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	free(deco->buttons_left);
	deco->buttons_left = calloc(1, sizeof(struct wm_decor_button));
	deco->buttons_left_count = 1;
	deco->buttons_left[0].type = WM_BUTTON_STICK;
	deco->buttons_left[0].box = (struct wlr_box){5, 5, 12, 12};

	/* Click outside button area */
	struct wm_decor_button *btn = wm_decoration_button_at(deco, 50, 50);
	assert(btn == NULL);

	free_test_decoration(deco);
	printf("  PASS: button_at_miss\n");
}

static void
test_button_at_right_button(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	free(deco->buttons_right);
	deco->buttons_right = calloc(1, sizeof(struct wm_decor_button));
	deco->buttons_right_count = 1;
	deco->buttons_right[0].type = WM_BUTTON_CLOSE;
	deco->buttons_right[0].box = (struct wlr_box){780, 5, 12, 12};

	struct wm_decor_button *btn = wm_decoration_button_at(deco, 785, 10);
	assert(btn != NULL);
	assert(btn->type == WM_BUTTON_CLOSE);

	free_test_decoration(deco);
	printf("  PASS: button_at_right_button\n");
}

static void
test_button_at_null(void)
{
	struct wm_decor_button *btn = wm_decoration_button_at(NULL, 0, 0);
	assert(btn == NULL);
	printf("  PASS: button_at_null\n");
}

/* --- region_at --- */

static void
test_region_at_titlebar(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Titlebar is at y=[border_width, border_width+titlebar_height) = [1, 21);
	 * its middle is the label, which holds the tabs (OnTab) */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 10);
	assert(region == WM_DECOR_REGION_LABEL);

	free_test_decoration(deco);
	printf("  PASS: region_at_titlebar\n");
}

/* session.tabPadding: half at each side of a tab's text */
static void
test_tab_padding(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 200, 100);
	test_view.title = "0123456789012345678901234567";	/* 168 pixels */
	struct wm_view *views[1] = { &test_view }, *v = NULL;
	cairo_t *cr = NULL;
	draw_tab_row(cr, deco, &test_style, views, 1, 190, 0, 0, 16, false);
	assert(g_text_max_w == 186);
	test_config.tab_padding = 21;
	draw_tab_row(cr, deco, &test_style, views, 1, 190, 0, 0, 16, false);
	assert(g_text_max_w == 166);

	/* The tooltip of a title that no longer fits */
	struct wm_tab_group group = { .active_view = &test_view, .count = 1 };
	wl_list_init(&group.views);
	wl_list_insert(&group.views, &test_view.tab_link);
	test_view.tab_group = &group;
	test_config.tab_padding = 0;
	assert(wm_decoration_tooltip_at(deco, 100, 10, &v) == NULL);
	test_config.tab_padding = 60;
	assert(wm_decoration_tooltip_at(deco, 100, 10, &v) == test_view.title);
	test_config.tab_padding = 0;
	test_view.tab_group = NULL;
	free_test_decoration(deco);
	printf("  PASS: tab_padding\n");
}

/* session.screen0.gripMargin */
static void
test_region_at_grip_margin(void)
{
	setup();
	/* The frame is 802 by 630, its handle's row the last 8 */
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Without it, as Fluxbox: the border isn't the grip's */
	assert(wm_decoration_region_at(deco, 790, 625) == WM_DECOR_REGION_GRIP_RIGHT);
	assert(wm_decoration_region_at(deco, 790, 629) == WM_DECOR_REGION_BORDER_BOTTOM);
	assert(wm_decoration_region_at(deco, 805, 632) == WM_DECOR_REGION_NONE);
	assert(!wm_decoration_in_grip_margin(deco, 805, 632));

	test_config.grip_margin = 8;
	struct wlr_scene_tree tree = {0};
	tree.node.enabled = true;
	deco->tree = &tree;
	/* Outside, below and beside, and the border */
	assert(wm_decoration_region_at(deco, 805, 632) == WM_DECOR_REGION_GRIP_RIGHT);
	assert(wm_decoration_region_at(deco, 809, 637) == WM_DECOR_REGION_GRIP_RIGHT);
	assert(wm_decoration_region_at(deco, 805, 615) == WM_DECOR_REGION_GRIP_RIGHT);
	assert(wm_decoration_region_at(deco, 790, 629) == WM_DECOR_REGION_GRIP_RIGHT);
	assert(wm_decoration_region_at(deco, 801, 615) == WM_DECOR_REGION_GRIP_RIGHT);
	assert(wm_decoration_region_at(deco, -5, 632) == WM_DECOR_REGION_GRIP_LEFT);
	assert(wm_decoration_region_at(deco, 0, 615) == WM_DECOR_REGION_GRIP_LEFT);
	assert(wm_decoration_in_grip_margin(deco, 805, 632));
	/* Not in the frame, whose nodes are found by themselves */
	assert(!wm_decoration_in_grip_margin(deco, 790, 629));
	/* No further, nor the client, nor the rest of the sides */
	assert(wm_decoration_region_at(deco, 810, 632) == WM_DECOR_REGION_NONE);
	assert(wm_decoration_region_at(deco, 805, 638) == WM_DECOR_REGION_NONE);
	assert(wm_decoration_region_at(deco, 795, 615) == WM_DECOR_REGION_CLIENT);
	assert(wm_decoration_region_at(deco, 805, 600) == WM_DECOR_REGION_NONE);
	assert(wm_decoration_region_at(deco, 400, 632) == WM_DECOR_REGION_NONE);
	assert(wm_decoration_region_at(deco, 400, 629) == WM_DECOR_REGION_BORDER_BOTTOM);
	assert(wm_decoration_region_at(deco, 801, 300) == WM_DECOR_REGION_BORDER_RIGHT);

	/* A style without a handle */
	deco->handle_height = 0;
	assert(wm_decoration_region_at(deco, 805, 625) == WM_DECOR_REGION_GRIP_RIGHT);
	assert(wm_decoration_region_at(deco, 790, 622) == WM_DECOR_REGION_GRIP_RIGHT);
	deco->handle_height = 6;

	/* Not a window that can't be, or isn't there */
	test_view.maximized = true;
	assert(!wm_decoration_in_grip_margin(deco, 805, 632));
	test_view.maximized = false;
	deco->fixed_size = true;
	assert(!wm_decoration_in_grip_margin(deco, 805, 632));
	deco->fixed_size = false;
	deco->shaded = true;
	assert(!wm_decoration_in_grip_margin(deco, 805, 632));
	deco->shaded = false;
	tree.node.enabled = false;
	assert(!wm_decoration_in_grip_margin(deco, 805, 632));

	deco->tree = NULL;
	free_test_decoration(deco);
	printf("  PASS: region_at_grip_margin\n");
}

/* A tooltip for the label's title only when it doesn't fit (six pixels a
 * character in these stubs) */
static void
test_tooltip_at_label(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);
	struct wm_view *v = NULL;
	test_view.title = "Short";
	assert(wm_decoration_tooltip_at(deco, 400, 10, &v) == NULL);
	assert(v == &test_view);
	static char long_title[400];
	memset(long_title, 'x', sizeof(long_title) - 1);
	test_view.title = long_title;
	v = NULL;
	assert(wm_decoration_tooltip_at(deco, 400, 10, &v) == long_title);
	/* Not off the label */
	assert(wm_decoration_tooltip_at(deco, 400, 300, &v) == NULL);
	test_view.title = NULL;
	free_test_decoration(deco);
	printf("  PASS: tooltip_at_label\n");
}

static void
test_region_at_border_top(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Top border at y=[0, border_width) = [0, 1) */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 0);
	assert(region == WM_DECOR_REGION_BORDER_TOP);

	free_test_decoration(deco);
	printf("  PASS: region_at_border_top\n");
}

static void
test_region_at_border_bottom(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Outer height = bw + th + bw + ch + bw + hh + bw = 630 (the
	 * titlebar's and handle's border lines, as Fluxbox) */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 629);
	assert(region == WM_DECOR_REGION_BORDER_BOTTOM);

	free_test_decoration(deco);
	printf("  PASS: region_at_border_bottom\n");
}

static void
test_region_at_border_left(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Left border at x=[0, 1) for y not in top/bottom border */
	enum wm_decor_region region = wm_decoration_region_at(deco, 0, 100);
	assert(region == WM_DECOR_REGION_BORDER_LEFT);

	free_test_decoration(deco);
	printf("  PASS: region_at_border_left\n");
}

static void
test_region_at_border_right(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Outer width = cw + 2*bw = 800 + 2 = 802 */
	/* Right border at x=[801, 802) */
	enum wm_decor_region region = wm_decoration_region_at(deco, 801, 100);
	assert(region == WM_DECOR_REGION_BORDER_RIGHT);

	free_test_decoration(deco);
	printf("  PASS: region_at_border_right\n");
}

static void
test_region_at_handle(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Handle row: y 623..628, its border line at 622 */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 625);
	assert(region == WM_DECOR_REGION_HANDLE);

	free_test_decoration(deco);
	printf("  PASS: region_at_handle\n");
}

static void
test_region_at_grip_left(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Grip left at handle y, x < bw + gw + its border line */
	enum wm_decor_region region = wm_decoration_region_at(deco, 5, 625);
	assert(region == WM_DECOR_REGION_GRIP_LEFT);

	free_test_decoration(deco);
	printf("  PASS: region_at_grip_left\n");
}

static void
test_region_at_grip_right(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Grip right at handle y, x >= bw + cw - gw - its border line */
	enum wm_decor_region region = wm_decoration_region_at(deco, 790, 625);
	assert(region == WM_DECOR_REGION_GRIP_RIGHT);

	free_test_decoration(deco);
	printf("  PASS: region_at_grip_right\n");
}

static void
test_region_at_client(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Client area: after titlebar, within borders, before handle */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 300);
	assert(region == WM_DECOR_REGION_CLIENT);

	free_test_decoration(deco);
	printf("  PASS: region_at_client\n");
}

static void
test_region_at_outside(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	enum wm_decor_region region = wm_decoration_region_at(deco, -10, -10);
	assert(region == WM_DECOR_REGION_NONE);

	region = wm_decoration_region_at(deco, 1000, 1000);
	assert(region == WM_DECOR_REGION_NONE);

	free_test_decoration(deco);
	printf("  PASS: region_at_outside\n");
}

static void
test_region_at_null(void)
{
	enum wm_decor_region region = wm_decoration_region_at(NULL, 0, 0);
	assert(region == WM_DECOR_REGION_NONE);
	printf("  PASS: region_at_null\n");
}

/* --- Preset-dependent regions --- */

static void
test_region_at_no_handle_tiny(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_TINY, 800, 600);

	/* TINY has titlebar but no handle. Where the handle would be
	 * should be client area or border */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 623);
	/* No handle => out of bounds or client area (depends on outer_h) */
	/* outer_h for TINY: bw + th + ch + bw = 1+20+600+1 = 622 */
	/* y=623 is outside */
	assert(region == WM_DECOR_REGION_NONE);

	free_test_decoration(deco);
	printf("  PASS: region_at_no_handle_tiny\n");
}

static void
test_region_at_no_titlebar_border(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_BORDER, 800, 600);

	/* BORDER has no titlebar. y=10 should be in client or border area */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 10);
	assert(region == WM_DECOR_REGION_CLIENT);

	free_test_decoration(deco);
	printf("  PASS: region_at_no_titlebar_border\n");
}

/* --- get_extents --- */

static void
test_get_extents_normal(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	/* NORMAL: top = bw + th + bw = 22, bottom = bw + hh + bw = 8 */
	assert(top == 22);
	assert(bottom == 8);
	assert(left == 1);
	assert(right == 1);

	free_test_decoration(deco);
	printf("  PASS: get_extents_normal\n");
}

static void
test_get_extents_none(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NONE, 800, 600);

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	assert(top == 0);
	assert(bottom == 0);
	assert(left == 0);
	assert(right == 0);

	free_test_decoration(deco);
	printf("  PASS: get_extents_none\n");
}

static void
test_get_extents_border(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_BORDER, 800, 600);

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	/* BORDER: top = bw = 1, bottom = bw = 1 (no titlebar, no handle) */
	assert(top == 1);
	assert(bottom == 1);
	assert(left == 1);
	assert(right == 1);

	free_test_decoration(deco);
	printf("  PASS: get_extents_border\n");
}

static void
test_get_extents_tab(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_TAB, 800, 600);

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	/* TAB: a titlebar, no handle; the frame keeps its border width */
	assert(top == 22);	/* and the titlebar's border line */
	assert(bottom == 1);
	assert(left == 1);
	assert(right == 1);

	free_test_decoration(deco);
	printf("  PASS: get_extents_tab\n");
}

static void
test_get_extents_tiny(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_TINY, 800, 600);

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	/* TINY: titlebar yes, handle no, borders no */
	assert(top == 22);	/* and the titlebar's border line */
	assert(bottom == 1);
	assert(left == 1);
	assert(right == 1);

	free_test_decoration(deco);
	printf("  PASS: get_extents_tiny\n");
}

static void
test_get_extents_tool(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_TOOL, 800, 600);

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	/* TOOL: same as TINY */
	assert(top == 22);	/* and the titlebar's border line */
	assert(bottom == 1);
	assert(left == 1);
	assert(right == 1);

	free_test_decoration(deco);
	printf("  PASS: get_extents_tool\n");
}

static void
test_get_extents_null(void)
{
	int top = -1, bottom = -1, left = -1, right = -1;
	wm_decoration_get_extents(NULL, &top, &bottom, &left, &right);
	assert(top == 0);
	assert(bottom == 0);
	assert(left == 0);
	assert(right == 0);
	printf("  PASS: get_extents_null\n");
}

/* --- Style helpers --- */

static void
test_style_titlebar_height_default(void)
{
	setup();
	test_style.window_title_height = 0;
	test_style.window_bevel_width = 2;

	/* Fluxbox: window.font's height, a bevel above and below, and 2 */
	int h = style_titlebar_height(&test_style);
	assert(h == 12 + 2 * 2 + 2);
	printf("  PASS: style_titlebar_height_default\n");
}

static void
test_style_titlebar_height_explicit(void)
{
	setup();
	test_style.window_title_height = 30;

	int h = style_titlebar_height(&test_style);
	assert(h == 30);
	printf("  PASS: style_titlebar_height_explicit\n");
}

static void
test_style_handle_height_default(void)
{
	setup();
	test_style.window_handle_width = 0;

	/* Fluxbox: no handleWidth, no handle */
	int h = style_handle_height(&test_style);
	assert(h == 0);
	printf("  PASS: style_handle_height_default\n");
}

static void
test_style_border_width_default(void)
{
	setup();
	test_style.window_border_width = -1;

	int w = style_border_width(&test_style);
	assert(w == 0);
	printf("  PASS: style_border_width_default\n");
}

/* --- wm_color_to_float4 --- */

static void
test_color_to_float4(void)
{
	struct wm_color c = {255, 0, 128, 255};
	float out[4];
	wm_color_to_float4(&c, out);
	assert(out[0] == 1.0f);
	assert(out[1] == 0.0f);
	assert(out[3] == 1.0f);
	printf("  PASS: color_to_float4\n");
}

/* --- tab_at (in-titlebar) --- */

static void
test_tab_at_no_group(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	int idx = wm_decoration_tab_at(deco, 100, 10);
	assert(idx == -1);

	free_test_decoration(deco);
	printf("  PASS: tab_at_no_group\n");
}

static void
test_tab_at_outside_titlebar(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Set up a fake tab group */
	struct wm_tab_group tg;
	tg.count = 2;
	tg.active_view = &test_view;
	wl_list_init(&tg.views);
	test_view.tab_group = &tg;
	deco->view = &test_view;

	/* Click outside titlebar y range (y=300 is in client area) */
	int idx = wm_decoration_tab_at(deco, 100, 300);
	assert(idx == -1);

	test_view.tab_group = NULL;
	free_test_decoration(deco);
	printf("  PASS: tab_at_outside_titlebar\n");
}

static void
test_tab_at_null(void)
{
	int idx = wm_decoration_tab_at(NULL, 0, 0);
	assert(idx == -1);
	printf("  PASS: tab_at_null\n");
}

static void
test_tab_at_multiple_intitlebar(void)
{
	setup();
	test_config.tabs_intitlebar = true;

	/* Create decoration first (setup_view is called inside) */
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 600, 400);
	deco->tab_bar_size = 0; /* in-titlebar tabs */

	struct wm_view view2 = {0};
	view2.server = &test_server;
	view2.title = "Tab 2";
	wl_list_init(&view2.tab_link);
	struct wm_view view3 = {0};
	view3.server = &test_server;
	view3.title = "Tab 3";
	wl_list_init(&view3.tab_link);

	/* Set up tab group after make_test_decoration (which calls setup_view) */
	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 3;
	tg.active_view = &test_view;
	/* Insert in reverse for correct order: test_view, view2, view3 */
	wl_list_insert(&tg.views, &view3.tab_link);
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	/* No buttons => label_width = content_width = 600
	 * tab_width = 600/3 = 200
	 * Titlebar y range: [bw=1, bw+th=21)
	 * label_x = bw = 1
	 * Tab 0: lx [0, 200)   => x=[1, 201)
	 * Tab 1: lx [200, 400) => x=[201, 401)
	 * Tab 2: lx [400, 600) => x=[401, 601)
	 */
	int idx = wm_decoration_tab_at(deco, 100, 10);
	assert(idx == 0);

	idx = wm_decoration_tab_at(deco, 300, 10);
	assert(idx == 1);

	idx = wm_decoration_tab_at(deco, 500, 10);
	assert(idx == 2);

	test_view.tab_group = NULL;
	free_test_decoration(deco);
	printf("  PASS: tab_at_multiple_intitlebar\n");
}

static void
test_tab_at_no_titlebar_preset(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_BORDER, 800, 600);

	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 2;
	tg.active_view = &test_view;
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	/* BORDER preset has no titlebar */
	int idx = wm_decoration_tab_at(deco, 100, 10);
	assert(idx == -1);

	test_view.tab_group = NULL;
	free_test_decoration(deco);
	printf("  PASS: tab_at_no_titlebar_preset\n");
}

/* --- tab_at (external tabs, as Fluxbox's alignTabs) --- */

static void
test_tab_at_external_horizontal(void)
{
	setup();
	test_config.tabs_intitlebar = false;
	test_config.tab_placement = WM_TAB_TOP_LEFT;

	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 400, 300);

	struct wm_view view2 = {0};
	view2.server = &test_server;
	wl_list_init(&view2.tab_link);

	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 2;
	tg.active_view = &test_view;
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	/* Over the frame's top left: a 130 x 22 box with its border, two
	 * 64 long tabs inside from (1, 1) */
	assert(wm_decoration_tab_at(deco, 30, 10) == 0);
	assert(wm_decoration_tab_at(deco, 100, 10) == 1);
	assert(wm_decoration_tab_at(deco, 200, 10) == -1);
	assert(wm_decoration_region_at(deco, 30, 10) ==
		WM_DECOR_REGION_LABEL);

	test_view.tab_group = NULL;
	free_test_decoration(deco);
	printf("  PASS: tab_at_external_horizontal\n");
}

static void
test_tab_at_external_vertical(void)
{
	setup();
	test_config.tabs_intitlebar = false;
	test_config.tab_placement = WM_TAB_LEFT_TOP;

	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 400, 300);

	struct wm_view view2 = {0};
	view2.server = &test_server;
	wl_list_init(&view2.tab_link);
	struct wm_view view3 = {0};
	view3.server = &test_server;
	wl_list_init(&view3.tab_link);

	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 3;
	tg.active_view = &test_view;
	wl_list_insert(&tg.views, &view3.tab_link);
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	/* Down the left side from the top, the first tab first: 22 wide,
	 * 3 x 64 long inside its border */
	assert(wm_decoration_tab_at(deco, 10, 1 + 32) == 0);
	assert(wm_decoration_tab_at(deco, 10, 1 + 100) == 1);
	assert(wm_decoration_tab_at(deco, 10, 1 + 170) == 2);
	assert(wm_decoration_tab_at(deco, 10, 1 + 250) == -1);

	test_view.tab_group = NULL;
	free_test_decoration(deco);
	printf("  PASS: tab_at_external_vertical\n");
}

/* --- get_extents with external tabs --- */

static void
test_get_extents_ext_tab_bar_top(void)
{
	setup();
	test_config.tabs_intitlebar = false;
	test_config.tab_placement = WM_TAB_TOP_LEFT;
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	/* tabs (20 + border 1, sharing the frame's) + bw + th + bw */
	assert(top == 21 + 1 + 20 + 1);
	assert(bottom == 8);
	assert(left == 1);
	assert(right == 1);

	free_test_decoration(deco);
	printf("  PASS: get_extents_ext_tab_bar_top\n");
}

static void
test_get_extents_ext_tab_bar_left(void)
{
	setup();
	test_config.tabs_intitlebar = false;
	test_config.tab_placement = WM_TAB_LEFT_TOP;
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	assert(top == 22);
	assert(bottom == 8);
	assert(left == 21 + 1);
	assert(right == 1);

	free_test_decoration(deco);
	printf("  PASS: get_extents_ext_tab_bar_left\n");
}

static void
test_get_extents_ext_tab_bar_right(void)
{
	setup();
	test_config.tabs_intitlebar = false;
	test_config.tab_placement = WM_TAB_RIGHT_TOP;
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	assert(left == 1);
	assert(right == 1 + 21);

	free_test_decoration(deco);
	printf("  PASS: get_extents_ext_tab_bar_right\n");
}

static void
test_get_extents_ext_tab_bar_bottom(void)
{
	setup();
	test_config.tabs_intitlebar = false;
	test_config.tab_placement = WM_TAB_BOTTOM;
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	assert(top == 22);
	assert(bottom == 8 + 21);

	free_test_decoration(deco);
	printf("  PASS: get_extents_ext_tab_bar_bottom\n");
}

static void
test_get_extents_null_params(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* Should not crash with NULL output pointers */
	wm_decoration_get_extents(deco, NULL, NULL, NULL, NULL);

	int top;
	wm_decoration_get_extents(deco, &top, NULL, NULL, NULL);
	assert(top == 22);

	free_test_decoration(deco);
	printf("  PASS: get_extents_null_params\n");
}

/* --- configure_buttons_replace --- */

static void
test_configure_buttons_replace(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	wm_decoration_configure_buttons(deco, "Close", "Maximize");
	assert(deco->buttons_left_count == 1);
	assert(deco->buttons_right_count == 1);

	/* Replace with different layout */
	wm_decoration_configure_buttons(deco, "Stick Shade", "Close");
	assert(deco->buttons_left_count == 2);
	assert(deco->buttons_right_count == 1);
	assert(deco->buttons_left[0].type == WM_BUTTON_STICK);
	assert(deco->buttons_left[1].type == WM_BUTTON_SHADE);

	free_test_decoration(deco);
	printf("  PASS: configure_buttons_replace\n");
}

static void
test_configure_buttons_empty(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	wm_decoration_configure_buttons(deco, "", "");
	assert(deco->buttons_left_count == 0);
	assert(deco->buttons_left == NULL);
	assert(deco->buttons_right_count == 0);
	assert(deco->buttons_right == NULL);

	free_test_decoration(deco);
	printf("  PASS: configure_buttons_empty\n");
}

/* --- region_at with button --- */

static void
test_region_at_button(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	free(deco->buttons_left);
	deco->buttons_left = calloc(1, sizeof(struct wm_decor_button));
	deco->buttons_left_count = 1;
	deco->buttons_left[0].type = WM_BUTTON_CLOSE;
	deco->buttons_left[0].box = (struct wlr_box){5, 5, 12, 12};

	/* Hit inside button */
	enum wm_decor_region region = wm_decoration_region_at(deco, 10, 10);
	assert(region == WM_DECOR_REGION_BUTTON);

	free_test_decoration(deco);
	printf("  PASS: region_at_button\n");
}

/* --- region_at with NONE preset --- */

static void
test_region_at_none_preset(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NONE, 800, 600);

	/* NONE: no titlebar, no handle, and no border either (as its
	 * extents say) */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 300);
	assert(region == WM_DECOR_REGION_CLIENT);
	region = wm_decoration_region_at(deco, 400, 0);
	assert(region == WM_DECOR_REGION_CLIENT);

	free_test_decoration(deco);
	printf("  PASS: region_at_none_preset\n");
}

/* --- style helpers: additional --- */

static void
test_style_titlebar_height_fallback(void)
{
	setup();
	test_style.window_title_height = 0;
	test_style.window_label_focus_font.size = 0;

	/* window.font (12 here) and 2, no bevel */
	int h = style_titlebar_height(&test_style);
	assert(h == 14);
	printf("  PASS: style_titlebar_height_fallback\n");
}

static void
test_style_handle_height_explicit(void)
{
	setup();
	test_style.window_handle_width = 10;

	int h = style_handle_height(&test_style);
	assert(h == 10);
	printf("  PASS: style_handle_height_explicit\n");
}

static void
test_style_border_width_zero(void)
{
	setup();
	test_style.window_border_width = 0;

	/* 0 is >= 0, so returns 0 */
	int w = style_border_width(&test_style);
	assert(w == 0);
	printf("  PASS: style_border_width_zero\n");
}

static void
test_style_border_width_explicit(void)
{
	setup();
	test_style.window_border_width = 3;

	int w = style_border_width(&test_style);
	assert(w == 3);
	printf("  PASS: style_border_width_explicit\n");
}

/* --- decoration_create / destroy full path --- */

static void
test_decoration_create_and_destroy(void)
{
	setup();
	setup_view();

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->view == &test_view);
	assert(deco->server == &test_server);
	assert(deco->focused == true);
	assert(deco->shaded == false);
	assert(deco->preset == WM_DECOR_NORMAL);
	assert(deco->titlebar_height == 20);
	assert(deco->handle_height == 6);
	assert(deco->border_width == 1);
	assert(deco->content_width == 800);
	assert(deco->content_height == 600);
	assert(deco->tree != NULL);
	assert(deco->titlebar_tree != NULL);

	wm_decoration_destroy(deco);
	printf("  PASS: decoration_create_and_destroy\n");
}

static void
test_decoration_destroy_null(void)
{
	/* Should not crash */
	wm_decoration_destroy(NULL);
	printf("  PASS: decoration_destroy_null\n");
}

/* --- decoration_update --- */

static void
test_decoration_update_null_decoration(void)
{
	setup();
	/* Should not crash */
	wm_decoration_update(NULL, &test_style);
	printf("  PASS: decoration_update_null_decoration\n");
}

static void
test_decoration_update_null_style(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* Should not crash */
	wm_decoration_update(deco, NULL);
	wm_decoration_update_title(NULL, &test_style);
	wm_decoration_update_title(deco, NULL);

	wm_decoration_destroy(deco);
	printf("  PASS: decoration_update_null_style\n");
}

static void
test_decoration_update_recalculates_dimensions(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->titlebar_height == 20);

	/* Change style and update */
	test_style.window_title_height = 30;
	test_style.window_handle_width = 10;
	test_style.window_border_width = 2;
	wm_decoration_update(deco, &test_style);

	assert(deco->titlebar_height == 30);
	assert(deco->handle_height == 10);
	assert(deco->border_width == 2);

	wm_decoration_destroy(deco);
	printf("  PASS: decoration_update_recalculates_dimensions\n");
}

/* --- decoration_set_focused --- */

static void
test_set_focused_changes_state(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->focused == true);

	wm_decoration_set_focused(deco, false, &test_style);
	assert(deco->focused == false);

	wm_decoration_set_focused(deco, true, &test_style);
	assert(deco->focused == true);

	wm_decoration_destroy(deco);
	printf("  PASS: set_focused_changes_state\n");
}

static void
test_set_focused_noop_same_state(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->focused == true);

	/* Setting to same state should be a no-op (no crash, no change) */
	wm_decoration_set_focused(deco, true, &test_style);
	assert(deco->focused == true);

	wm_decoration_destroy(deco);
	printf("  PASS: set_focused_noop_same_state\n");
}

static void
test_set_focused_null(void)
{
	setup();
	/* Should not crash */
	wm_decoration_set_focused(NULL, true, &test_style);
	printf("  PASS: set_focused_null\n");
}

/* --- decoration_set_shaded --- */

static void
test_set_shaded_saves_geometry(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->shaded == false);
	assert(deco->content_width == 800);
	assert(deco->content_height == 600);

	wm_decoration_set_shaded(deco, true, &test_style);
	assert(deco->shaded == true);
	/* Geometry should be saved */
	assert(deco->shaded_saved_geometry.width == 800);
	assert(deco->shaded_saved_geometry.height == 600);

	wm_decoration_destroy(deco);
	printf("  PASS: set_shaded_saves_geometry\n");
}

static void
test_set_shaded_unshade_restores(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	wm_decoration_set_shaded(deco, true, &test_style);
	assert(deco->shaded == true);

	/* Unshade should restore geometry */
	wm_decoration_set_shaded(deco, false, &test_style);
	assert(deco->shaded == false);
	assert(deco->content_width == 800);
	assert(deco->content_height == 600);

	wm_decoration_destroy(deco);
	printf("  PASS: set_shaded_unshade_restores\n");
}

static void
test_set_shaded_noop_same_state(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* Shading when already not shaded is a no-op */
	wm_decoration_set_shaded(deco, false, &test_style);
	assert(deco->shaded == false);

	wm_decoration_destroy(deco);
	printf("  PASS: set_shaded_noop_same_state\n");
}

static void
test_set_shaded_null(void)
{
	/* Should not crash */
	wm_decoration_set_shaded(NULL, true, &test_style);
	printf("  PASS: set_shaded_null\n");
}

/* --- decoration_set_preset --- */

static void
test_set_preset_transitions(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->preset == WM_DECOR_NORMAL);

	/* Transition to NONE */
	wm_decoration_set_preset(deco, WM_DECOR_NONE, &test_style);
	assert(deco->preset == WM_DECOR_NONE);

	/* Transition to BORDER */
	wm_decoration_set_preset(deco, WM_DECOR_BORDER, &test_style);
	assert(deco->preset == WM_DECOR_BORDER);

	/* Transition to TAB */
	wm_decoration_set_preset(deco, WM_DECOR_TAB, &test_style);
	assert(deco->preset == WM_DECOR_TAB);

	/* Transition to TINY */
	wm_decoration_set_preset(deco, WM_DECOR_TINY, &test_style);
	assert(deco->preset == WM_DECOR_TINY);

	/* Transition to TOOL */
	wm_decoration_set_preset(deco, WM_DECOR_TOOL, &test_style);
	assert(deco->preset == WM_DECOR_TOOL);

	/* Back to NORMAL */
	wm_decoration_set_preset(deco, WM_DECOR_NORMAL, &test_style);
	assert(deco->preset == WM_DECOR_NORMAL);

	wm_decoration_destroy(deco);
	printf("  PASS: set_preset_transitions\n");
}

static void
test_set_preset_noop_same(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->preset == WM_DECOR_NORMAL);

	/* Same preset is a no-op */
	wm_decoration_set_preset(deco, WM_DECOR_NORMAL, &test_style);
	assert(deco->preset == WM_DECOR_NORMAL);

	wm_decoration_destroy(deco);
	printf("  PASS: set_preset_noop_same\n");
}

static void
test_set_preset_null(void)
{
	setup();
	/* Should not crash */
	wm_decoration_set_preset(NULL, WM_DECOR_NONE, &test_style);
	printf("  PASS: set_preset_null\n");
}

/* --- region_at with TOOL preset --- */

static void
test_region_at_tool_has_titlebar(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_TOOL, 800, 600);

	/* TOOL has titlebar but no handle */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 10);
	assert(region == WM_DECOR_REGION_LABEL);

	/* outer_h for TOOL: bw(1) + th(20) + ch(600) + bw(1) = 622 */
	/* y=623 is outside */
	region = wm_decoration_region_at(deco, 400, 623);
	assert(region == WM_DECOR_REGION_NONE);

	free_test_decoration(deco);
	printf("  PASS: region_at_tool_has_titlebar\n");
}

/* --- region_at with external tab bar region --- */

static void
test_region_at_external_tab_bar(void)
{
	setup();
	test_config.tabs_intitlebar = false;
	test_config.tab_placement = WM_TAB_TOP;
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	/* The one tab is centred over the frame: x 368..433, y 0..21 */
	assert(wm_decoration_region_at(deco, 400, 10) ==
		WM_DECOR_REGION_LABEL);
	assert(wm_decoration_region_at(deco, 100, 10) ==
		WM_DECOR_REGION_NONE);

	free_test_decoration(deco);
	printf("  PASS: region_at_external_tab_bar\n");
}

/* --- button_at edge boundary --- */

static void
test_button_at_edge_boundary(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	free(deco->buttons_left);
	deco->buttons_left = calloc(1, sizeof(struct wm_decor_button));
	deco->buttons_left_count = 1;
	deco->buttons_left[0].type = WM_BUTTON_CLOSE;
	deco->buttons_left[0].box = (struct wlr_box){10, 5, 12, 12};

	/* Exact left edge of button - should hit */
	struct wm_decor_button *btn = wm_decoration_button_at(deco, 10, 10);
	assert(btn != NULL);

	/* Exact top edge - should hit */
	btn = wm_decoration_button_at(deco, 15, 5);
	assert(btn != NULL);

	/* One pixel past right edge (10+12=22) - should miss */
	btn = wm_decoration_button_at(deco, 22, 10);
	assert(btn == NULL);

	/* One pixel past bottom edge (5+12=17) - should miss */
	btn = wm_decoration_button_at(deco, 15, 17);
	assert(btn == NULL);

	/* One pixel before left edge - should miss */
	btn = wm_decoration_button_at(deco, 9, 10);
	assert(btn == NULL);

	free_test_decoration(deco);
	printf("  PASS: button_at_edge_boundary\n");
}

/* --- button_at with multiple left and right buttons --- */

static void
test_button_at_multiple_buttons(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);

	free(deco->buttons_left);
	deco->buttons_left = calloc(2, sizeof(struct wm_decor_button));
	deco->buttons_left_count = 2;
	deco->buttons_left[0].type = WM_BUTTON_STICK;
	deco->buttons_left[0].box = (struct wlr_box){5, 5, 12, 12};
	deco->buttons_left[1].type = WM_BUTTON_SHADE;
	deco->buttons_left[1].box = (struct wlr_box){21, 5, 12, 12};

	free(deco->buttons_right);
	deco->buttons_right = calloc(2, sizeof(struct wm_decor_button));
	deco->buttons_right_count = 2;
	deco->buttons_right[0].type = WM_BUTTON_MAXIMIZE;
	deco->buttons_right[0].box = (struct wlr_box){760, 5, 12, 12};
	deco->buttons_right[1].type = WM_BUTTON_CLOSE;
	deco->buttons_right[1].box = (struct wlr_box){776, 5, 12, 12};

	/* Hit second left button */
	struct wm_decor_button *btn = wm_decoration_button_at(deco, 25, 10);
	assert(btn != NULL);
	assert(btn->type == WM_BUTTON_SHADE);

	/* Hit first right button */
	btn = wm_decoration_button_at(deco, 765, 10);
	assert(btn != NULL);
	assert(btn->type == WM_BUTTON_MAXIMIZE);

	/* Hit second right button */
	btn = wm_decoration_button_at(deco, 780, 10);
	assert(btn != NULL);
	assert(btn->type == WM_BUTTON_CLOSE);

	free_test_decoration(deco);
	printf("  PASS: button_at_multiple_buttons\n");
}

/* --- get_extents with zero border width --- */

static void
test_get_extents_zero_border(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);
	deco->border_width = 0;

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	/* NORMAL with bw=0: top = 0 + th(20) = 20, bottom = 0 + hh(6) = 6 */
	assert(top == 20);
	assert(bottom == 6);
	assert(left == 0);
	assert(right == 0);

	free_test_decoration(deco);
	printf("  PASS: get_extents_zero_border\n");
}

/* --- get_extents with large border width --- */

static void
test_get_extents_large_border(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);
	deco->border_width = 10;

	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);

	/* NORMAL with bw=10: the border, titlebar and its border line;
	 * the handle's border line, handle and border */
	assert(top == 10 + 20 + 10);
	assert(bottom == 10 + 6 + 10);
	assert(left == 10);
	assert(right == 10);

	free_test_decoration(deco);
	printf("  PASS: get_extents_large_border\n");
}

/* --- region_at with zero border width --- */

static void
test_region_at_zero_border(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL, 800, 600);
	deco->border_width = 0;
	deco->content_area.x = 0;
	deco->content_area.y = 20;

	/* With bw=0, there are no border regions; y=0 is titlebar */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 0);
	assert(region == WM_DECOR_REGION_LABEL);

	/* Client area */
	region = wm_decoration_region_at(deco, 400, 300);
	assert(region == WM_DECOR_REGION_CLIENT);

	free_test_decoration(deco);
	printf("  PASS: region_at_zero_border\n");
}

/* --- decoration_create with custom config buttons --- */

static void
test_decoration_create_custom_buttons(void)
{
	setup();
	setup_view();
	test_config.titlebar_left = "Close Shade";
	test_config.titlebar_right = "Minimize";

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->buttons_left_count == 2);
	assert(deco->buttons_left[0].type == WM_BUTTON_CLOSE);
	assert(deco->buttons_left[1].type == WM_BUTTON_SHADE);
	assert(deco->buttons_right_count == 1);
	assert(deco->buttons_right[0].type == WM_BUTTON_ICONIFY);

	wm_decoration_destroy(deco);
	/* Reset config */
	test_config.titlebar_left = NULL;
	test_config.titlebar_right = NULL;
	printf("  PASS: decoration_create_custom_buttons\n");
}

/* --- pixel_buffer_begin_data_ptr_access --- */

static void
test_pixel_buffer_write_rejected(void)
{
	setup();
	/* Test that wlr_buffer_from_cairo produces a buffer that rejects writes */
	cairo_surface_t *surface = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, 10, 10);
	struct wlr_buffer *buf = wlr_buffer_from_cairo(surface);
	assert(buf != NULL);

	/* The pixel_buffer should reject write access */
	void *data;
	uint32_t format;
	size_t stride;
	bool ok = pixel_buffer_begin_data_ptr_access(buf,
		WLR_BUFFER_DATA_PTR_ACCESS_WRITE, &data, &format, &stride);
	assert(ok == false);

	/* Read access should succeed */
	ok = pixel_buffer_begin_data_ptr_access(buf, 0, &data, &format, &stride);
	assert(ok == true);
	assert(format == DRM_FORMAT_ARGB8888);
	assert(data != NULL);

	pixel_buffer_end_data_ptr_access(buf);
	pixel_buffer_destroy(buf);
	printf("  PASS: pixel_buffer_write_rejected\n");
}

/* --- wlr_buffer_from_cairo null --- */

static void
test_wlr_buffer_from_cairo_null(void)
{
	struct wlr_buffer *buf = wlr_buffer_from_cairo(NULL);
	assert(buf == NULL);
	printf("  PASS: wlr_buffer_from_cairo_null\n");
}

/* --- layout_and_render dimension calculation via update with NORMAL --- */

static void
test_update_normal_content_area(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* NORMAL: content_area.x = bw + ext_left = 1 + 0 = 1 */
	/* content_area.y = bw + top_height + ext_top = 1 + 20 + 0 = 21 */
	assert(deco->content_area.x == 1);
	assert(deco->content_area.y == 22);
	assert(deco->content_area.width == 800);
	assert(deco->content_area.height == 600);

	wm_decoration_destroy(deco);
	printf("  PASS: update_normal_content_area\n");
}

/* --- layout_and_render with TAB preset --- */

static void
test_update_tab_preset_content_area(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* Switch to TAB preset: has titlebar, no handle */
	wm_decoration_set_preset(deco, WM_DECOR_TAB, &test_style);

	/* TAB: has_titlebar=true, has_handle=false, has_borders=false */
	/* content_area.x = bw = 1, content_area.y = bw + th = 21 */
	assert(deco->content_area.x == 1);
	assert(deco->content_area.y == 22);
	assert(deco->content_area.width == 800);
	assert(deco->content_area.height == 600);

	wm_decoration_destroy(deco);
	printf("  PASS: update_tab_preset_content_area\n");
}

/* --- layout_and_render with NONE preset --- */

static void
test_update_none_preset_disables_elements(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* Switch to NONE: all disabled */
	wm_decoration_set_preset(deco, WM_DECOR_NONE, &test_style);

	/* Borders disabled */
	assert(deco->border_top->node.enabled == 0);
	assert(deco->border_bottom->node.enabled == 0);
	assert(deco->border_left->node.enabled == 0);
	assert(deco->border_right->node.enabled == 0);

	/* Titlebar disabled */
	assert(deco->titlebar_tree->node.enabled == 0);

	/* Handle and grips disabled */
	assert(deco->handle_buf->node.enabled == 0);
	assert(deco->grip_left->node.enabled == 0);
	assert(deco->grip_right->node.enabled == 0);

	wm_decoration_destroy(deco);
	printf("  PASS: update_none_preset_disables_elements\n");
}

/* --- layout_and_render with BORDER preset --- */

static void
test_update_border_preset_no_titlebar_no_handle(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	wm_decoration_set_preset(deco, WM_DECOR_BORDER, &test_style);

	/* BORDER: has_borders=true, has_titlebar=false, has_handle=false */
	/* Borders should be enabled */
	assert(deco->border_top->node.enabled == 1);
	assert(deco->border_bottom->node.enabled == 1);
	assert(deco->border_left->node.enabled == 1);
	assert(deco->border_right->node.enabled == 1);

	/* Titlebar should be disabled */
	assert(deco->titlebar_tree->node.enabled == 0);

	/* Handle/grips should be disabled */
	assert(deco->handle_buf->node.enabled == 0);
	assert(deco->grip_left->node.enabled == 0);
	assert(deco->grip_right->node.enabled == 0);

	/* content_area: x = bw=1, y = bw + 0 = 1 (no titlebar) */
	assert(deco->content_area.x == 1);
	assert(deco->content_area.y == 1);

	wm_decoration_destroy(deco);
	printf("  PASS: update_border_preset_no_titlebar_no_handle\n");
}

/* --- layout_and_render with TINY preset --- */

static void
test_update_tiny_preset_has_titlebar_no_handle(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	wm_decoration_set_preset(deco, WM_DECOR_TINY, &test_style);

	/* TINY: has_titlebar=true, has_handle=false, has_borders=false */
	assert(deco->titlebar_tree->node.enabled == 1);
	assert(deco->handle_buf->node.enabled == 0);
	assert(deco->grip_left->node.enabled == 0);
	assert(deco->grip_right->node.enabled == 0);

	wm_decoration_destroy(deco);
	printf("  PASS: update_tiny_preset_has_titlebar_no_handle\n");
}

/* --- layout_and_render NORMAL borders enabled with position check --- */

static void
test_update_normal_border_positions(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* NORMAL: borders enabled, check positions */
	/* Top border at (0, 0), size outer_width x bw */
	assert(deco->border_top->node.enabled == 1);
	assert(deco->border_top->node.x == 0);
	assert(deco->border_top->node.y == 0);

	/* Left border at (0, 0) */
	assert(deco->border_left->node.enabled == 1);
	assert(deco->border_left->node.x == 0);
	assert(deco->border_left->node.y == 0);

	/* Right border at (outer_width - bw, 0) = (800+2-1, 0) = (801, 0) */
	assert(deco->border_right->node.enabled == 1);
	assert(deco->border_right->node.x == 801);
	assert(deco->border_right->node.y == 0);

	/* Bottom border at (0, total_h - bw) */
	/* total_h = th(20) + ch(600) + hh(6) + 2*bw(2) = 628 */
	assert(deco->border_bottom->node.enabled == 1);
	assert(deco->border_bottom->node.x == 0);
	assert(deco->border_bottom->node.y == 629);

	wm_decoration_destroy(deco);
	printf("  PASS: update_normal_border_positions\n");
}

/* --- layout_and_render border size checks --- */

static void
test_update_normal_border_sizes(void)
{
	setup();
	setup_view();
	test_style.window_border_width = 3;
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* outer_width = cw + 2*bw = 800 + 6 = 806 */
	/* total_h = th(20) + ch(600) + hh(6) + 2*bw(6) = 632 */
	/* Top border: 806 x 3 */
	assert(deco->border_top->width == 806);
	assert(deco->border_top->height == 3);

	/* Bottom border: 806 x 3 */
	assert(deco->border_bottom->width == 806);
	assert(deco->border_bottom->height == 3);

	/* Left border: 3 x 632 */
	assert(deco->border_left->width == 3);
	assert(deco->border_left->height == 638);

	/* Right border: 3 x 632 */
	assert(deco->border_right->width == 3);
	assert(deco->border_right->height == 638);

	wm_decoration_destroy(deco);
	printf("  PASS: update_normal_border_sizes\n");
}

/* --- wm_decoration_create with all buttons on one side --- */

static void
test_create_all_buttons_left(void)
{
	setup();
	setup_view();
	test_config.titlebar_left = "Close Maximize Minimize Shade Stick";
	test_config.titlebar_right = "";

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->buttons_left_count == 5);
	assert(deco->buttons_right_count == 0);
	assert(deco->buttons_right == NULL);

	assert(deco->buttons_left[0].type == WM_BUTTON_CLOSE);
	assert(deco->buttons_left[1].type == WM_BUTTON_MAXIMIZE);
	assert(deco->buttons_left[2].type == WM_BUTTON_ICONIFY);
	assert(deco->buttons_left[3].type == WM_BUTTON_SHADE);
	assert(deco->buttons_left[4].type == WM_BUTTON_STICK);

	wm_decoration_destroy(deco);
	test_config.titlebar_left = NULL;
	test_config.titlebar_right = NULL;
	printf("  PASS: create_all_buttons_left\n");
}

/* --- wm_decoration_create with no config (defaults) --- */

static void
test_create_no_config(void)
{
	setup();
	setup_view();
	test_server.config = NULL;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	/* Fluxbox's default: left="Stick", right="Minimize Maximize Close" */
	assert(deco->buttons_left_count == 1);
	assert(deco->buttons_left[0].type == WM_BUTTON_STICK);
	assert(deco->buttons_right_count == 3);
	assert(deco->buttons_right[0].type == WM_BUTTON_ICONIFY);
	assert(deco->buttons_right[2].type == WM_BUTTON_CLOSE);

	wm_decoration_destroy(deco);
	test_server.config = &test_config;
	printf("  PASS: create_no_config\n");
}

/* --- shade/unshade full cycle verifying geometry at each step --- */

static void
test_shade_unshade_full_cycle_geometry(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->content_width == 800);
	assert(deco->content_height == 600);
	assert(deco->shaded == false);

	/* Shade: save geometry, disable handle/grips */
	wm_decoration_set_shaded(deco, true, &test_style);
	assert(deco->shaded == true);
	assert(deco->shaded_saved_geometry.width == 800);
	assert(deco->shaded_saved_geometry.height == 600);
	assert(deco->handle_buf->node.enabled == 0);
	assert(deco->grip_left->node.enabled == 0);
	assert(deco->grip_right->node.enabled == 0);

	/* Unshade: restore geometry, update layout */
	wm_decoration_set_shaded(deco, false, &test_style);
	assert(deco->shaded == false);
	assert(deco->content_width == 800);
	assert(deco->content_height == 600);
	/* Handle/grips should be re-enabled after update */
	assert(deco->handle_buf->node.enabled == 1);
	assert(deco->grip_left->node.enabled == 0);
	assert(deco->grip_right->node.enabled == 0);

	wm_decoration_destroy(deco);
	printf("  PASS: shade_unshade_full_cycle_geometry\n");
}

/* --- shade/unshade double shade is no-op --- */

static void
test_shade_double_shade_noop(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	wm_decoration_set_shaded(deco, true, &test_style);
	assert(deco->shaded == true);
	assert(deco->shaded_saved_geometry.width == 800);

	/* Shading again is a no-op */
	wm_decoration_set_shaded(deco, true, &test_style);
	assert(deco->shaded == true);
	assert(deco->shaded_saved_geometry.width == 800);

	wm_decoration_destroy(deco);
	printf("  PASS: shade_double_shade_noop\n");
}

/* --- update with round corners enables border frame --- */

static void
test_update_round_corners_border_frame(void)
{
	setup();
	setup_view();
	test_style.window_round_corners = WM_CORNER_TOP_LEFT | WM_CORNER_TOP_RIGHT;
	test_style.window_bevel_width = 4;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* With round_corners set, border_frame should be enabled */
	assert(deco->border_frame != NULL);
	assert(deco->border_frame->node.enabled == 1);

	/* The corners are images no larger than they need to be, and the
	 * border rects go between them */
	assert(deco->border_corners[0]->node.x == 0);
	assert(deco->border_corners[0]->node.y == 0);
	assert(deco->border_top->node.enabled == 1);
	assert(deco->border_top->node.x == CORNER_SIZE);
	assert(deco->border_left->node.y == CORNER_SIZE);
	assert(deco->border_corners[3]->node.x == deco->border_top->node.x +
		deco->border_top->width);
	assert(deco->border_corners[3]->node.y == deco->border_left->node.y +
		deco->border_left->height);

	wm_decoration_destroy(deco);
	test_style.window_round_corners = 0;
	test_style.window_bevel_width = 0;
	printf("  PASS: update_round_corners_border_frame\n");
}

/* --- update without round corners disables border frame --- */

static void
test_update_no_round_corners_rect_borders(void)
{
	setup();
	setup_view();
	test_style.window_round_corners = 0;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* No round corners: border_frame disabled, rect borders enabled */
	assert(deco->border_frame->node.enabled == 0);
	assert(deco->border_top->node.enabled == 1);
	assert(deco->border_bottom->node.enabled == 1);
	assert(deco->border_left->node.enabled == 1);
	assert(deco->border_right->node.enabled == 1);

	wm_decoration_destroy(deco);
	printf("  PASS: update_no_round_corners_rect_borders\n");
}

/* --- update with external tab bar (top placement) --- */

static void
test_update_ext_tab_bar_top_content_area(void)
{
	setup();
	setup_view();
	test_config.tabs_intitlebar = false;
	test_config.tab_width = 25;
	test_config.tab_placement = WM_TAB_TOP_LEFT;

	/* Create a tab group with 2 views */
	struct wm_view view2 = {0};
	view2.server = &test_server;
	view2.title = "Tab 2";
	wl_list_init(&view2.tab_link);

	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 2;
	tg.active_view = &test_view;
	tg.server = &test_server;

	setup_view();
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* Tabs over the frame (20 thick, a border shared with it), then
	 * the border, the titlebar and its border line */
	assert(deco->tab_bar_size != 0);
	assert(deco->content_area.y == 21 + 1 + 20 + 1);
	assert(deco->content_area.x == 1);
	assert(deco->tab_bar_box.width == 2 * 25 + 2);

	/* Tab bar buf should be enabled */
	assert(deco->tab_bar_buf->node.enabled == 1);

	test_view.tab_group = NULL;
	wm_decoration_destroy(deco);
	test_config.tabs_intitlebar = true;
	test_config.tab_width = 64;
	test_config.tab_placement = 0;
	printf("  PASS: update_ext_tab_bar_top_content_area\n");
}

/* --- update with external tab bar (left placement) --- */

static void
test_update_ext_tab_bar_left_content_area(void)
{
	setup();
	setup_view();
	test_config.tabs_intitlebar = false;
	test_config.tab_width = 30;
	test_config.tab_placement = WM_TAB_LEFT_TOP;

	struct wm_view view2 = {0};
	view2.server = &test_server;
	view2.title = "Tab 2";
	wl_list_init(&view2.tab_link);

	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 2;
	tg.active_view = &test_view;
	tg.server = &test_server;

	setup_view();
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* Tabs down the left (20 thick), then the frame's border */
	assert(deco->tab_bar_size != 0);
	assert(deco->content_area.x == 21 + 1);
	assert(deco->content_area.y == 22);
	assert(deco->tab_bar_box.height == 2 * 30 + 2);

	test_view.tab_group = NULL;
	wm_decoration_destroy(deco);
	test_config.tabs_intitlebar = true;
	test_config.tab_width = 64;
	test_config.tab_placement = 0;
	printf("  PASS: update_ext_tab_bar_left_content_area\n");
}

/* --- focus border enabled when focused and width > 0 --- */

static void
test_update_focus_border_enabled(void)
{
	setup();
	setup_view();
	test_style.window_focus_border_width = 3;
	test_style.window_focus_border_color = (struct wm_color){255, 0, 0, 255};

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->focused == true);

	/* Focus border should be enabled (focused + width > 0 + has_titlebar) */
	assert(deco->focus_border != NULL);
	assert(deco->focus_border->node.enabled == 1);

	/* Position should be at (-fbw, -fbw) = (-3, -3) */
	assert(deco->focus_border->node.x == -3);
	assert(deco->focus_border->node.y == -3);
	/* Four sides, not an image as large as the window */
	struct wlr_scene_rect **side = deco->focus_border_sides;
	assert(side[0]->height == 3 && side[1]->height == 3);
	assert(side[2]->width == 3 && side[3]->width == 3);
	assert(side[0]->width == side[3]->node.x + 3);
	assert(side[1]->node.y == side[2]->node.y + side[2]->height);

	wm_decoration_destroy(deco);
	test_style.window_focus_border_width = 0;
	printf("  PASS: update_focus_border_enabled\n");
}

/* --- focus border disabled when unfocused --- */

static void
test_update_focus_border_disabled_unfocused(void)
{
	setup();
	setup_view();
	test_style.window_focus_border_width = 3;
	test_style.window_focus_border_color = (struct wm_color){255, 0, 0, 255};

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->focused == true);
	assert(deco->focus_border->node.enabled == 1);

	/* Unfocus the decoration */
	wm_decoration_set_focused(deco, false, &test_style);
	assert(deco->focused == false);

	/* Focus border should now be disabled */
	assert(deco->focus_border->node.enabled == 0);

	wm_decoration_destroy(deco);
	test_style.window_focus_border_width = 0;
	printf("  PASS: update_focus_border_disabled_unfocused\n");
}

/* --- focus border disabled when width is 0 --- */

static void
test_update_focus_border_disabled_zero_width(void)
{
	setup();
	setup_view();
	test_style.window_focus_border_width = 0;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->focused == true);

	/* Focus border should be disabled (width == 0) */
	assert(deco->focus_border->node.enabled == 0);

	wm_decoration_destroy(deco);
	printf("  PASS: update_focus_border_disabled_zero_width\n");
}

/* --- update with different style re-renders with new dimensions --- */

static void
test_update_style_change_dimensions(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->titlebar_height == 20);
	assert(deco->handle_height == 6);
	assert(deco->border_width == 1);

	/* Change style */
	struct wm_style new_style = test_style;
	new_style.window_title_height = 40;
	new_style.window_handle_width = 12;
	new_style.window_border_width = 5;

	wm_decoration_update(deco, &new_style);
	assert(deco->titlebar_height == 40);
	assert(deco->handle_height == 12);
	assert(deco->border_width == 5);

	/* Content area should reflect new dimensions */
	/* content_area.x = bw(5), content_area.y = bw(5) + th(40) = 45 */
	assert(deco->content_area.x == 5);
	assert(deco->content_area.y == 5 + 40 + 5);

	wm_decoration_destroy(deco);
	printf("  PASS: update_style_change_dimensions\n");
}

/* --- handle and grip positions in NORMAL layout --- */

static void
test_update_normal_handle_grip_positions(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* The handle row, grips and their border lines drawn in it:
	 * y = bw + th + bw + ch + bw = 623, across the client's width */
	assert(deco->handle_buf->node.enabled == 1);
	assert(deco->handle_buf->node.y == 623);
	assert(deco->handle_buf->node.x == 1);
	assert(deco->grip_left->node.enabled == 0);
	assert(deco->grip_right->node.enabled == 0);

	/* The border lines under the titlebar and over the handle */
	assert(deco->sep_top->node.enabled == 1);
	assert(deco->sep_top->node.y == 21);
	assert(deco->sep_bottom->node.y == 622);

	wm_decoration_destroy(deco);
	printf("  PASS: update_normal_handle_grip_positions\n");
}

/* --- titlebar tree position --- */

static void
test_update_titlebar_tree_position(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* Titlebar tree at (bw, bw) = (1, 1) */
	assert(deco->titlebar_tree->node.x == 1);
	assert(deco->titlebar_tree->node.y == 1);

	wm_decoration_destroy(deco);
	printf("  PASS: update_titlebar_tree_position\n");
}

/* --- render_button direct tests --- */

static void
test_render_button_fallback_bg(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL,
		400, 300);
	struct wm_decor_button btn = { .type = WM_BUTTON_CLOSE };

	/* No picture: the texture (here none) and the glyph */
	struct wlr_buffer *buf = render_button(deco, &test_style, &btn,
		DEFAULT_BUTTON_SIZE);
	assert(buf != NULL);
	wlr_buffer_drop(buf);
	btn.pressed = true;
	buf = render_button(deco, &test_style, &btn, 6);
	assert(buf != NULL);
	wlr_buffer_drop(buf);
	free_test_decoration(deco);
	printf("  PASS: render_button_fallback_bg\n");
}

static void
test_render_button_small_glyph(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL,
		400, 300);
	struct wm_decor_button btn = { .type = WM_BUTTON_STICK };

	/* A picture that doesn't load falls back to the glyph */
	test_style.window_pixmaps[WM_PIXMAP_STUCK][WM_PIXMAP_FOCUS] =
		"/nonexistent.xpm";
	test_view.sticky = true;
	assert(button_toggled(deco, WM_BUTTON_STICK));
	struct wlr_buffer *buf = render_button(deco, &test_style, &btn, 6);
	assert(buf != NULL);
	wlr_buffer_drop(buf);
	test_style.window_pixmaps[WM_PIXMAP_STUCK][WM_PIXMAP_FOCUS] = NULL;
	test_view.sticky = false;
	free_test_decoration(deco);
	printf("  PASS: render_button_small_glyph\n");
}

/* --- render_label direct tests --- */

static void
test_render_label_center_justify(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL,
		400, 300);
	test_style.window_justify = WM_JUSTIFY_CENTER;
	struct frame_geom g;
	frame_geometry(deco, &test_style, &g);
	/* No buttons and no bevel: the label is the whole titlebar */
	assert(g.label_x == 0 && g.label_w == 400 && g.button_size == 20);

	struct wlr_buffer *buf = render_label(deco, &test_style, &g);
	assert(buf != NULL);
	wlr_buffer_drop(buf);
	free_test_decoration(deco);
	printf("  PASS: render_label_center_justify\n");
}

static void
test_render_label_right_justify(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL,
		400, 300);
	test_style.window_bevel_width = 2;
	deco->titlebar_height = 20;
	wm_decoration_configure_buttons(deco, "Stick", "Minimize Close");
	struct frame_geom g;
	frame_geometry(deco, &test_style, &g);
	/* FbWinFrame::reconfigureTitlebar: buttons 16 square, a bevel
	 * apart, the label a bevel in from them */
	assert(g.button_size == 16);
	assert(g.label_x == 2 + (16 + 2) + 2);
	assert(g.label_w == 400 - g.label_x - 2 * (16 + 2) - 2);

	test_view.title = NULL;
	struct wlr_buffer *buf = render_label(deco, &test_style, &g);
	assert(buf != NULL);
	wlr_buffer_drop(buf);
	free_test_decoration(deco);
	printf("  PASS: render_label_right_justify\n");
}

/* --- render_border_piece direct tests --- */

static void
test_render_border_piece_basic(void)
{
	struct wm_color color = {128, 128, 128, 255};
	cairo_surface_t *surf = render_border_piece(100, 100, 2, &color, 92, 0, 8, 8);
	assert(surf != NULL);
	printf("  PASS: render_border_piece_basic\n");
}

static void
test_render_border_piece_invalid(void)
{
	struct wm_color color = {128, 128, 128, 255};
	assert(render_border_piece(0, 100, 2, &color, 0, 0, 8, 8) == NULL);
	assert(render_border_piece(100, 0, 2, &color, 0, 0, 8, 8) == NULL);
	assert(render_border_piece(100, 100, 0, &color, 0, 0, 8, 8) == NULL);
	assert(render_border_piece(-1, 100, 2, &color, 0, 0, 8, 8) == NULL);
	printf("  PASS: render_border_piece_invalid\n");
}

/* --- set_shaded with scene tree children --- */

static void
test_set_shaded_with_scene_children(void)
{
	setup();
	setup_view();

	/* Add a child scene tree to simulate the client surface */
	struct wlr_scene_tree child_tree;
	memset(&child_tree, 0, sizeof(child_tree));
	child_tree.node.type = WLR_SCENE_NODE_TREE;
	child_tree.node.enabled = 1;
	wl_list_init(&child_tree.children);
	wl_list_init(&child_tree.node.link);
	wl_list_insert(&test_scene_tree.children, &child_tree.node.link);

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* Shade: non-decoration children should be disabled */
	wm_decoration_set_shaded(deco, true, &test_style);
	assert(child_tree.node.enabled == 0);

	/* Unshade: children should be re-enabled */
	wm_decoration_set_shaded(deco, false, &test_style);
	assert(child_tree.node.enabled == 1);

	wl_list_remove(&child_tree.node.link);
	wm_decoration_destroy(deco);
	printf("  PASS: set_shaded_with_scene_children\n");
}

/* --- ext tab bar bottom placement --- */

static void
test_update_ext_tab_bar_bottom(void)
{
	setup();
	setup_view();
	test_config.tabs_intitlebar = false;
	test_config.tab_width = 25;
	test_config.tab_placement = WM_TAB_BOTTOM_LEFT;

	struct wm_view view2 = {0};
	view2.server = &test_server;
	view2.title = "Tab 2";
	wl_list_init(&view2.tab_link);

	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 2;
	tg.active_view = &test_view;
	tg.server = &test_server;

	setup_view();
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	assert(deco->tab_bar_size != 0);
	assert(deco->tab_bar_buf->node.enabled == 1);

	/* Under the frame: the extents take the tabs (20 and a border) */
	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);
	assert(top == 22);
	assert(bottom == 1 + 6 + 1 + 21);

	test_view.tab_group = NULL;
	wm_decoration_destroy(deco);
	test_config.tabs_intitlebar = true;
	test_config.tab_width = 64;
	test_config.tab_placement = 0;
	printf("  PASS: update_ext_tab_bar_bottom\n");
}

/* --- ext tab bar right placement --- */

static void
test_update_ext_tab_bar_right(void)
{
	setup();
	setup_view();
	test_config.tabs_intitlebar = false;
	test_config.tab_width = 30;
	test_config.tab_placement = WM_TAB_RIGHT_TOP;

	struct wm_view view2 = {0};
	view2.server = &test_server;
	view2.title = "Tab 2";
	wl_list_init(&view2.tab_link);

	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 2;
	tg.active_view = &test_view;
	tg.server = &test_server;

	setup_view();
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	assert(deco->tab_bar_size != 0);
	assert(deco->tab_bar_buf->node.enabled == 1);

	/* Right of the frame: 20 thick and a border */
	int top, bottom, left, right;
	wm_decoration_get_extents(deco, &top, &bottom, &left, &right);
	assert(right == 1 + 21);
	assert(left == 1);

	test_view.tab_group = NULL;
	wm_decoration_destroy(deco);
	test_config.tabs_intitlebar = true;
	test_config.tab_width = 64;
	test_config.tab_placement = 0;
	printf("  PASS: update_ext_tab_bar_right\n");
}

/* --- in-titlebar composite tab label rendering --- */

static void
test_update_intitlebar_tabs_composite(void)
{
	setup();
	setup_view();
	test_config.tabs_intitlebar = true;

	struct wm_view view2 = {0};
	view2.server = &test_server;
	view2.title = "Second Tab";
	wl_list_init(&view2.tab_link);
	struct wm_view view3 = {0};
	view3.server = &test_server;
	view3.title = "Third Tab";
	wl_list_init(&view3.tab_link);

	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 3;
	tg.active_view = &test_view;
	tg.server = &test_server;

	setup_view();
	wl_list_insert(&tg.views, &view3.tab_link);
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* In-titlebar tabs: tab_bar_size should be 0 (no external bar) */
	assert(deco->tab_bar_size == 0);
	/* Titlebar should be enabled with composite label */
	assert(deco->titlebar_tree->node.enabled == 1);
	/* Label buf should have content */
	assert(deco->label_buf != NULL);

	test_view.tab_group = NULL;
	wm_decoration_destroy(deco);
	printf("  PASS: update_intitlebar_tabs_composite\n");
}

/* --- xdg decoration init (error path) --- */

static void
test_xdg_decoration_init_error(void)
{
	setup();
	/* wlr_xdg_decoration_manager_v1_create stub returns NULL */
	wm_xdg_decoration_init(&test_server);
	assert(test_server.xdg_decoration_mgr == NULL);
	printf("  PASS: xdg_decoration_init_error\n");
}

/* --- xdg decoration request_mode handler --- */

static void
test_xdg_decoration_request_mode_handler(void)
{
	struct wlr_xdg_surface base;
	memset(&base, 0, sizeof(base));
	struct wlr_xdg_toplevel toplevel;
	memset(&toplevel, 0, sizeof(toplevel));
	toplevel.base = &base;
	struct wlr_xdg_toplevel_decoration_v1 wlr_deco;
	memset(&wlr_deco, 0, sizeof(wlr_deco));
	wlr_deco.toplevel = &toplevel;

	struct wm_xdg_decoration *deco = calloc(1, sizeof(*deco));
	assert(deco != NULL);
	deco->wlr_decoration = &wlr_deco;
	deco->server = &test_server;
	wl_list_init(&deco->destroy.link);
	wl_list_init(&deco->request_mode.link);
	wl_list_init(&deco->surface_commit.link);

	/* Before the initial commit, the mode can't be sent yet */
	g_deco_set_mode_count = 0;
	handle_xdg_decoration_request_mode(&deco->request_mode, NULL);
	assert(g_deco_set_mode_count == 0);

	/* It goes out with the initial commit's configure */
	base.initialized = true;
	base.initial_commit = true;
	handle_xdg_decoration_surface_commit(&deco->surface_commit, NULL);
	assert(g_deco_set_mode_count == 1);

	/* Later requests are answered directly */
	base.initial_commit = false;
	handle_xdg_decoration_request_mode(&deco->request_mode, NULL);
	assert(g_deco_set_mode_count == 2);

	/* No preference, or a wish for ours: server-side */
	assert(g_deco_last_mode ==
		WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	wlr_deco.requested_mode =
		WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE;
	handle_xdg_decoration_request_mode(&deco->request_mode, NULL);
	assert(g_deco_last_mode ==
		WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);

	/* A window that draws its own (Electron's frameless ones: Discord):
	 * told so, and its window gets none of ours */
	struct wm_view view;
	memset(&view, 0, sizeof(view));
	g_deco_view = &view;
	g_deco_told_view = NULL;
	g_deco_told_count = 0;
	wlr_deco.requested_mode =
		WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE;
	handle_xdg_decoration_request_mode(&deco->request_mode, NULL);
	assert(g_deco_last_mode ==
		WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE);
	assert(g_deco_told_count == 1);
	assert(g_deco_told_view == &view && g_deco_told_client_side);

	/* ...and if it changes its mind, they come back */
	wlr_deco.requested_mode =
		WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE;
	handle_xdg_decoration_request_mode(&deco->request_mode, NULL);
	assert(g_deco_last_mode ==
		WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	assert(g_deco_told_count == 2 && !g_deco_told_client_side);

	/* Nothing before the initial commit */
	g_deco_view = NULL;

	free(deco);
	printf("  PASS: xdg_decoration_request_mode_handler\n");
}

/* --- xdg decoration destroy handler --- */

static void
test_xdg_decoration_destroy_handler(void)
{
	struct wlr_xdg_toplevel_decoration_v1 wlr_deco;
	memset(&wlr_deco, 0, sizeof(wlr_deco));

	struct wm_xdg_decoration *deco = calloc(1, sizeof(*deco));
	assert(deco != NULL);
	deco->wlr_decoration = &wlr_deco;
	deco->server = &test_server;
	/* Must init links so wl_list_remove doesn't crash */
	wl_list_init(&deco->destroy.link);
	wl_list_init(&deco->request_mode.link);
	wl_list_init(&deco->surface_commit.link);

	/* Destroy handler frees deco */
	handle_xdg_decoration_destroy(&deco->destroy, NULL);
	/* deco is now freed — do not access */
	printf("  PASS: xdg_decoration_destroy_handler\n");
}

/* --- ext tab bar auto size from font --- */

static void
test_update_ext_tab_bar_auto_size(void)
{
	setup();
	setup_view();
	test_config.tabs_intitlebar = false;
	test_config.tab_width = 0; /* Fluxbox's 64 */
	test_config.tab_placement = WM_TAB_TOP_LEFT;
	test_style.window_bevel_width = 3;

	struct wm_view view2 = {0};
	view2.server = &test_server;
	view2.title = "Tab 2";
	wl_list_init(&view2.tab_link);

	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 2;
	tg.active_view = &test_view;
	tg.server = &test_server;

	setup_view();
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* 64 long each; as thick as a button (20 - 2 bevels) */
	assert(deco->tab_bar_box.width == 2 * 64 + 2);
	assert(deco->tab_bar_box.height == 14 + 2);

	test_view.tab_group = NULL;
	wm_decoration_destroy(deco);
	test_config.tabs_intitlebar = true;
	test_config.tab_width = 64;
	test_config.tab_placement = 0;
	printf("  PASS: update_ext_tab_bar_auto_size\n");
}

/* --- additional coverage: render_button all types --- */

static void
test_render_button_all_types(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL,
		400, 300);
	enum wm_button_type types[] = { WM_BUTTON_CLOSE, WM_BUTTON_MAXIMIZE,
		WM_BUTTON_ICONIFY, WM_BUTTON_SHADE, WM_BUTTON_STICK,
		WM_BUTTON_MENUICON, WM_BUTTON_LHALF, WM_BUTTON_RHALF };
	for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
		struct wm_decor_button btn = { .type = types[i] };
		struct wlr_buffer *buf = render_button(deco, &test_style, &btn,
			DEFAULT_BUTTON_SIZE);
		assert(buf != NULL);
		wlr_buffer_drop(buf);
	}
	free_test_decoration(deco);
	printf("  PASS: render_button_all_types\n");
}

/* --- additional coverage: tabs sharing the label --- */

static void
test_render_label_left_justify(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL,
		300, 200);
	struct wm_view view2 = {0};
	view2.title = "Second";
	wl_list_init(&view2.tab_link);
	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 2;
	tg.active_view = &test_view;
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	/* Two tabs with a 1 pixel border between: 149 + 1 + 150 */
	test_style.window_label_unfocus_border_width = 1;
	test_style.window_label_focus_border_width = 1;
	struct frame_geom g;
	frame_geometry(deco, &test_style, &g);
	struct wlr_buffer *buf = render_label(deco, &test_style, &g);
	assert(buf != NULL);
	wlr_buffer_drop(buf);
	assert(wm_decoration_tab_at(deco, 1 + 100, 1 + 10) == 0);
	assert(wm_decoration_tab_at(deco, 1 + 200, 1 + 10) == 1);

	test_view.tab_group = NULL;
	free_test_decoration(deco);
	printf("  PASS: render_label_left_justify\n");
}

/* --- additional coverage: decoration with large bevel width --- */

static void
test_update_large_bevel_round_corners(void)
{
	setup();
	setup_view();
	test_style.window_round_corners = WM_CORNER_TOP_LEFT | WM_CORNER_TOP_RIGHT
		| WM_CORNER_BOTTOM_LEFT | WM_CORNER_BOTTOM_RIGHT;
	test_style.window_bevel_width = 10;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* Border frame should use bevel_width as radius */
	assert(deco->border_frame != NULL);
	assert(deco->border_frame->node.enabled == 1);

	wm_decoration_destroy(deco);
	test_style.window_round_corners = 0;
	test_style.window_bevel_width = 0;
	printf("  PASS: update_large_bevel_round_corners\n");
}

/* --- additional coverage: region_at TAB preset --- */

static void
test_region_at_tab_preset(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_TAB, 800, 600);

	/* TAB has titlebar but no handle */
	enum wm_decor_region region = wm_decoration_region_at(deco, 400, 10);
	assert(region == WM_DECOR_REGION_LABEL);

	/* Client area */
	region = wm_decoration_region_at(deco, 400, 300);
	assert(region == WM_DECOR_REGION_CLIENT);

	free_test_decoration(deco);
	printf("  PASS: region_at_tab_preset\n");
}

/* --- additional coverage: decoration set_shaded with BORDER preset (no handle) --- */

static void
test_set_shaded_border_preset(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	/* Switch to BORDER: no titlebar, no handle */
	wm_decoration_set_preset(deco, WM_DECOR_BORDER, &test_style);

	/* Shade: should still work even without handle */
	wm_decoration_set_shaded(deco, true, &test_style);
	assert(deco->shaded == true);

	wm_decoration_set_shaded(deco, false, &test_style);
	assert(deco->shaded == false);

	wm_decoration_destroy(deco);
	printf("  PASS: set_shaded_border_preset\n");
}

/* --- additional coverage: decoration update resizes content_area --- */

static void
test_decoration_update_content_resize(void)
{
	setup();
	setup_view();
	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->content_width == 800);

	/* Directly set new content dimensions (as the compositor does
	 * when handling a configure ack) and trigger re-layout */
	deco->content_width = 1024;
	deco->content_height = 768;
	wm_decoration_update(deco, &test_style);

	/* Verify layout preserved the new dimensions */
	assert(deco->content_width == 1024);
	assert(deco->content_height == 768);

	wm_decoration_destroy(deco);
	printf("  PASS: decoration_update_content_resize\n");
}

/* --- additional coverage: render_button zero size --- */

static void
test_render_button_zero_size(void)
{
	setup();
	struct wm_decoration *deco = make_test_decoration(WM_DECOR_NORMAL,
		400, 300);
	struct wm_decor_button btn = { .type = WM_BUTTON_CLOSE };
	struct wlr_buffer *buf = render_button(deco, &test_style, &btn, 1);
	if (buf)
		wlr_buffer_drop(buf);
	free_test_decoration(deco);
	printf("  PASS: render_button_zero_size\n");
}

/* --- additional coverage: ext tab bar with vertical and bottom placements --- */

static void
test_update_ext_tab_bar_right_content_area(void)
{
	setup();
	setup_view();
	test_config.tabs_intitlebar = false;
	test_config.tab_width = 30;
	test_config.tab_placement = WM_TAB_RIGHT;

	struct wm_view view2 = {0};
	view2.server = &test_server;
	view2.title = "Tab 2";
	wl_list_init(&view2.tab_link);

	struct wm_tab_group tg;
	wl_list_init(&tg.views);
	tg.count = 2;
	tg.active_view = &test_view;
	tg.server = &test_server;

	setup_view();
	wl_list_insert(&tg.views, &view2.tab_link);
	wl_list_insert(&tg.views, &test_view.tab_link);
	test_view.tab_group = &tg;

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);

	assert(deco->tab_bar_size != 0);
	/* Content area x stays at bw since the tabs are on the right */
	assert(deco->content_area.x == 1);

	test_view.tab_group = NULL;
	wm_decoration_destroy(deco);
	test_config.tabs_intitlebar = true;
	test_config.tab_width = 64;
	test_config.tab_placement = 0;
	printf("  PASS: update_ext_tab_bar_right_content_area\n");
}

/* --- additional coverage: focused/unfocused button rendering --- */

static void
test_decoration_unfocused_buttons(void)
{
	setup();
	setup_view();
	test_config.titlebar_left = "Stick";
	test_config.titlebar_right = "Close";

	struct wm_decoration *deco = wm_decoration_create(&test_view,
		&test_style);
	assert(deco != NULL);
	assert(deco->focused == true);
	assert(deco->buttons_left_count == 1);
	assert(deco->buttons_right_count == 1);

	/* Unfocus: should re-render with unfocused style */
	wm_decoration_set_focused(deco, false, &test_style);
	assert(deco->focused == false);
	assert(deco->buttons_left_count == 1);
	assert(deco->buttons_right_count == 1);

	wm_decoration_destroy(deco);
	test_config.titlebar_left = NULL;
	test_config.titlebar_right = NULL;
	printf("  PASS: decoration_unfocused_buttons\n");
}

/* ===================== Main ===================== */

int
main(void)
{
	printf("test_decoration_logic:\n");

	/* parse_button_type */
	test_parse_button_type_close();
	test_parse_button_type_maximize();
	test_parse_button_type_minimize();
	test_parse_button_type_shade();
	test_parse_button_type_stick();
	test_parse_button_type_case_insensitive();
	test_parse_button_type_unknown();

	/* parse_button_layout */
	test_parse_button_layout_single();
	test_parse_button_layout_multiple();
	test_parse_button_layout_empty();
	test_parse_button_layout_null();
	test_parse_button_layout_invalid_tokens();
	test_parse_button_layout_mixed_valid_invalid();

	/* configure_buttons */
	test_configure_buttons();
	test_configure_buttons_fixed_size_and_motif();
	test_view_is_fixed_size();
	test_configure_buttons_null();

	/* button_at */
	test_button_at_hit();
	test_button_at_miss();
	test_button_at_right_button();
	test_button_at_null();

	/* region_at */
	test_region_at_titlebar();
	test_region_at_grip_margin();
	test_tab_padding();
	test_tooltip_at_label();
	test_region_at_border_top();
	test_region_at_border_bottom();
	test_region_at_border_left();
	test_region_at_border_right();
	test_region_at_handle();
	test_region_at_grip_left();
	test_region_at_grip_right();
	test_region_at_client();
	test_region_at_outside();
	test_region_at_null();

	/* Preset-dependent regions */
	test_region_at_no_handle_tiny();
	test_region_at_no_titlebar_border();

	/* get_extents */
	test_get_extents_normal();
	test_get_extents_none();
	test_get_extents_border();
	test_get_extents_tab();
	test_get_extents_tiny();
	test_get_extents_tool();
	test_get_extents_null();

	/* Style helpers */
	test_style_titlebar_height_default();
	test_style_titlebar_height_explicit();
	test_style_handle_height_default();
	test_style_border_width_default();

	/* Misc */
	test_color_to_float4();

	/* tab_at */
	test_tab_at_no_group();
	test_tab_at_outside_titlebar();
	test_tab_at_null();
	test_tab_at_multiple_intitlebar();
	test_tab_at_no_titlebar_preset();

	/* tab_at (external tab bar) */
	test_tab_at_external_horizontal();
	test_tab_at_external_vertical();

	/* get_extents (external tab bar) */
	test_get_extents_ext_tab_bar_top();
	test_get_extents_ext_tab_bar_left();
	test_get_extents_ext_tab_bar_right();
	test_get_extents_ext_tab_bar_bottom();
	test_get_extents_null_params();

	/* configure_buttons additional */
	test_configure_buttons_replace();
	test_configure_buttons_empty();

	/* region_at additional */
	test_region_at_button();
	test_region_at_none_preset();

	/* Style helpers additional */
	test_style_titlebar_height_fallback();
	test_style_handle_height_explicit();
	test_style_border_width_zero();
	test_style_border_width_explicit();

	/* create / destroy */
	test_decoration_create_and_destroy();
	test_decoration_destroy_null();

	/* update */
	test_decoration_update_null_decoration();
	test_decoration_update_null_style();
	test_decoration_update_recalculates_dimensions();

	/* set_focused */
	test_set_focused_changes_state();
	test_set_focused_noop_same_state();
	test_set_focused_null();

	/* set_shaded */
	test_set_shaded_saves_geometry();
	test_set_shaded_unshade_restores();
	test_set_shaded_noop_same_state();
	test_set_shaded_null();

	/* set_preset */
	test_set_preset_transitions();
	test_set_preset_noop_same();
	test_set_preset_null();

	/* region_at: TOOL preset and external tab bar */
	test_region_at_tool_has_titlebar();
	test_region_at_external_tab_bar();

	/* button_at: edge boundary and multiple buttons */
	test_button_at_edge_boundary();
	test_button_at_multiple_buttons();

	/* get_extents: edge cases */
	test_get_extents_zero_border();
	test_get_extents_large_border();

	/* region_at: zero border */
	test_region_at_zero_border();

	/* create with custom config buttons */
	test_decoration_create_custom_buttons();

	/* pixel_buffer */
	test_pixel_buffer_write_rejected();
	test_wlr_buffer_from_cairo_null();

	/* layout_and_render dimension paths via update */
	test_update_normal_content_area();
	test_update_tab_preset_content_area();
	test_update_none_preset_disables_elements();
	test_update_border_preset_no_titlebar_no_handle();
	test_update_tiny_preset_has_titlebar_no_handle();
	test_update_normal_border_positions();
	test_update_normal_border_sizes();

	/* create with custom button configs */
	test_create_all_buttons_left();
	test_create_no_config();

	/* shade/unshade full cycle */
	test_shade_unshade_full_cycle_geometry();
	test_shade_double_shade_noop();

	/* round corners and tab bar */
	test_update_round_corners_border_frame();
	test_update_no_round_corners_rect_borders();
	test_update_ext_tab_bar_top_content_area();
	test_update_ext_tab_bar_left_content_area();

	/* focus border rendering paths */
	test_update_focus_border_enabled();
	test_update_focus_border_disabled_unfocused();
	test_update_focus_border_disabled_zero_width();

	/* style change + positions */
	test_update_style_change_dimensions();
	test_update_normal_handle_grip_positions();
	test_update_titlebar_tree_position();

	/* render_button / render_label direct */
	test_render_button_fallback_bg();
	test_render_button_small_glyph();
	test_render_label_center_justify();
	test_render_label_right_justify();

	/* render_border_piece direct */
	test_render_border_piece_basic();
	test_render_border_piece_invalid();

	/* shade with scene children */
	test_set_shaded_with_scene_children();

	/* ext tab bar bottom/right placements */
	test_update_ext_tab_bar_bottom();
	test_update_ext_tab_bar_right();

	/* in-titlebar composite tab rendering */
	test_update_intitlebar_tabs_composite();

	/* ext tab bar auto-size from font */
	test_update_ext_tab_bar_auto_size();

	/* xdg decoration protocol */
	test_xdg_decoration_init_error();
	test_xdg_decoration_request_mode_handler();
	test_xdg_decoration_destroy_handler();

	/* additional coverage: render functions */
	test_render_button_all_types();
	test_render_label_left_justify();
	test_render_button_zero_size();

	/* additional coverage: layout and presets */
	test_update_large_bevel_round_corners();
	test_region_at_tab_preset();
	test_set_shaded_border_preset();
	test_decoration_update_content_resize();
	test_update_ext_tab_bar_right_content_area();
	test_decoration_unfocused_buttons();

	printf("All decoration logic tests passed.\n");
	return 0;
}
