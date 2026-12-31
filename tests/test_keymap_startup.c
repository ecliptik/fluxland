/*
 * test_keymap_startup.c - The init's keyboard layout, from the start
 *
 * What a client is given as keymap right after the compositor started,
 * with session.xkb.* in the init and no Reconfigure.  The headless backend
 * has no keyboard of its own: it takes the emulated one of a build with
 * libei, and exits 77 (meson skip) without.
 */

#define _GNU_SOURCE

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "harness.h"

static char *keymap;
static uint32_t capabilities;

static void
handle_keymap(void *data, struct wl_keyboard *kb, uint32_t format, int fd,
	uint32_t size)
{
	(void)data; (void)kb;
	assert(format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1);
	char *map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
	assert(map != MAP_FAILED);
	free(keymap);
	keymap = strndup(map, size);
	munmap(map, size);
	close(fd);
}
static void
handle_enter(void *data, struct wl_keyboard *kb, uint32_t serial,
	struct wl_surface *surface, struct wl_array *keys)
	{ (void)data; (void)kb; (void)serial; (void)surface; (void)keys; }
static void
handle_leave(void *data, struct wl_keyboard *kb, uint32_t serial,
	struct wl_surface *surface)
	{ (void)data; (void)kb; (void)serial; (void)surface; }
static void
handle_key(void *data, struct wl_keyboard *kb, uint32_t serial, uint32_t time,
	uint32_t key, uint32_t state)
	{ (void)data; (void)kb; (void)serial; (void)time; (void)key;
	  (void)state; }
static void
handle_modifiers(void *data, struct wl_keyboard *kb, uint32_t serial,
	uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
	{ (void)data; (void)kb; (void)serial; (void)depressed; (void)latched;
	  (void)locked; (void)group; }
static void
handle_repeat_info(void *data, struct wl_keyboard *kb, int32_t rate,
	int32_t delay)
	{ (void)data; (void)kb; (void)rate; (void)delay; }

static const struct wl_keyboard_listener keyboard_listener = {
	.keymap = handle_keymap,
	.enter = handle_enter,
	.leave = handle_leave,
	.key = handle_key,
	.modifiers = handle_modifiers,
	.repeat_info = handle_repeat_info,
};

static void
handle_capabilities(void *data, struct wl_seat *seat, uint32_t caps)
	{ (void)data; (void)seat; capabilities = caps; }
static void
handle_name(void *data, struct wl_seat *seat, const char *name)
	{ (void)data; (void)seat; (void)name; }
static const struct wl_seat_listener seat_listener = {
	.capabilities = handle_capabilities,
	.name = handle_name,
};

/* Start with this line in the init: the keymap clients get */
static void
start_with(const char *line)
{
	harness_setup();
	char path[1024];
	snprintf(path, sizeof(path), "%s/../config/fluxland/init",
		harness_get_runtime_dir());
	FILE *f = fopen(path, "a");
	assert(f);
	fprintf(f, "%s\n", line);
	fclose(f);

	const char *socket = NULL;
	pid_t pid = harness_start_compositor(&socket);
	if (!socket) {
		harness_cleanup();
		printf("SKIP: no headless compositor\n");
		exit(77);
	}
	struct test_client client = { 0 };
	assert(harness_connect(&client, socket) == 0 && client.seat);
	wl_seat_add_listener(client.seat, &seat_listener, NULL);
	assert(harness_roundtrip(&client) == 0);
	if (!(capabilities & WL_SEAT_CAPABILITY_KEYBOARD)) {
		harness_disconnect(&client);
		harness_stop_compositor(pid);
		harness_cleanup();
		printf("SKIP: no keyboard\n");
		exit(77);
	}
	struct wl_keyboard *kb = wl_seat_get_keyboard(client.seat);
	wl_keyboard_add_listener(kb, &keyboard_listener, NULL);
	assert(harness_roundtrip(&client) == 0);
	assert(keymap);
	wl_keyboard_destroy(kb);
	harness_disconnect(&client);
	harness_stop_compositor(pid);
	harness_cleanup();
}

int
main(void)
{
	printf("test_keymap_startup:\n");
	start_with("session.xkb.layout: br");
	assert(strstr(keymap, "Portuguese (Brazil)"));
	printf("  PASS: the init's layout\n");

	/* One that doesn't exist: the default, not a keyboard without one */
	start_with("session.xkb.layout: nonexistent");
	assert(strstr(keymap, "English (US)"));
	printf("  PASS: a wrong layout\n");
	free(keymap);
	return 0;
}
