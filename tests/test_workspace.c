/*
 * test_workspace.c - Unit tests for workspace management logic
 *
 * Includes workspace.c directly with stub implementations to avoid
 * needing wlroots/wayland libraries at link time.
 */

#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

/* --- Block real headers via their include guards --- */
#define WAYLAND_SERVER_CORE_H
#define WAYLAND_SERVER_H
#define WAYLAND_UTIL_H
#define WLR_UTIL_LOG_H
#define WLR_TYPES_WLR_SCENE_H
#define WLR_TYPES_WLR_OUTPUT_LAYOUT_H
#define WLR_TYPES_WLR_XDG_SHELL_H
#define WM_TABGROUP_H
#define WM_CONFIG_H
#define WM_WALLPAPER_H
#define WM_IPC_H
#define WM_OUTPUT_H
#define WM_SERVER_H
#define WM_TOOLBAR_H
#define WM_EXT_WORKSPACE_H
#define WM_VIEW_H
#define WM_VIEW_FOCUS_H
#define WM_WORKSPACE_H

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

struct wlr_scene_node {
	int enabled;
	int x, y;
	void *data;
	struct wlr_scene_tree *parent;
	struct wl_list link;
};

struct wlr_scene_tree {
	struct wlr_scene_node node;
	struct wl_list children;
};

struct wlr_output_layout {
	int dummy;
};

struct wlr_output {
	char *name;
};

struct wlr_box {
	int x, y, width, height;
};

struct wlr_surface {
	int dummy;
};

struct wlr_xdg_surface {
	struct wlr_surface *surface;
};

struct wlr_xdg_toplevel {
	struct wlr_xdg_surface *base;
};

/* wlr_log no-op */
#define wlr_log(verb, fmt, ...) ((void)0)
#define WLR_ERROR 1
#define WLR_DEBUG 7

/* --- Stub wm types (workspace.c dependencies) --- */

#include "../src/view_layer.h"

enum wm_workspace_mode {
	WM_WORKSPACE_GLOBAL = 0,
	WM_WORKSPACE_PER_OUTPUT,
};

enum wm_workspace_transition {
	WM_TRANSITION_NONE = 0,
	WM_TRANSITION_FADE,
	WM_TRANSITION_SLIDE,
};

struct wm_config {
	int workspace_count;
	char **workspace_names;
	int workspace_name_count;
	bool workspace_warping;
	enum wm_workspace_mode workspace_mode;
	enum wm_workspace_transition workspace_transition;
	int workspace_transition_duration_ms;
};

/* IPC event types */
enum wm_ipc_event {
	WM_IPC_EVENT_WORKSPACE = (1 << 4),
};

struct wm_ipc_server {
	int dummy;
};

struct wm_toolbar {
	int dummy;
};

struct wm_style {
	int dummy;
};

struct wm_decoration {
	struct wlr_scene_tree *tree;
};

struct wm_animation {
	int dummy;
};

struct wm_tab_group {
	struct wl_list views;
	struct wm_view *active_view;
	int count;
};

struct wm_rules {
	int dummy;
};

/* Workspace struct (from workspace.h, blocked) */
struct wm_workspace {
	struct wl_list link;
	struct wm_server *server;
	struct wlr_scene_tree *layer_trees[4];
	struct wlr_scene_tree *fullscreen_tree;
	struct wlr_scene_tree *tree;
	char *name;
	int index;
};

/* Workspace transition state */
struct wm_ws_transition {
	struct wm_server *server;
	struct wl_event_source *timer;
	struct wm_workspace *old_ws;
	struct wm_workspace *new_ws;
	int direction;
	int output_width;
	int duration_ms;
	int elapsed_ms;
};

#define WM_DEFAULT_WORKSPACE_COUNT 4

/* Output struct */
struct wm_output {
	struct wl_list link;
	struct wm_server *server;
	struct wlr_output *wlr_output;
	void *scene_output;
	struct wlr_box full_area;
	struct wlr_box usable_area;
	struct wm_workspace *active_workspace;
};

/* View struct (minimal fields workspace.c accesses) */
struct wm_view {
	struct wl_list link;
	struct wm_server *server;
	bool urgent;
	struct wlr_xdg_toplevel *xdg_toplevel;
	struct wlr_scene_tree *scene_tree;
	uint32_t id;
	int x, y;
	struct wm_workspace *workspace;
	bool sticky;
	int layer;
	struct wm_tab_group *tab_group;
	struct wl_list tab_link;
	struct wm_decoration *decoration;
	struct wm_animation *animation;
	bool mapped, docked, minimized;
};

/* Server struct (minimal fields workspace.c accesses) */
struct wm_server {
	struct wl_list workspaces;
	struct wm_workspace *current_workspace;
	int former_workspace;
	int workspace_count;
	struct wm_config *config;
	struct wm_toolbar *toolbar;
	struct wm_ipc_server ipc;
	struct wl_list views;
	struct wm_view *focused_view;
	struct wlr_output_layout *output_layout;
	struct wl_list outputs;
	struct wlr_scene_tree *view_layer_normal;
	struct wlr_scene_tree *layer_overlay;
	struct wlr_scene_tree *sticky_tree;
	struct wm_style *style;
	void *seat;
	struct wm_ws_transition *ws_transition;
	struct wl_event_loop *wl_event_loop;
	struct wm_wallpaper *wallpaper;
};

/* --- Tracking globals --- */

static int g_toolbar_ws_update_count;
static int g_toolbar_iconbar_update_count;
static int g_ipc_broadcast_count;
static int g_focus_view_count;
static int g_unfocus_count;
static struct wm_view *g_last_focused_view;
static struct wm_output *g_mock_focused_output;

/* --- Scene tree pool for wlr_scene_tree_create --- */

#define MAX_SCENE_TREES 128
static struct wlr_scene_tree g_scene_tree_pool[MAX_SCENE_TREES];
static int g_scene_tree_next;

/* --- Stub wlr functions --- */

static struct wlr_scene_tree *
wlr_scene_tree_create(struct wlr_scene_tree *parent)
{
	if (g_scene_tree_next >= MAX_SCENE_TREES)
		return NULL;
	struct wlr_scene_tree *t = &g_scene_tree_pool[g_scene_tree_next++];
	memset(t, 0, sizeof(*t));
	wl_list_init(&t->children);
	t->node.parent = parent;
	if (parent && parent->children.next)
		wl_list_insert(parent->children.prev, &t->node.link);
	return t;
}

static void
wlr_scene_node_set_position(struct wlr_scene_node *node, int x, int y)
{
	if (node) {
		node->x = x;
		node->y = y;
	}
}

struct wl_event_loop { int dummy; };
struct wl_event_source { int dummy; };

static struct wl_event_source g_stub_event_source;

static struct wl_event_source *
wl_event_loop_add_timer(struct wl_event_loop *loop,
	int (*callback)(void *), void *data)
{
	(void)loop;
	(void)callback;
	(void)data;
	return &g_stub_event_source;
}

static int
wl_event_source_timer_update(struct wl_event_source *source, int ms)
{
	(void)source;
	(void)ms;
	return 0;
}

static void
wl_event_source_remove(struct wl_event_source *source)
{
	(void)source;
}

static void
wlr_output_layout_get_box(struct wlr_output_layout *layout,
	struct wlr_output *output, struct wlr_box *box)
{
	(void)layout;
	(void)output;
	box->x = 0;
	box->y = 0;
	box->width = 1920;
	box->height = 1080;
}

static void
wlr_scene_node_set_enabled(struct wlr_scene_node *node, bool enabled)
{
	if (node)
		node->enabled = enabled ? 1 : 0;
}

static void
wlr_scene_node_raise_to_top(struct wlr_scene_node *node)
{
	(void)node;
}

static void
wlr_scene_node_destroy(struct wlr_scene_node *node)
{
	(void)node;
}

static void
wlr_scene_node_reparent(struct wlr_scene_node *node,
	struct wlr_scene_tree *new_parent)
{
	if (node->parent == new_parent)
		return;
	if (node->link.next)
		wl_list_remove(&node->link);
	node->parent = new_parent;
	wl_list_insert(new_parent->children.prev, &node->link);
}

/* As view_focus.c's */
static void
wm_view_rehome(struct wm_view *view)
{
	wlr_scene_node_reparent(&view->scene_tree->node, view->sticky ?
		view->server->sticky_tree :
		view->workspace->layer_trees[view->layer]);
}

static void wm_view_rehome_sticky(struct wm_server *server) { (void)server; }

static struct wlr_scene_tree *
get_layer_tree(struct wm_server *server, enum wm_view_layer layer)
{
	(void)layer;
	return server->view_layer_normal;
}

static struct wlr_output *
wlr_output_layout_output_at(struct wlr_output_layout *layout,
	double x, double y)
{
	(void)layout;
	(void)x;
	(void)y;
	return NULL; /* Views won't have a resolved output in tests */
}

/* --- Stub wm functions --- */

static void
wm_ipc_broadcast_event(struct wm_ipc_server *ipc, uint32_t event,
	const char *buf)
{
	(void)ipc;
	(void)event;
	(void)buf;
	g_ipc_broadcast_count++;
}

static int g_ext_ws_schedule_count;
static void
wm_ext_workspace_schedule(struct wm_server *server)
{
	(void)server;
	g_ext_ws_schedule_count++;
}

static void
wm_toolbar_update_workspace(struct wm_toolbar *toolbar)
{
	(void)toolbar;
	g_toolbar_ws_update_count++;
}

static void
wm_toolbar_update_iconbar(struct wm_toolbar *toolbar)
{
	(void)toolbar;
	g_toolbar_iconbar_update_count++;
}

static void
wm_focus_view(struct wm_view *view, struct wlr_surface *surface)
{
	(void)surface;
	g_last_focused_view = view;
	g_focus_view_count++;
}

static int g_change_workspace_events;

static void
wm_unfocus_current(struct wm_server *server)
{
	(void)server;
	g_unfocus_count++;
}

/* Mirrors view_focus.c: most recent visible view on the active workspace */
struct wm_workspace *wm_workspace_get_active(struct wm_server *server);
static void
wm_focus_fallback(struct wm_server *server, struct wm_view *except)
{
	struct wm_workspace *ws = wm_workspace_get_active(server);
	struct wm_view *v;
	wl_list_for_each(v, &server->views, link) {
		if (v == except || !v->scene_tree->node.enabled)
			continue;
		if (v->workspace != ws && !v->sticky)
			continue;
		wm_focus_view(v, NULL);
		return;
	}
	wm_unfocus_current(server);
}

static struct wm_output *
wm_server_get_focused_output(struct wm_server *server)
{
	(void)server;
	return g_mock_focused_output;
}

struct wm_wallpaper { int dummy; };

static void
wm_wallpaper_switch(struct wm_wallpaper *wp, int index)
{
	(void)wp;
	(void)index;
}

static struct wm_output *
wm_output_from_wlr(struct wm_server *server, struct wlr_output *wlr_output)
{
	(void)server;
	(void)wlr_output;
	return NULL;
}

/* --- Forward declarations for functions defined later in workspace.c --- */
struct wm_workspace *wm_workspace_get(struct wm_server *server, int index);
struct wm_workspace *wm_workspace_get_active(struct wm_server *server);
void wm_view_set_sticky(struct wm_view *view, bool sticky);
void wm_workspace_switch(struct wm_server *server, int index);
void wm_view_move_to_workspace(struct wm_view *view,
	struct wm_workspace *workspace);

/* --- Stubs for util.h functions --- */

void wm_spawn_command(const char *cmd) { (void)cmd; }

void wm_json_escape(char *dst, size_t dst_size, const char *src)
{
	if (!src) {
		if (dst_size > 0) dst[0] = '\0';
		return;
	}
	size_t j = 0;
	for (size_t i = 0; src[i] && j + 6 < dst_size; i++) {
		unsigned char c = (unsigned char)src[i];
		if (c == '"' || c == '\\') {
			dst[j++] = '\\';
			dst[j++] = c;
		} else if (c < 0x20) {
			continue;
		} else {
			dst[j++] = c;
		}
	}
	dst[j] = '\0';
}

/* --- Include workspace source directly --- */

/* view.c backend accessors (xdg-only stand-ins) */
#define VIEW_STUB_SURFACE
#include "view_backend_stubs.c"

#include "workspace.c"

static int g_rebase_count;
void wm_cursor_rebase(struct wm_server *s) { (void)s; g_rebase_count++; }

void
wm_cursor_run_event(struct wm_server *server, uint32_t context, int event,
	struct wm_view *view)
{
	(void)server; (void)view;
	if (context == WM_MOUSE_CTX_DESKTOP && event == WM_MOUSE_FOCUS_IN)
		g_change_workspace_events++;
}

/* --- Test helpers --- */

static struct wm_server test_server;
static struct wm_config test_config;
static struct wm_toolbar test_toolbar;
static struct wlr_output_layout test_output_layout;
static struct wlr_scene_tree test_normal_tree;
static struct wlr_scene_tree test_overlay_tree;
static struct wlr_scene_tree test_sticky_tree_init;

/* Mock views for workspace switch tests */
#define MAX_TEST_VIEWS 8
static struct wm_view test_views[MAX_TEST_VIEWS];
static struct wlr_scene_tree test_view_trees[MAX_TEST_VIEWS];
static struct wlr_xdg_toplevel test_toplevels[MAX_TEST_VIEWS];
static struct wlr_xdg_surface test_xdg_surfaces[MAX_TEST_VIEWS];
static struct wlr_surface test_surfaces[MAX_TEST_VIEWS];

/* Mock output for per-output tests */
static struct wm_output test_output;
static struct wlr_output test_wlr_output;

static void
reset_globals(void)
{
	g_change_workspace_events = 0;
	g_toolbar_ws_update_count = 0;
	g_toolbar_iconbar_update_count = 0;
	g_ipc_broadcast_count = 0;
	g_focus_view_count = 0;
	g_unfocus_count = 0;
	g_last_focused_view = NULL;
	g_mock_focused_output = NULL;
	g_scene_tree_next = 0;
}

static void
init_test_server(int ws_count, enum wm_workspace_mode mode)
{
	reset_globals();
	memset(&test_server, 0, sizeof(test_server));
	memset(&test_config, 0, sizeof(test_config));
	memset(&test_toolbar, 0, sizeof(test_toolbar));
	memset(&test_normal_tree, 0, sizeof(test_normal_tree));

	test_config.workspace_mode = mode;
	test_config.workspace_name_count = 0;
	test_config.workspace_names = NULL;

	test_server.config = &test_config;
	test_server.toolbar = &test_toolbar;
	test_server.output_layout = &test_output_layout;
	test_server.view_layer_normal = &test_normal_tree;
	test_server.layer_overlay = &test_overlay_tree;
	test_server.focused_view = NULL;
	wl_list_init(&test_server.views);
	wl_list_init(&test_server.outputs);

	wm_workspaces_init(&test_server, ws_count);
}

static void
cleanup_test_server(void)
{
	wm_workspaces_finish(&test_server);
}

/* Create a mock view on a given workspace */
static void
setup_mock_view(int idx, struct wm_workspace *ws)
{
	assert(idx < MAX_TEST_VIEWS);
	memset(&test_views[idx], 0, sizeof(test_views[idx]));
	memset(&test_view_trees[idx], 0, sizeof(test_view_trees[idx]));

	test_surfaces[idx].dummy = 0;
	test_xdg_surfaces[idx].surface = &test_surfaces[idx];
	test_toplevels[idx].base = &test_xdg_surfaces[idx];

	test_view_trees[idx].node.enabled = 1;
	test_views[idx].server = &test_server;
	test_views[idx].xdg_toplevel = &test_toplevels[idx];
	test_views[idx].scene_tree = &test_view_trees[idx];
	test_views[idx].workspace = ws;
	test_views[idx].id = idx + 1;
	test_views[idx].mapped = true;
	test_views[idx].layer = WM_LAYER_NORMAL;
	test_views[idx].x = 100;
	test_views[idx].y = 100;

	wl_list_insert(test_server.views.prev, &test_views[idx].link);
}

/* ===== wm_json_escape tests ===== */

static void
test_wm_json_escape_normal(void)
{
	char buf[64];
	wm_json_escape(buf, sizeof(buf), "hello world");
	assert(strcmp(buf, "hello world") == 0);
	printf("  PASS: wm_json_escape_normal\n");
}

static void
test_wm_json_escape_quotes(void)
{
	char buf[64];
	wm_json_escape(buf, sizeof(buf), "say \"hello\"");
	assert(strcmp(buf, "say \\\"hello\\\"") == 0);
	printf("  PASS: wm_json_escape_quotes\n");
}

static void
test_wm_json_escape_backslash(void)
{
	char buf[64];
	wm_json_escape(buf, sizeof(buf), "path\\to\\file");
	assert(strcmp(buf, "path\\\\to\\\\file") == 0);
	printf("  PASS: wm_json_escape_backslash\n");
}

static void
test_wm_json_escape_control_chars(void)
{
	char buf[64];
	wm_json_escape(buf, sizeof(buf), "line1\nline2\ttab");
	/* Control chars (< 0x20) are skipped */
	assert(strcmp(buf, "line1line2tab") == 0);
	printf("  PASS: wm_json_escape_control_chars\n");
}

static void
test_wm_json_escape_null(void)
{
	char buf[64];
	buf[0] = 'x';
	wm_json_escape(buf, sizeof(buf), NULL);
	assert(buf[0] == '\0');
	printf("  PASS: wm_json_escape_null\n");
}

static void
test_wm_json_escape_empty(void)
{
	char buf[64];
	wm_json_escape(buf, sizeof(buf), "");
	assert(buf[0] == '\0');
	printf("  PASS: wm_json_escape_empty\n");
}

static void
test_wm_json_escape_mixed(void)
{
	char buf[64];
	wm_json_escape(buf, sizeof(buf), "a\"b\\c\nd");
	/* quote escaped, backslash escaped, newline skipped */
	assert(strcmp(buf, "a\\\"b\\\\cd") == 0);
	printf("  PASS: wm_json_escape_mixed\n");
}

/* ===== wm_workspace_get tests ===== */

static void
test_workspace_get_valid(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	assert(ws0 != NULL);
	assert(ws0->index == 0);

	struct wm_workspace *ws3 = wm_workspace_get(&test_server, 3);
	assert(ws3 != NULL);
	assert(ws3->index == 3);

	cleanup_test_server();
	printf("  PASS: workspace_get_valid\n");
}

static void
test_workspace_get_invalid(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws = wm_workspace_get(&test_server, 10);
	assert(ws == NULL);

	ws = wm_workspace_get(&test_server, -1);
	assert(ws == NULL);

	cleanup_test_server();
	printf("  PASS: workspace_get_invalid\n");
}

/* ===== wm_workspace_get_active tests ===== */

static void
test_workspace_get_active_global(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* In global mode, get_active returns current_workspace */
	struct wm_workspace *active = wm_workspace_get_active(&test_server);
	assert(active == test_server.current_workspace);
	assert(active->index == 0);

	/* Switch to workspace 2 and verify */
	test_server.current_workspace = wm_workspace_get(&test_server, 2);
	active = wm_workspace_get_active(&test_server);
	assert(active->index == 2);

	cleanup_test_server();
	printf("  PASS: workspace_get_active_global\n");
}

static void
test_workspace_get_active_per_output(void)
{
	init_test_server(4, WM_WORKSPACE_PER_OUTPUT);

	/* Set up a mock focused output */
	memset(&test_output, 0, sizeof(test_output));
	test_output.active_workspace = wm_workspace_get(&test_server, 2);
	g_mock_focused_output = &test_output;

	struct wm_workspace *active = wm_workspace_get_active(&test_server);
	assert(active != NULL);
	assert(active->index == 2);

	/* Without focused output, falls back to current_workspace */
	g_mock_focused_output = NULL;
	active = wm_workspace_get_active(&test_server);
	assert(active == test_server.current_workspace);
	assert(active->index == 0);

	cleanup_test_server();
	printf("  PASS: workspace_get_active_per_output\n");
}

/* ===== wm_workspace_set_name tests ===== */

static void
test_workspace_set_name(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	wm_workspace_set_name(&test_server, "My Desktop");
	assert(strcmp(test_server.current_workspace->name, "My Desktop") == 0);
	assert(g_toolbar_ws_update_count == 1);

	cleanup_test_server();
	printf("  PASS: workspace_set_name\n");
}

static void
test_workspace_set_name_null(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);
	const char *old_name = test_server.current_workspace->name;

	wm_workspace_set_name(&test_server, NULL);
	/* Should be a no-op, name unchanged */
	assert(test_server.current_workspace->name == old_name);

	cleanup_test_server();
	printf("  PASS: workspace_set_name_null\n");
}

/* ===== Switch next/prev (wrapping) tests ===== */

static void
test_workspace_switch_next_wrap(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Move to last workspace */
	wm_workspace_switch(&test_server, 3);
	assert(test_server.current_workspace->index == 3);

	/* switch_next from last should wrap to 0 */
	wm_workspace_switch_next(&test_server);
	assert(test_server.current_workspace->index == 0);

	cleanup_test_server();
	printf("  PASS: workspace_switch_next_wrap\n");
}

static void
test_workspace_switch_prev_wrap(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* At workspace 0 */
	assert(test_server.current_workspace->index == 0);

	/* switch_prev from first should wrap to last */
	wm_workspace_switch_prev(&test_server);
	assert(test_server.current_workspace->index == 3);

	cleanup_test_server();
	printf("  PASS: workspace_switch_prev_wrap\n");
}

static void
test_workspace_switch_next_sequential(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Sequential next from 0 */
	wm_workspace_switch_next(&test_server);
	assert(test_server.current_workspace->index == 1);
	wm_workspace_switch_next(&test_server);
	assert(test_server.current_workspace->index == 2);

	cleanup_test_server();
	printf("  PASS: workspace_switch_next_sequential\n");
}

/* ===== Switch right/left (clamping, no wrap) tests ===== */

static void
test_workspace_switch_right_clamp(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Move to last workspace */
	wm_workspace_switch(&test_server, 3);
	assert(test_server.current_workspace->index == 3);

	/* switch_right at boundary should not wrap */
	wm_workspace_switch_right(&test_server);
	assert(test_server.current_workspace->index == 3);

	cleanup_test_server();
	printf("  PASS: workspace_switch_right_clamp\n");
}

static void
test_workspace_switch_left_clamp(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* At workspace 0 */
	assert(test_server.current_workspace->index == 0);

	/* switch_left at boundary should not wrap */
	wm_workspace_switch_left(&test_server);
	assert(test_server.current_workspace->index == 0);

	cleanup_test_server();
	printf("  PASS: workspace_switch_left_clamp\n");
}

static void
test_workspace_switch_right_normal(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* switch_right from 0 -> 1 */
	wm_workspace_switch_right(&test_server);
	assert(test_server.current_workspace->index == 1);

	cleanup_test_server();
	printf("  PASS: workspace_switch_right_normal\n");
}

/* ===== wm_workspace_add/remove tests ===== */

static void
test_workspace_add(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);
	assert(test_server.workspace_count == 4);

	wm_workspace_add(&test_server);
	assert(test_server.workspace_count == 5);

	struct wm_workspace *ws4 = wm_workspace_get(&test_server, 4);
	assert(ws4 != NULL);
	assert(ws4->index == 4);
	assert(strstr(ws4->name, "Workspace 5") != NULL);

	cleanup_test_server();
	printf("  PASS: workspace_add\n");
}

static void
test_workspace_remove_last(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);
	assert(test_server.workspace_count == 4);

	wm_workspace_remove_last(&test_server);
	assert(test_server.workspace_count == 3);

	/* Workspace 3 should no longer exist */
	struct wm_workspace *ws3 = wm_workspace_get(&test_server, 3);
	assert(ws3 == NULL);

	cleanup_test_server();
	printf("  PASS: workspace_remove_last\n");
}

static void
test_workspace_remove_last_refuses_single(void)
{
	init_test_server(1, WM_WORKSPACE_GLOBAL);
	assert(test_server.workspace_count == 1);

	wm_workspace_remove_last(&test_server);
	/* Should refuse to remove last workspace */
	assert(test_server.workspace_count == 1);

	cleanup_test_server();
	printf("  PASS: workspace_remove_last_refuses_single\n");
}

/* ===== Workspace switch with views ===== */

static void
test_workspace_switch_focuses_view(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Put a view on workspace 1 */
	struct wm_workspace *ws1 = wm_workspace_get(&test_server, 1);
	setup_mock_view(0, ws1);

	/* Switch to workspace 1 — should focus the view */
	reset_globals();
	wm_workspace_switch(&test_server, 1);
	assert(test_server.current_workspace->index == 1);
	assert(g_focus_view_count == 1);
	assert(g_last_focused_view == &test_views[0]);

	/* Clean up view from list */
	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: workspace_switch_focuses_view\n");
}

static void
test_workspace_switch_empty_unfocuses(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* No views on workspace 2 */
	reset_globals();
	wm_workspace_switch(&test_server, 2);
	assert(test_server.current_workspace->index == 2);
	assert(g_unfocus_count == 1);
	/* The keys file's ChangeWorkspace, once */
	assert(g_change_workspace_events == 1);
	/* Not for the workspace it's on */
	wm_workspace_switch(&test_server, 2);
	assert(g_change_workspace_events == 1);

	cleanup_test_server();
	printf("  PASS: workspace_switch_empty_unfocuses\n");
}

/* ===== Default workspace names ===== */

static void
test_workspace_default_names(void)
{
	init_test_server(3, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	struct wm_workspace *ws1 = wm_workspace_get(&test_server, 1);
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);

	assert(strcmp(ws0->name, "Workspace 1") == 0);
	assert(strcmp(ws1->name, "Workspace 2") == 0);
	assert(strcmp(ws2->name, "Workspace 3") == 0);

	cleanup_test_server();
	printf("  PASS: workspace_default_names\n");
}

/* ===== wm_view_move_to_workspace tests ===== */

static void
test_view_move_to_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	setup_mock_view(0, ws0);

	reset_globals();
	wm_view_move_to_workspace(&test_views[0], ws2);

	assert(test_views[0].workspace == ws2);
	assert(g_toolbar_iconbar_update_count == 1);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_move_to_workspace\n");
}

static void
test_view_move_to_same_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);

	reset_globals();
	wm_view_move_to_workspace(&test_views[0], ws0);

	/* Should be a no-op when moving to the same workspace */
	assert(test_views[0].workspace == ws0);
	assert(g_toolbar_iconbar_update_count == 0);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_move_to_same_workspace\n");
}

/* ===== wm_view_send_to_workspace tests ===== */

static void
test_view_send_to_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_send_to_workspace(&test_server, test_server.focused_view, 2);

	/* View should have moved to workspace 2 */
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	assert(test_views[0].workspace == ws2);
	/* Since we're still on ws0 and the view moved away, unfocus is called */
	assert(g_unfocus_count == 1);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_send_to_workspace\n");
}

static void
test_view_send_to_workspace_no_focused_view(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	test_server.focused_view = NULL;

	reset_globals();
	wm_view_send_to_workspace(&test_server, test_server.focused_view, 2);

	/* Should be a no-op */
	assert(g_toolbar_iconbar_update_count == 0);

	cleanup_test_server();
	printf("  PASS: view_send_to_workspace_no_focused_view\n");
}

static void
test_view_send_to_same_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_server.focused_view = &test_views[0];

	reset_globals();
	/* Send to workspace 0, same as current */
	wm_view_send_to_workspace(&test_server, test_server.focused_view, 0);

	/* Should be a no-op */
	assert(test_views[0].workspace == ws0);
	assert(g_toolbar_iconbar_update_count == 0);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_send_to_same_workspace\n");
}

static void
test_view_send_to_invalid_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_send_to_workspace(&test_server, test_server.focused_view, 99);

	/* Should be a no-op */
	assert(test_views[0].workspace == ws0);
	assert(g_toolbar_iconbar_update_count == 0);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_send_to_invalid_workspace\n");
}

static void
test_view_send_to_workspace_unsticks(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_views[0].sticky = true;
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_send_to_workspace(&test_server, test_server.focused_view, 2);

	/* Sticky flag should have been cleared */
	assert(!test_views[0].sticky);
	/* View should have been moved to workspace 2 */
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	assert(test_views[0].workspace == ws2);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_send_to_workspace_unsticks\n");
}

static void
test_view_send_focuses_next_view(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	setup_mock_view(1, ws0);
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_send_to_workspace(&test_server, test_server.focused_view, 2);

	/* View 1 should be focused since it's still on ws0 */
	assert(g_focus_view_count >= 1);
	assert(g_last_focused_view == &test_views[1]);

	wl_list_remove(&test_views[0].link);
	wl_list_remove(&test_views[1].link);
	cleanup_test_server();
	printf("  PASS: view_send_focuses_next_view\n");
}

/* ===== wm_view_take_to_workspace tests ===== */

static void
test_view_take_to_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_take_to_workspace(&test_server, test_server.focused_view, 2);

	/* View should have been moved to workspace 2 AND we should switch there */
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	assert(test_views[0].workspace == ws2);
	assert(test_server.current_workspace == ws2);
	/* View should be re-focused after the switch */
	assert(g_last_focused_view == &test_views[0]);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_take_to_workspace\n");
}

static void
test_view_take_to_workspace_no_focused(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	test_server.focused_view = NULL;

	reset_globals();
	wm_view_take_to_workspace(&test_server, test_server.focused_view, 2);

	/* Should be a no-op, stay on workspace 0 */
	assert(test_server.current_workspace->index == 0);

	cleanup_test_server();
	printf("  PASS: view_take_to_workspace_no_focused\n");
}

static void
test_view_take_to_workspace_unsticks(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_views[0].sticky = true;
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_take_to_workspace(&test_server, test_server.focused_view, 2);

	/* Sticky should be cleared */
	assert(!test_views[0].sticky);
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	assert(test_views[0].workspace == ws2);
	assert(test_server.current_workspace == ws2);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_take_to_workspace_unsticks\n");
}

/* ===== wm_view_send_to_next/prev_workspace tests ===== */

static void
test_view_send_to_next_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_send_to_next_workspace(&test_server, test_server.focused_view);

	/* View should have moved to workspace 1 */
	struct wm_workspace *ws1 = wm_workspace_get(&test_server, 1);
	assert(test_views[0].workspace == ws1);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_send_to_next_workspace\n");
}

static void
test_view_send_to_prev_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Start on workspace 2 */
	wm_workspace_switch(&test_server, 2);
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	setup_mock_view(0, ws2);
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_send_to_prev_workspace(&test_server, test_server.focused_view);

	/* View should have moved to workspace 1 */
	struct wm_workspace *ws1 = wm_workspace_get(&test_server, 1);
	assert(test_views[0].workspace == ws1);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_send_to_prev_workspace\n");
}

/* ===== wm_view_take_to_next/prev_workspace tests ===== */

static void
test_view_take_to_next_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_take_to_next_workspace(&test_server, test_server.focused_view);

	/* View on ws1, and we switched there */
	struct wm_workspace *ws1 = wm_workspace_get(&test_server, 1);
	assert(test_views[0].workspace == ws1);
	assert(test_server.current_workspace == ws1);
	assert(g_last_focused_view == &test_views[0]);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_take_to_next_workspace\n");
}

static void
test_view_take_to_prev_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Start on workspace 2 */
	wm_workspace_switch(&test_server, 2);
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	setup_mock_view(0, ws2);
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_take_to_prev_workspace(&test_server, test_server.focused_view);

	/* View on ws1, and we switched there */
	struct wm_workspace *ws1 = wm_workspace_get(&test_server, 1);
	assert(test_views[0].workspace == ws1);
	assert(test_server.current_workspace == ws1);
	assert(g_last_focused_view == &test_views[0]);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_take_to_prev_workspace\n");
}

/* ===== wm_view_set_sticky tests ===== */

static void
test_view_set_sticky_on(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);

	assert(!test_views[0].sticky);
	wm_view_set_sticky(&test_views[0], true);
	assert(test_views[0].sticky);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_set_sticky_on\n");
}

static void
test_view_set_sticky_off(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_views[0].sticky = true;

	wm_view_set_sticky(&test_views[0], false);
	assert(!test_views[0].sticky);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_set_sticky_off\n");
}

static void
test_view_set_sticky_noop(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);

	/* Already not sticky, setting to false should be no-op */
	assert(!test_views[0].sticky);
	wm_view_set_sticky(&test_views[0], false);
	assert(!test_views[0].sticky);

	/* Set sticky, then set again should be no-op */
	wm_view_set_sticky(&test_views[0], true);
	assert(test_views[0].sticky);
	wm_view_set_sticky(&test_views[0], true);
	assert(test_views[0].sticky);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_set_sticky_noop\n");
}

/* ===== wm_workspace_switch same workspace no-op ===== */

static void
test_workspace_switch_same_noop(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	reset_globals();
	/* Switch to workspace 0 while already on workspace 0 */
	wm_workspace_switch(&test_server, 0);

	/* Should be a no-op: no toolbar update, no IPC broadcast */
	assert(g_toolbar_ws_update_count == 0);
	assert(g_ipc_broadcast_count == 0);
	assert(test_server.current_workspace->index == 0);

	cleanup_test_server();
	printf("  PASS: workspace_switch_same_noop\n");
}

/* ===== wm_workspace_switch focuses sticky view ===== */

static void
test_workspace_switch_focuses_sticky(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Put a sticky view (not assigned to ws2) */
	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_views[0].sticky = true;

	reset_globals();
	/* Switch to workspace 2 which has no views, but sticky view is available */
	wm_workspace_switch(&test_server, 2);

	assert(test_server.current_workspace->index == 2);
	/* Sticky view should be focused */
	assert(g_focus_view_count == 1);
	assert(g_last_focused_view == &test_views[0]);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: workspace_switch_focuses_sticky\n");
}

/* ===== workspace switch to invalid index ===== */

static void
test_workspace_switch_invalid_index(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	reset_globals();
	wm_workspace_switch(&test_server, 99);

	/* Should be a no-op */
	assert(test_server.current_workspace->index == 0);
	assert(g_toolbar_ws_update_count == 0);
	assert(g_ipc_broadcast_count == 0);

	cleanup_test_server();
	printf("  PASS: workspace_switch_invalid_index\n");
}

/* ===== workspace_remove_last with views ===== */

static void
test_workspace_remove_last_moves_views(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Put a view on the last workspace (index 3) */
	struct wm_workspace *ws3 = wm_workspace_get(&test_server, 3);
	setup_mock_view(0, ws3);

	reset_globals();
	wm_workspace_remove_last(&test_server);

	/* View should have been moved to workspace 2 */
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	assert(test_views[0].workspace == ws2);
	assert(test_server.workspace_count == 3);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: workspace_remove_last_moves_views\n");
}

static void
test_workspace_remove_last_when_current(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Switch to the last workspace */
	wm_workspace_switch(&test_server, 3);
	assert(test_server.current_workspace->index == 3);

	reset_globals();
	wm_workspace_remove_last(&test_server);

	/* Should have switched to workspace 2 (previous) */
	assert(test_server.current_workspace->index == 2);
	assert(test_server.workspace_count == 3);

	cleanup_test_server();
	printf("  PASS: workspace_remove_last_when_current\n");
}

/* What is on a removed workspace moves in its stacking order, also what is
 * no view of ours (XWayland menus); a sticky window stays sticky */
static void
test_workspace_remove_last_merges_trees(void)
{
	init_test_server(3, WM_WORKSPACE_GLOBAL);
	struct wm_workspace *last = wm_workspace_get(&test_server, 2);
	struct wlr_scene_tree *into = wm_workspace_get(&test_server, 1)->tree;
	setup_mock_view(0, last);
	setup_mock_view(1, last);
	setup_mock_view(2, last);
	test_views[2].sticky = true;
	test_views[1].layer = WM_LAYER_ABOVE;
	struct wlr_scene_tree menu = { 0 };
	wm_view_rehome(&test_views[1]);
	wlr_scene_node_reparent(&menu.node, last->tree);
	wm_view_rehome(&test_views[0]);
	wm_view_rehome(&test_views[2]);

	wm_workspace_remove_last(&test_server);
	assert(into->children.next == &menu.node.link);
	assert(into->children.prev == &test_views[0].scene_tree->node.link);
	assert(test_views[2].scene_tree->node.parent ==
		test_server.sticky_tree);
	assert(test_views[2].workspace->index == 1);
	assert(test_views[1].scene_tree->node.parent ==
		wm_workspace_get(&test_server, 1)->layer_trees[WM_LAYER_ABOVE]);

	for (int i = 0; i < 3; i++)
		wl_list_remove(&test_views[i].link);
	cleanup_test_server();
	printf("  PASS: workspace_remove_last_merges_trees\n");
}

/* A workspace's windows in other layers, and fullscreen ones, go with it */
static void
test_workspace_switch_shows_all_trees(void)
{
	init_test_server(2, WM_WORKSPACE_GLOBAL);
	struct wm_workspace *a = wm_workspace_get(&test_server, 0);
	struct wm_workspace *b = wm_workspace_get(&test_server, 1);
	assert(a->fullscreen_tree->node.parent == &test_overlay_tree);

	wm_workspace_switch(&test_server, 1);
	for (int i = 0; i < WM_VIEW_LAYER_COUNT; i++) {
		assert(!a->layer_trees[i]->node.enabled);
		assert(b->layer_trees[i]->node.enabled);
	}
	assert(!a->fullscreen_tree->node.enabled);
	assert(b->fullscreen_tree->node.enabled);

	cleanup_test_server();
	printf("  PASS: workspace_switch_shows_all_trees\n");
}

/* Removing the workspace a slide goes to or comes from ends the slide */
static void
test_workspace_remove_last_ends_slide(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);
	test_config.workspace_transition = WM_TRANSITION_SLIDE;
	test_config.workspace_transition_duration_ms = 300;

	wm_workspace_switch(&test_server, 3);
	assert(test_server.ws_transition);
	wm_workspace_remove_last(&test_server);
	assert(!test_server.ws_transition);
	assert(test_server.current_workspace->index == 2);
	assert(test_server.current_workspace->tree->node.enabled);

	test_config.workspace_transition = WM_TRANSITION_NONE;
	cleanup_test_server();
	printf("  PASS: workspace_remove_last_ends_slide\n");
}

/* Removing a workspace in the middle: its windows join the previous one,
 * later workspaces (windows and names) move down a place */
static void
test_workspace_remove_middle(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);
	for (int i = 0; i < 4; i++) {
		struct wm_workspace *ws = wm_workspace_get(&test_server, i);
		free(ws->name);
		char name[8];
		snprintf(name, sizeof(name), "W%d", i);
		ws->name = strdup(name);
	}
	setup_mock_view(0, wm_workspace_get(&test_server, 1)); /* removed */
	setup_mock_view(1, wm_workspace_get(&test_server, 2)); /* shifts */
	setup_mock_view(2, wm_workspace_get(&test_server, 3)); /* shifts */
	wm_workspace_switch(&test_server, 2);

	reset_globals();
	g_ext_ws_schedule_count = 0;
	wm_workspace_remove(&test_server, 1);

	assert(test_server.workspace_count == 3);
	assert(test_views[0].workspace->index == 0);
	assert(test_views[1].workspace->index == 1);
	assert(test_views[2].workspace->index == 2);
	assert(strcmp(wm_workspace_get(&test_server, 0)->name, "W0") == 0);
	assert(strcmp(wm_workspace_get(&test_server, 1)->name, "W2") == 0);
	assert(strcmp(wm_workspace_get(&test_server, 2)->name, "W3") == 0);
	/* Still showing what was shown (old W2, now index 1) */
	assert(test_server.current_workspace->index == 1);
	assert(g_ext_ws_schedule_count > 0);

	/* The first: its windows go to the next one */
	wm_workspace_remove(&test_server, 0);
	assert(test_server.workspace_count == 2);
	assert(test_views[0].workspace->index == 0);
	assert(test_views[1].workspace->index == 0);
	assert(strcmp(wm_workspace_get(&test_server, 0)->name, "W2") == 0);

	/* Out of range, or the only one: nothing */
	wm_workspace_remove(&test_server, 5);
	wm_workspace_remove(&test_server, 1);
	wm_workspace_remove(&test_server, 0);
	assert(test_server.workspace_count == 1);

	for (int i = 0; i < 3; i++)
		wl_list_remove(&test_views[i].link);
	cleanup_test_server();
	printf("  PASS: workspace_remove_middle\n");
}

/* ===== custom workspace names from config ===== */

static char *custom_names[] = { "Mail", "Web", "Code" };

static void
test_workspace_custom_names(void)
{
	reset_globals();
	memset(&test_server, 0, sizeof(test_server));
	memset(&test_config, 0, sizeof(test_config));
	memset(&test_toolbar, 0, sizeof(test_toolbar));
	memset(&test_normal_tree, 0, sizeof(test_normal_tree));

	test_config.workspace_mode = WM_WORKSPACE_GLOBAL;
	test_config.workspace_name_count = 3;
	test_config.workspace_names = custom_names;

	test_server.config = &test_config;
	test_server.toolbar = &test_toolbar;
	test_server.output_layout = &test_output_layout;
	test_server.view_layer_normal = &test_normal_tree;
	test_server.layer_overlay = &test_overlay_tree;
	test_server.focused_view = NULL;
	wl_list_init(&test_server.views);
	wl_list_init(&test_server.outputs);

	wm_workspaces_init(&test_server, 4);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	struct wm_workspace *ws1 = wm_workspace_get(&test_server, 1);
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	struct wm_workspace *ws3 = wm_workspace_get(&test_server, 3);

	assert(strcmp(ws0->name, "Mail") == 0);
	assert(strcmp(ws1->name, "Web") == 0);
	assert(strcmp(ws2->name, "Code") == 0);
	/* ws3 has no custom name, gets default */
	assert(strcmp(ws3->name, "Workspace 4") == 0);

	wm_workspaces_finish(&test_server);
	printf("  PASS: workspace_custom_names\n");
}

/* ===== wm_json_escape truncation test ===== */

static void
test_wm_json_escape_truncation(void)
{
	char buf[8];
	wm_json_escape(buf, sizeof(buf), "abcdefghijklmnop");
	/* Should be truncated but null-terminated */
	assert(strlen(buf) < sizeof(buf));
	assert(buf[sizeof(buf) - 1] == '\0' || strlen(buf) < sizeof(buf));
	printf("  PASS: wm_json_escape_truncation\n");
}

/* So does one added later: its windows would never show */
static void
test_workspace_per_output_add_enabled(void)
{
	init_test_server(2, WM_WORKSPACE_PER_OUTPUT);
	wm_workspace_add(&test_server);
	assert(wm_workspace_get(&test_server, 2)->tree->node.enabled);
	cleanup_test_server();
	printf("  PASS: workspace_per_output_add_enabled\n");
}

/* ===== per-output mode init enables all trees ===== */

static void
test_workspace_per_output_init_all_enabled(void)
{
	init_test_server(3, WM_WORKSPACE_PER_OUTPUT);

	/* In per-output mode, all workspace trees should be enabled */
	struct wm_workspace *ws;
	wl_list_for_each(ws, &test_server.workspaces, link) {
		assert(ws->tree->node.enabled == 1);
	}

	cleanup_test_server();
	printf("  PASS: workspace_per_output_init_all_enabled\n");
}

/* ===== per-output mode workspace switching ===== */

static void
test_workspace_switch_per_output_with_output(void)
{
	init_test_server(4, WM_WORKSPACE_PER_OUTPUT);

	/* Set up a mock focused output (after init_test_server resets globals) */
	memset(&test_output, 0, sizeof(test_output));
	test_output.server = &test_server;
	test_output.active_workspace = wm_workspace_get(&test_server, 0);
	test_output.wlr_output = &test_wlr_output;
	test_wlr_output.name = "test-output";
	g_mock_focused_output = &test_output;
	g_toolbar_ws_update_count = 0;
	g_ipc_broadcast_count = 0;

	wm_workspace_switch(&test_server, 2);

	/* In per-output mode, output's active_workspace should change */
	assert(test_output.active_workspace ==
		wm_workspace_get(&test_server, 2));
	/* Server current_workspace also tracks it */
	assert(test_server.current_workspace ==
		wm_workspace_get(&test_server, 2));
	assert(g_toolbar_ws_update_count == 1);
	assert(g_ipc_broadcast_count == 1);

	cleanup_test_server();
	printf("  PASS: workspace_switch_per_output_with_output\n");
}

/* Coming back to a workspace shows its windows, but not the minimized ones
 * nor the tabs behind another */
static void
test_workspace_switch_per_output_keeps_hidden(void)
{
	init_test_server(4, WM_WORKSPACE_PER_OUTPUT);
	memset(&test_output, 0, sizeof(test_output));
	test_output.server = &test_server;
	test_output.active_workspace = wm_workspace_get(&test_server, 0);
	test_output.wlr_output = &test_wlr_output;
	test_wlr_output.name = "test-output";
	g_mock_focused_output = &test_output;

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	for (int i = 0; i < 4; i++)
		setup_mock_view(i, ws0);
	struct wm_tab_group group = { .active_view = &test_views[1] };
	test_views[1].tab_group = test_views[2].tab_group = &group;
	test_views[2].scene_tree->node.enabled = 0;
	test_views[3].minimized = true;
	test_views[3].sticky = true;
	test_views[3].scene_tree->node.enabled = 0;

	wm_workspace_switch(&test_server, 1);
	wm_workspace_switch(&test_server, 0);
	assert(test_views[0].scene_tree->node.enabled);
	assert(test_views[1].scene_tree->node.enabled);
	assert(!test_views[2].scene_tree->node.enabled);
	assert(!test_views[3].scene_tree->node.enabled);

	for (int i = 0; i < 4; i++)
		wl_list_remove(&test_views[i].link);
	cleanup_test_server();
	printf("  PASS: workspace_switch_per_output_keeps_hidden\n");
}

static void
test_workspace_switch_per_output_no_output(void)
{
	init_test_server(4, WM_WORKSPACE_PER_OUTPUT);

	/* No focused output */
	g_mock_focused_output = NULL;

	reset_globals();
	wm_workspace_switch(&test_server, 2);

	/* Should be a no-op (no output to switch) */
	assert(g_toolbar_ws_update_count == 0);
	assert(g_ipc_broadcast_count == 0);

	cleanup_test_server();
	printf("  PASS: workspace_switch_per_output_no_output\n");
}

static void
test_workspace_switch_per_output_same_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_PER_OUTPUT);

	memset(&test_output, 0, sizeof(test_output));
	test_output.server = &test_server;
	test_output.active_workspace = wm_workspace_get(&test_server, 2);
	test_output.wlr_output = &test_wlr_output;
	test_wlr_output.name = "test-output";
	g_mock_focused_output = &test_output;
	g_toolbar_ws_update_count = 0;
	g_ipc_broadcast_count = 0;

	/* Switch to the same workspace that's already active on this output */
	wm_workspace_switch(&test_server, 2);

	/* Should be a no-op */
	assert(g_toolbar_ws_update_count == 0);
	assert(g_ipc_broadcast_count == 0);

	cleanup_test_server();
	printf("  PASS: workspace_switch_per_output_same_workspace\n");
}

/* ===== per-output mode: send view to workspace ===== */

static void
test_view_send_per_output_mode(void)
{
	init_test_server(4, WM_WORKSPACE_PER_OUTPUT);

	memset(&test_output, 0, sizeof(test_output));
	test_output.server = &test_server;
	test_output.active_workspace = wm_workspace_get(&test_server, 0);
	test_output.wlr_output = &test_wlr_output;
	test_wlr_output.name = "test-output";
	g_mock_focused_output = &test_output;

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_server.focused_view = &test_views[0];
	g_toolbar_iconbar_update_count = 0;

	wm_view_send_to_workspace(&test_server, test_server.focused_view, 2);

	/* View moved to workspace 2 */
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	assert(test_views[0].workspace == ws2);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_send_per_output_mode\n");
}

/* ===== per-output mode: remove last resets output active workspace ===== */

static void
test_workspace_remove_last_per_output(void)
{
	init_test_server(4, WM_WORKSPACE_PER_OUTPUT);

	/* Set up an output with active workspace pointing to the last one */
	memset(&test_output, 0, sizeof(test_output));
	test_output.server = &test_server;
	struct wm_workspace *ws3 = wm_workspace_get(&test_server, 3);
	test_output.active_workspace = ws3;
	wl_list_insert(test_server.outputs.prev, &test_output.link);
	g_mock_focused_output = &test_output;

	reset_globals();
	wm_workspace_remove_last(&test_server);

	/* Output should have been switched to workspace 2 */
	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	assert(test_output.active_workspace == ws2);
	assert(test_server.workspace_count == 3);

	wl_list_remove(&test_output.link);
	cleanup_test_server();
	printf("  PASS: workspace_remove_last_per_output\n");
}

/* ===== view_set_sticky in per-output mode ===== */

static void
test_view_set_sticky_per_output(void)
{
	init_test_server(4, WM_WORKSPACE_PER_OUTPUT);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);

	/* Set sticky in per-output mode */
	wm_view_set_sticky(&test_views[0], true);
	assert(test_views[0].sticky == true);

	/* Unstick */
	wm_view_set_sticky(&test_views[0], false);
	assert(test_views[0].sticky == false);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_set_sticky_per_output\n");
}

/* ===== workspace_add multiple times ===== */

static void
test_workspace_add_multiple(void)
{
	init_test_server(2, WM_WORKSPACE_GLOBAL);
	assert(test_server.workspace_count == 2);

	wm_workspace_add(&test_server);
	wm_workspace_add(&test_server);
	assert(test_server.workspace_count == 4);

	struct wm_workspace *ws2 = wm_workspace_get(&test_server, 2);
	struct wm_workspace *ws3 = wm_workspace_get(&test_server, 3);
	assert(ws2 != NULL && ws2->index == 2);
	assert(ws3 != NULL && ws3->index == 3);
	assert(strcmp(ws2->name, "Workspace 3") == 0);
	assert(strcmp(ws3->name, "Workspace 4") == 0);

	cleanup_test_server();
	printf("  PASS: workspace_add_multiple\n");
}

/* ===== remove_last cascading: remove down to 1 ===== */

static void
test_workspace_remove_to_minimum(void)
{
	init_test_server(3, WM_WORKSPACE_GLOBAL);
	assert(test_server.workspace_count == 3);

	wm_workspace_remove_last(&test_server);
	assert(test_server.workspace_count == 2);
	wm_workspace_remove_last(&test_server);
	assert(test_server.workspace_count == 1);
	/* Should refuse to remove the last workspace */
	wm_workspace_remove_last(&test_server);
	assert(test_server.workspace_count == 1);

	cleanup_test_server();
	printf("  PASS: workspace_remove_to_minimum\n");
}

/* ===== view_take with invalid index ===== */

static void
test_view_take_to_invalid_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_take_to_workspace(&test_server, test_server.focused_view, 99);

	/* Should be a no-op (invalid index) */
	assert(test_views[0].workspace == ws0);
	assert(test_server.current_workspace->index == 0);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_take_to_invalid_workspace\n");
}

/* ===== view_take to same workspace ===== */

static void
test_view_take_to_same_workspace(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	struct wm_workspace *ws0 = wm_workspace_get(&test_server, 0);
	setup_mock_view(0, ws0);
	test_server.focused_view = &test_views[0];

	reset_globals();
	wm_view_take_to_workspace(&test_server, test_server.focused_view, 0);

	/* View stays on ws0, we're still on ws0 */
	assert(test_views[0].workspace == ws0);
	assert(test_server.current_workspace == ws0);

	wl_list_remove(&test_views[0].link);
	cleanup_test_server();
	printf("  PASS: view_take_to_same_workspace\n");
}

/* ===== workspace_get_active per-output with active_workspace NULL ===== */

static void
test_workspace_get_active_per_output_null_active(void)
{
	init_test_server(4, WM_WORKSPACE_PER_OUTPUT);

	/* Output exists but active_workspace is NULL */
	memset(&test_output, 0, sizeof(test_output));
	test_output.active_workspace = NULL;
	g_mock_focused_output = &test_output;

	struct wm_workspace *active = wm_workspace_get_active(&test_server);
	/* Should fall back to current_workspace */
	assert(active == test_server.current_workspace);

	cleanup_test_server();
	printf("  PASS: workspace_get_active_per_output_null_active\n");
}

/* ===== wm_workspace_switch_left normal (non-boundary) ===== */

static void
test_workspace_switch_left_normal(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Start on workspace 2 */
	wm_workspace_switch(&test_server, 2);
	assert(test_server.current_workspace->index == 2);

	/* switch_left from 2 -> 1 */
	wm_workspace_switch_left(&test_server);
	assert(test_server.current_workspace->index == 1);

	cleanup_test_server();
	printf("  PASS: workspace_switch_left_normal\n");
}

/* ===== wm_workspace_switch_prev sequential ===== */

static void
test_workspace_switch_prev_sequential(void)
{
	init_test_server(4, WM_WORKSPACE_GLOBAL);

	/* Start on workspace 3 */
	wm_workspace_switch(&test_server, 3);
	assert(test_server.current_workspace->index == 3);

	/* Sequential prev from 3 */
	wm_workspace_switch_prev(&test_server);
	assert(test_server.current_workspace->index == 2);
	wm_workspace_switch_prev(&test_server);
	assert(test_server.current_workspace->index == 1);

	cleanup_test_server();
	printf("  PASS: workspace_switch_prev_sequential\n");
}

/* ===== Main ===== */

int
main(void)
{
	printf("test_workspace:\n");

	/* wm_json_escape */
	test_wm_json_escape_normal();
	test_wm_json_escape_quotes();
	test_wm_json_escape_backslash();
	test_wm_json_escape_control_chars();
	test_wm_json_escape_null();
	test_wm_json_escape_empty();
	test_wm_json_escape_mixed();
	test_wm_json_escape_truncation();

	/* workspace_get */
	test_workspace_get_valid();
	test_workspace_get_invalid();

	/* workspace_get_active */
	test_workspace_get_active_global();
	test_workspace_get_active_per_output();

	/* workspace_set_name */
	test_workspace_set_name();
	test_workspace_set_name_null();

	/* switch next/prev (wrapping) */
	test_workspace_switch_next_wrap();
	test_workspace_switch_prev_wrap();
	test_workspace_switch_next_sequential();
	test_workspace_switch_prev_sequential();

	/* switch right/left (clamping) */
	test_workspace_switch_right_clamp();
	test_workspace_switch_left_clamp();
	test_workspace_switch_right_normal();
	test_workspace_switch_left_normal();

	/* add/remove */
	test_workspace_add();
	test_workspace_remove_last();
	test_workspace_remove_last_refuses_single();
	test_workspace_remove_last_moves_views();
	test_workspace_remove_last_when_current();
	test_workspace_remove_last_merges_trees();
	test_workspace_remove_last_ends_slide();
	test_workspace_switch_shows_all_trees();
	test_workspace_remove_middle();

	/* switch with views */
	test_workspace_switch_focuses_view();
	test_workspace_switch_empty_unfocuses();
	test_workspace_switch_same_noop();
	test_workspace_switch_invalid_index();
	test_workspace_switch_focuses_sticky();

	/* view move to workspace */
	test_view_move_to_workspace();
	test_view_move_to_same_workspace();

	/* view send to workspace */
	test_view_send_to_workspace();
	test_view_send_to_workspace_no_focused_view();
	test_view_send_to_same_workspace();
	test_view_send_to_invalid_workspace();
	test_view_send_to_workspace_unsticks();
	test_view_send_focuses_next_view();

	/* view take to workspace */
	test_view_take_to_workspace();
	test_view_take_to_workspace_no_focused();
	test_view_take_to_workspace_unsticks();

	/* view send/take to next/prev workspace */
	test_view_send_to_next_workspace();
	test_view_send_to_prev_workspace();
	test_view_take_to_next_workspace();
	test_view_take_to_prev_workspace();

	/* sticky */
	test_view_set_sticky_on();
	test_view_set_sticky_off();
	test_view_set_sticky_noop();

	/* naming */
	test_workspace_default_names();
	test_workspace_custom_names();

	/* per-output mode */
	test_workspace_per_output_init_all_enabled();
	test_workspace_per_output_add_enabled();
	test_workspace_switch_per_output_with_output();
	test_workspace_switch_per_output_keeps_hidden();
	test_workspace_switch_per_output_no_output();
	test_workspace_switch_per_output_same_workspace();
	test_view_send_per_output_mode();
	test_workspace_remove_last_per_output();
	test_view_set_sticky_per_output();

	/* additional add/remove/take edge cases */
	test_workspace_add_multiple();
	test_workspace_remove_to_minimum();
	test_view_take_to_invalid_workspace();
	test_view_take_to_same_workspace();
	test_workspace_get_active_per_output_null_active();

	printf("All workspace tests passed.\n");
	return 0;
}
