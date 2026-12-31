/*
 * test_gamma_control.c - Unit tests for gamma_control.c
 *
 * Includes gamma_control.c directly with stub implementations. The ramps
 * are the scene's to apply, so that they go out with a frame: only that it
 * is given the manager is tested.
 *
 * SPDX-License-Identifier: MIT
 */

#define _POSIX_C_SOURCE 200809L

#include <assert.h>
#include <stdio.h>

/* --- Block real headers via include guards --- */

#define WLR_USE_UNSTABLE 1
#define WLR_TYPES_WLR_GAMMA_CONTROL_V1_H
#define WLR_TYPES_WLR_SCENE_H
#define WLR_UTIL_LOG_H
#define WM_SERVER_H
#define WM_GAMMA_CONTROL_H

/* --- Stubs --- */

#define wlr_log(verb, fmt, ...) ((void)0)

struct wl_display { int dummy; };
struct wlr_scene { int dummy; };
struct wlr_gamma_control_manager_v1 { int dummy; };

struct wm_server {
	struct wl_display *wl_display;
	struct wlr_scene *scene;
};

static struct wlr_gamma_control_manager_v1 g_manager;
static struct wl_display *g_create_display;
static struct wlr_gamma_control_manager_v1 *g_create_returns;
static int g_set_count;
static struct wlr_scene *g_set_scene;
static struct wlr_gamma_control_manager_v1 *g_set_manager;

static struct wlr_gamma_control_manager_v1 *
wlr_gamma_control_manager_v1_create(struct wl_display *display)
{
	g_create_display = display;
	return g_create_returns;
}

static void
wlr_scene_set_gamma_control_manager_v1(struct wlr_scene *scene,
	struct wlr_gamma_control_manager_v1 *manager)
{
	g_set_count++;
	g_set_scene = scene;
	g_set_manager = manager;
}

void wm_gamma_control_init(struct wm_server *server);

/* --- Include source --- */

#include "gamma_control.c"

/* ===== Tests ===== */

static struct wl_display g_display;
static struct wlr_scene g_scene;
static struct wm_server g_server = {
	.wl_display = &g_display,
	.scene = &g_scene,
};

/* Test 1: the scene is given the manager */
static void
test_init_gives_the_scene_the_manager(void)
{
	g_set_count = 0;
	g_create_returns = &g_manager;

	wm_gamma_control_init(&g_server);

	assert(g_create_display == &g_display);
	assert(g_set_count == 1);
	assert(g_set_scene == &g_scene);
	assert(g_set_manager == &g_manager);

	printf("  PASS: test_init_gives_the_scene_the_manager\n");
}

/* Test 2: without a manager the scene is left alone */
static void
test_init_creation_failure(void)
{
	g_set_count = 0;
	g_create_returns = NULL;

	wm_gamma_control_init(&g_server);

	assert(g_set_count == 0);

	printf("  PASS: test_init_creation_failure\n");
}

int
main(void)
{
	printf("test_gamma_control:\n");

	test_init_gives_the_scene_the_manager();
	test_init_creation_failure();

	printf("All gamma_control tests passed.\n");
	return 0;
}
