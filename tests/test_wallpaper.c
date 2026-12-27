/*
 * test_wallpaper.c - Which wallpapers are drawn, and how often
 *
 * On a real scene, with outputs of the headless backend; the images are
 * not real, so each load is counted.
 */

#define _GNU_SOURCE

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wlr/backend/headless.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>

#include "config.h"
#include "output.h"
#include "pseudo_transparency.h"
#include "render.h"
#include "server.h"
#include "style.h"
#include "wallpaper.h"

static int loads;

cairo_surface_t *wm_load_image(const char *path)
{
	(void)path;
	loads++;
	return cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 8, 8);
}
cairo_surface_t *wm_render_texture(const struct wm_texture *texture,
	int width, int height, float scale)
	{ (void)texture; (void)width; (void)height; (void)scale; return NULL; }
struct wm_texture style_parse_texture(const char *str)
	{ (void)str; return (struct wm_texture){ 0 }; }
void wm_pseudo_update_all(struct wm_server *server) { (void)server; }

/* A server with a scene, a wallpaper file and four workspaces */
static struct wm_server server;
static struct wm_config config;
static struct wm_style style;
static struct wlr_scene *scene;
static struct wlr_backend *backend;
static struct wm_output outputs[2];
static char *paths[4];
static char file[] = "/tmp/test-wallpaper-XXXXXX";

static void
write_file(const char *text)
{
	FILE *f = fopen(file, "w");
	assert(f && fputs(text, f) >= 0 && fclose(f) == 0);
}

static void
add_output(int n, int x, int width, int height)
{
	outputs[n].wlr_output = wlr_headless_add_output(backend, width, height);
	assert(outputs[n].wlr_output);
	assert(wlr_output_layout_add(server.output_layout,
		outputs[n].wlr_output, x, 0));
	wl_list_insert(server.outputs.prev, &outputs[n].link);
}

static void
setup(void)
{
	memset(&server, 0, sizeof(server));
	memset(&config, 0, sizeof(config));
	memset(&style, 0, sizeof(style));
	memset(paths, 0, sizeof(paths));
	loads = 0;
	write_file("one");

	server.wl_display = wl_display_create();
	backend = wlr_headless_backend_create(
		wl_display_get_event_loop(server.wl_display));
	server.output_layout = wlr_output_layout_create(server.wl_display);
	scene = wlr_scene_create();
	assert(backend && server.output_layout && scene);
	server.layer_background = &scene->tree;
	wl_list_init(&server.outputs);
	wl_list_init(&server.views);
	server.config = &config;
	server.style = &style;
	server.workspace_count = 4;
	config.wallpaper = file;
	config.wallpaper_paths = paths;
	config.wallpaper_path_count = 4;
}

static void
teardown(void)
{
	wm_wallpaper_destroy(server.wallpaper);
	assert(wl_list_empty(&scene->tree.children));
	wlr_scene_node_destroy(&scene->tree.node);
	wlr_backend_destroy(backend);
	wl_display_destroy(server.wl_display);
}

/* What is shown on output k: the buffer of the enabled workspace tree */
static struct wlr_buffer *
shown(int k)
{
	struct wlr_scene_node *top, *ws, *node;
	wl_list_for_each(top, &scene->tree.children, link) {
		wl_list_for_each(ws, &wlr_scene_tree_from_node(top)->children,
				link) {
			if (!ws->enabled)
				continue;
			wl_list_for_each(node,
				&wlr_scene_tree_from_node(ws)->children, link)
				if (k-- == 0)
					return wlr_scene_buffer_from_node(
						node)->buffer;
		}
	}
	return NULL;
}

static void
test_workspaces_share(void)
{
	setup();
	add_output(0, 0, 640, 480);
	server.wallpaper = wm_wallpaper_create(&server);
	assert(server.wallpaper);
	assert(loads == 1);
	struct wlr_buffer *first = shown(0);
	assert(first && first->width == 640 && first->height == 480);
	for (int i = 1; i < 4; i++) {
		wm_wallpaper_switch(server.wallpaper, i);
		assert(shown(0) == first);
	}
	teardown();
	printf("  PASS: test_workspaces_share\n");
}

static void
test_own_wallpaper(void)
{
	/* One of its own is drawn apart; the default's path is the same */
	setup();
	add_output(0, 0, 640, 480);
	paths[1] = "/nonexistent/other.png";
	paths[2] = file;
	server.wallpaper = wm_wallpaper_create(&server);
	assert(loads == 2);
	struct wlr_buffer *first = shown(0);
	wm_wallpaper_switch(server.wallpaper, 1);
	assert(shown(0) && shown(0) != first);
	wm_wallpaper_switch(server.wallpaper, 2);
	assert(shown(0) == first);
	teardown();
	printf("  PASS: test_own_wallpaper\n");
}

static void
test_output_sizes(void)
{
	setup();
	add_output(0, 0, 640, 480);
	add_output(1, 640, 800, 600);
	server.wallpaper = wm_wallpaper_create(&server);
	assert(loads == 2);
	assert(shown(0) && shown(0)->width == 640);
	assert(shown(1) && shown(1)->width == 800);
	teardown();

	setup();
	add_output(0, 0, 640, 480);
	add_output(1, 640, 640, 480);
	server.wallpaper = wm_wallpaper_create(&server);
	assert(loads == 1);
	assert(shown(0) && shown(0) == shown(1));
	teardown();
	printf("  PASS: test_output_sizes\n");
}

static void
test_reload_draws_what_changed(void)
{
	setup();
	/* No output yet: nothing to draw, but it is there to reload */
	server.wallpaper = wm_wallpaper_create(&server);
	assert(server.wallpaper && loads == 0);
	add_output(0, 0, 640, 480);
	wm_wallpaper_reload(server.wallpaper);
	assert(loads == 1);
	struct wlr_buffer *first = shown(0);
	assert(first);

	/* Nothing changed; the workspace shown stays */
	wm_wallpaper_switch(server.wallpaper, 2);
	wm_wallpaper_reload(server.wallpaper);
	wm_wallpaper_reload(server.wallpaper);
	assert(loads == 1 && shown(0) == first);

	/* Another output, of another size */
	add_output(1, 640, 800, 600);
	wm_wallpaper_reload(server.wallpaper);
	assert(loads == 2 && shown(0) == first && shown(1)->width == 800);

	/* The mode, the colour and the file itself */
	config.wallpaper_mode = WM_WALLPAPER_CENTER;
	wm_wallpaper_reload(server.wallpaper);
	assert(loads == 4);
	config.wallpaper_color = "#102030";
	wm_wallpaper_reload(server.wallpaper);
	assert(loads == 6);
	write_file("another one");
	wm_wallpaper_reload(server.wallpaper);
	assert(loads == 8);
	wm_wallpaper_reload(server.wallpaper);
	assert(loads == 8);

	/* None at all any more */
	config.wallpaper = NULL;
	config.wallpaper_color = NULL;
	wm_wallpaper_reload(server.wallpaper);
	assert(!server.wallpaper && !shown(0));
	teardown();
	printf("  PASS: test_reload_draws_what_changed\n");
}

static void
test_unplugged_and_back(void)
{
	setup();
	add_output(0, 0, 640, 480);
	server.wallpaper = wm_wallpaper_create(&server);
	wl_list_remove(&outputs[0].link);
	wm_wallpaper_reload(server.wallpaper);
	assert(server.wallpaper && !shown(0));
	wl_list_insert(&server.outputs, &outputs[0].link);
	wm_wallpaper_reload(server.wallpaper);
	assert(shown(0) && loads == 1);
	teardown();
	printf("  PASS: test_unplugged_and_back\n");
}

static void
test_random_picks_again(void)
{
	/* background: random, one for each workspace and each reload */
	setup();
	add_output(0, 0, 640, 480);
	char dir[] = "/tmp/test-wallpaper-dir-XXXXXX", image[64];
	assert(mkdtemp(dir));
	snprintf(image, sizeof(image), "%s/a", dir);
	FILE *f = fopen(image, "w");
	assert(f);
	fclose(f);
	config.wallpaper = NULL;
	style.background = "random";
	style.background_pixmap = dir;
	server.wallpaper = wm_wallpaper_create(&server);
	assert(loads == 4);
	wm_wallpaper_reload(server.wallpaper);
	assert(loads == 8);
	unlink(image);
	rmdir(dir);
	teardown();
	printf("  PASS: test_random_picks_again\n");
}

int
main(void)
{
	printf("test_wallpaper:\n");
	int fd = mkstemp(file);
	assert(fd >= 0);
	close(fd);
	test_workspaces_share();
	test_own_wallpaper();
	test_output_sizes();
	test_reload_draws_what_changed();
	test_unplugged_and_back();
	test_random_picks_again();
	unlink(file);
	printf("All wallpaper tests passed.\n");
	return 0;
}
