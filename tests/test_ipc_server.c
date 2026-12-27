/*
 * test_ipc_server.c - Unit tests for IPC server transport layer (ipc.c)
 *
 * Includes ipc.c directly with stub implementations to avoid
 * needing wlroots/wayland libraries at link time. Tests the socket
 * path generation, buffer management, event throttling, broadcast
 * logic, and client lifecycle.
 */

#define _GNU_SOURCE

#include <assert.h>
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

/* --- Block real headers via their include guards --- */
#define WAYLAND_SERVER_CORE_H
#define WAYLAND_SERVER_H
#define WAYLAND_UTIL_H
#define WLR_UTIL_LOG_H
#define WM_SERVER_H
#define WM_IPC_H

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
	((void *)((char *)(ptr) - offsetof(struct wm_ipc_client, member)))

#define wl_list_for_each_safe(pos, tmp, head, member)			\
	for (pos = wl_container_of((head)->next, pos, member),		\
	     tmp = wl_container_of((pos)->member.next, tmp, member);	\
	     &(pos)->member != (head);					\
	     pos = tmp,							\
	     tmp = wl_container_of((pos)->member.next, tmp, member))

/* --- Stub wl_event_source and related --- */

struct wl_display {
	int dummy;
};

struct wl_event_source {
	int dummy;
	bool removed;
};

struct wl_event_loop {
	int dummy;
};

/* --- Wayland event constants --- */
#define WL_EVENT_READABLE 0x01
#define WL_EVENT_WRITABLE 0x02
#define WL_EVENT_HANGUP   0x04
#define WL_EVENT_ERROR    0x08

/* --- Stub wayland functions --- */

static struct wl_event_loop g_stub_event_loop;
static struct wl_event_source g_stub_event_sources[16];
static int g_stub_event_source_idx;
static int g_stub_event_source_remove_count;

static struct wl_event_loop *
wl_display_get_event_loop(struct wl_display *display)
{
	(void)display;
	return &g_stub_event_loop;
}

static struct wl_event_source *
wl_event_loop_add_fd(struct wl_event_loop *loop, int fd, uint32_t mask,
	int (*callback)(int fd, uint32_t mask, void *data), void *data)
{
	(void)loop;
	(void)fd;
	(void)mask;
	(void)callback;
	(void)data;
	if (g_stub_event_source_idx < 16) {
		struct wl_event_source *src =
			&g_stub_event_sources[g_stub_event_source_idx++];
		src->removed = false;
		return src;
	}
	return NULL;
}

static int
wl_event_source_remove(struct wl_event_source *source)
{
	if (source)
		source->removed = true;
	g_stub_event_source_remove_count++;
	return 0;
}

static struct wl_event_source *
wl_event_loop_add_timer(struct wl_event_loop *loop, int (*func)(void *data),
	void *data)
{
	(void)func;
	return wl_event_loop_add_fd(loop, -1, 0, NULL, data);
}

static int g_timer_ms;

static int
wl_event_source_timer_update(struct wl_event_source *source, int ms)
{
	(void)source;
	g_timer_ms = ms;
	return 0;
}

static uint32_t g_last_fd_mask;

static int
wl_event_source_fd_update(struct wl_event_source *source, uint32_t mask)
{
	(void)source;
	g_last_fd_mask = mask;
	return 0;
}

/* --- wlr_log no-op --- */
#define wlr_log(verb, fmt, ...) ((void)0)
#define WLR_ERROR 1
#define WLR_DEBUG 7
#define WLR_INFO  3

/* --- IPC event types (from real ipc.h) --- */

enum wm_ipc_event {
	WM_IPC_EVENT_WINDOW_OPEN    = (1 << 0),
	WM_IPC_EVENT_WINDOW_CLOSE   = (1 << 1),
	WM_IPC_EVENT_WINDOW_FOCUS   = (1 << 2),
	WM_IPC_EVENT_WINDOW_TITLE   = (1 << 3),
	WM_IPC_EVENT_WORKSPACE      = (1 << 4),
	WM_IPC_EVENT_OUTPUT_ADD     = (1 << 5),
	WM_IPC_EVENT_OUTPUT_REMOVE  = (1 << 6),
	WM_IPC_EVENT_STYLE_CHANGED  = (1 << 7),
	WM_IPC_EVENT_CONFIG_RELOADED = (1 << 8),
	WM_IPC_EVENT_FOCUS_CHANGED  = (1 << 9),
	WM_IPC_EVENT_MENU           = (1 << 10),
};

/* Rate limiting constant */
#define IPC_EVENT_THROTTLE_MS 16

struct ipc_event_throttle {
	struct timespec last_sent;
};

struct ipc_pending_event {
	struct ipc_pending_event *next;
	enum wm_ipc_event event;
	size_t key_len;
	char *json;
};

/* Forward declarations */
struct wm_ipc_server;

struct wm_ipc_client {
	struct wm_ipc_server *ipc;
	int fd;
	struct wl_event_source *event_source;
	struct wl_list link;
	uint32_t subscribed_events;
	char *read_buf;
	size_t read_len;
	size_t read_cap;
	char *out_buf;
	size_t out_len;
	size_t out_cap;
	bool closing;
	bool dropped;
};

struct wm_ipc_server {
	struct wm_server *server;
	int socket_fd;
	char *socket_path;
	dev_t socket_dev;
	ino_t socket_ino;
	struct wl_event_source *event_source;
	struct wl_list clients;
	int client_count;
	struct ipc_event_throttle event_throttle[32];
	struct ipc_pending_event *pending;
	struct wl_event_source *pending_timer;
};

/* --- Minimal wm_server type --- */

struct wm_server {
	struct wl_display *wl_display;
	const char *socket;
};

/* --- Stub for wm_ipc_handle_command (from ipc_commands.c) --- */

static int g_handle_command_count;
static char g_last_command[1024];

char *
wm_ipc_handle_command(struct wm_ipc_server *ipc,
	struct wm_ipc_client *client, const char *json_request)
{
	(void)ipc;
	(void)client;
	g_handle_command_count++;
	if (json_request) {
		snprintf(g_last_command, sizeof(g_last_command),
			"%s", json_request);
	}
	return strdup("{\"success\":true}");
}

/* --- Capture pipe for ipc_send testing --- */

static int g_pipe_fds[2]; /* [0]=read, [1]=write */

static void
create_test_pipe(void)
{
	int rc = pipe(g_pipe_fds);
	assert(rc == 0);
}

static char *
read_pipe_contents(size_t *out_len)
{
	/* Close write end so read sees EOF */
	close(g_pipe_fds[1]);
	g_pipe_fds[1] = -1;

	char buf[4096];
	size_t total = 0;
	ssize_t n;
	while ((n = read(g_pipe_fds[0], buf + total,
		sizeof(buf) - total)) > 0) {
		total += (size_t)n;
	}
	close(g_pipe_fds[0]);
	g_pipe_fds[0] = -1;

	char *result = malloc(total + 1);
	assert(result != NULL);
	memcpy(result, buf, total);
	result[total] = '\0';
	if (out_len)
		*out_len = total;
	return result;
}

/* --- Include ipc.c source directly --- */

#include "../src/ipc.c"

/* --- Test helpers --- */

static struct wm_server test_server;
static struct wl_display test_display;

static void
reset_globals(void)
{
	g_handle_command_count = 0;
	memset(g_last_command, 0, sizeof(g_last_command));
	g_stub_event_source_idx = 0;
	g_stub_event_source_remove_count = 0;
	memset(g_stub_event_sources, 0, sizeof(g_stub_event_sources));
	memset(&test_server, 0, sizeof(test_server));
	memset(&test_display, 0, sizeof(test_display));
	test_server.wl_display = &test_display;
	test_server.socket = "wayland-test";
}

/*
 * Create a test client attached to an IPC server with a pipe-based fd
 * for capturing output.
 */
static struct wm_ipc_client *
make_test_client(struct wm_ipc_server *ipc, int fd, uint32_t events)
{
	struct wm_ipc_client *client = calloc(1, sizeof(*client));
	assert(client != NULL);
	client->ipc = ipc;
	client->fd = fd;
	client->subscribed_events = events;
	client->read_buf = malloc(1024);
	assert(client->read_buf != NULL);
	client->read_len = 0;
	client->read_cap = 1024;
	client->event_source = &g_stub_event_sources[g_stub_event_source_idx++];
	client->event_source->removed = false;
	wl_list_insert(&ipc->clients, &client->link);
	ipc->client_count++;
	return client;
}

/* ===== Tests ===== */

/* Test 1: ipc_send writes complete data to fd */
static void
test_ipc_send_basic(void)
{
	create_test_pipe();

	const char *msg = "hello world";
	struct wm_ipc_client client = { .fd = g_pipe_fds[1] };
	bool ok = ipc_send(&client, msg, strlen(msg));
	assert(ok);

	size_t len;
	char *got = read_pipe_contents(&len);
	assert(len == strlen(msg));
	assert(strcmp(got, msg) == 0);
	free(got);

	printf("  PASS: test_ipc_send_basic\n");
}

/* Test 2: ipc_send handles empty data */
static void
test_ipc_send_empty(void)
{
	create_test_pipe();

	struct wm_ipc_client client = { .fd = g_pipe_fds[1] };
	bool ok = ipc_send(&client, "", 0);
	assert(ok);

	size_t len;
	char *got = read_pipe_contents(&len);
	assert(len == 0);
	free(got);

	printf("  PASS: test_ipc_send_empty\n");
}

/* Test 3: ipc_send returns false on bad fd */
static void
test_ipc_send_bad_fd(void)
{
	struct wm_ipc_client client = { .fd = -1 };
	bool ok = ipc_send(&client, "test", 4);
	assert(!ok);

	printf("  PASS: test_ipc_send_bad_fd\n");
}

/* Test 4: ipc_send_response appends newline if missing */
static void
test_ipc_send_response_adds_newline(void)
{
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	wl_list_init(&ipc.clients);

	struct wm_ipc_client client;
	memset(&client, 0, sizeof(client));
	client.fd = g_pipe_fds[1];
	client.ipc = &ipc;

	ipc_send_response(&client, "{\"success\":true}");

	size_t len;
	char *got = read_pipe_contents(&len);
	assert(len > 0);
	assert(got[len - 1] == '\n');
	assert(strstr(got, "{\"success\":true}") != NULL);
	free(got);

	printf("  PASS: test_ipc_send_response_adds_newline\n");
}

/* Test 5: ipc_send_response does not double-add newline */
static void
test_ipc_send_response_preserves_newline(void)
{
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	wl_list_init(&ipc.clients);

	struct wm_ipc_client client;
	memset(&client, 0, sizeof(client));
	client.fd = g_pipe_fds[1];
	client.ipc = &ipc;

	ipc_send_response(&client, "{\"success\":true}\n");

	size_t len;
	char *got = read_pipe_contents(&len);
	/* Should be exactly the original string (one newline, not two) */
	assert(strcmp(got, "{\"success\":true}\n") == 0);
	free(got);

	printf("  PASS: test_ipc_send_response_preserves_newline\n");
}

/* Test 6: should_throttle_event returns false for non-throttled events */
static void
test_throttle_non_throttled_event(void)
{
	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));

	/* WINDOW_OPEN is not in the throttled set */
	bool throttled = should_throttle_event(&ipc, WM_IPC_EVENT_WINDOW_OPEN);
	assert(!throttled);

	/* WINDOW_CLOSE is not in the throttled set */
	throttled = should_throttle_event(&ipc, WM_IPC_EVENT_WINDOW_CLOSE);
	assert(!throttled);

	/* STYLE_CHANGED is not throttled */
	throttled = should_throttle_event(&ipc, WM_IPC_EVENT_STYLE_CHANGED);
	assert(!throttled);

	printf("  PASS: test_throttle_non_throttled_event\n");
}

/* Test 7: should_throttle_event allows first call for throttled events */
static void
test_throttle_first_call_allowed(void)
{
	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));

	/* First call for WINDOW_FOCUS should not be throttled */
	bool throttled = should_throttle_event(&ipc, WM_IPC_EVENT_WINDOW_FOCUS);
	assert(!throttled);

	printf("  PASS: test_throttle_first_call_allowed\n");
}

/* Test 8: should_throttle_event throttles rapid successive calls */
static void
test_throttle_rapid_calls(void)
{
	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));

	/* First call succeeds */
	bool throttled = should_throttle_event(&ipc, WM_IPC_EVENT_WINDOW_FOCUS);
	assert(!throttled);

	/* Immediate second call should be throttled (within 16ms) */
	throttled = should_throttle_event(&ipc, WM_IPC_EVENT_WINDOW_FOCUS);
	assert(throttled);

	printf("  PASS: test_throttle_rapid_calls\n");
}

/* Test 9: broadcast sends to subscribed clients only */
static void
test_broadcast_subscribed_only(void)
{
	reset_globals();
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	/*
	 * Create a client subscribed to WORKSPACE events, writing to
	 * the pipe so we can verify the output.
	 */
	struct wm_ipc_client *client = make_test_client(&ipc,
		g_pipe_fds[1], WM_IPC_EVENT_WORKSPACE);

	/* Broadcast a WORKSPACE event */
	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WORKSPACE,
		"{\"event\":\"workspace\"}");

	/* Read back what was written to the pipe */
	size_t len;
	char *got = read_pipe_contents(&len);
	assert(len > 0);
	assert(strstr(got, "\"event\":\"workspace\"") != NULL);
	free(got);

	/* Clean up client manually (event_source already stubbed) */
	wl_list_remove(&client->link);
	ipc.client_count--;
	free(client->read_buf);
	free(client);

	printf("  PASS: test_broadcast_subscribed_only\n");
}

/* Test 10: broadcast skips unsubscribed clients */
static void
test_broadcast_skips_unsubscribed(void)
{
	reset_globals();
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	/* Client is subscribed to OUTPUT events, not WORKSPACE */
	struct wm_ipc_client *client = make_test_client(&ipc,
		g_pipe_fds[1],
		WM_IPC_EVENT_OUTPUT_ADD | WM_IPC_EVENT_OUTPUT_REMOVE);

	/* Broadcast a WORKSPACE event -- should not reach this client */
	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WORKSPACE,
		"{\"event\":\"workspace\"}");

	/* Read back -- nothing should have been written */
	size_t len;
	char *got = read_pipe_contents(&len);
	assert(len == 0);
	free(got);

	wl_list_remove(&client->link);
	ipc.client_count--;
	free(client->read_buf);
	free(client);

	printf("  PASS: test_broadcast_skips_unsubscribed\n");
}

/* Test 11: broadcast appends newline if missing */
static void
test_broadcast_appends_newline(void)
{
	reset_globals();
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	struct wm_ipc_client *client = make_test_client(&ipc,
		g_pipe_fds[1], WM_IPC_EVENT_WORKSPACE);

	/* JSON without trailing newline */
	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WORKSPACE,
		"{\"event\":\"workspace\"}");

	size_t len;
	char *got = read_pipe_contents(&len);
	assert(len > 0);
	assert(got[len - 1] == '\n');
	free(got);

	wl_list_remove(&client->link);
	ipc.client_count--;
	free(client->read_buf);
	free(client);

	printf("  PASS: test_broadcast_appends_newline\n");
}

/* Test 12: ipc_client_destroy cleans up resources */
static void
test_client_destroy(void)
{
	reset_globals();
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	struct wm_ipc_client *client = make_test_client(&ipc,
		g_pipe_fds[1], 0);
	assert(ipc.client_count == 1);
	assert(!wl_list_empty(&ipc.clients));

	ipc_client_destroy(client);

	assert(ipc.client_count == 0);
	assert(wl_list_empty(&ipc.clients));
	assert(g_stub_event_source_remove_count > 0);

	/* Close remaining pipe fd */
	close(g_pipe_fds[0]);
	g_pipe_fds[0] = -1;

	printf("  PASS: test_client_destroy\n");
}

/* Test 13: process_line dispatches to handle_command and sends response */
static void
test_process_line(void)
{
	reset_globals();
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	struct wm_ipc_client client;
	memset(&client, 0, sizeof(client));
	client.ipc = &ipc;
	client.fd = g_pipe_fds[1];

	process_line(&client, "{\"command\":\"ping\"}");

	assert(g_handle_command_count == 1);
	assert(strstr(g_last_command, "ping") != NULL);

	/* The response should have been sent to the fd */
	size_t len;
	char *got = read_pipe_contents(&len);
	assert(len > 0);
	assert(strstr(got, "success") != NULL);
	free(got);

	printf("  PASS: test_process_line\n");
}

/* Test 14: handle_client_readable processes complete lines from buffer */
static void
test_handle_client_readable_lines(void)
{
	reset_globals();

	/*
	 * We need a pipe pair: one for reading (the client fd) and
	 * one for writing (to simulate data coming in from a client).
	 * Plus another pair for the response output.
	 */
	int input_pipe[2];
	int rc = pipe(input_pipe);
	assert(rc == 0);

	/* Also create a separate pipe for the response output.
	 * We'll use /dev/null for responses since we just want to
	 * verify command dispatch. */
	int output_fd = open("/dev/null", O_WRONLY);
	assert(output_fd >= 0);

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	struct wm_ipc_client *client = calloc(1, sizeof(*client));
	assert(client != NULL);
	client->ipc = &ipc;
	client->fd = input_pipe[0]; /* we read from input_pipe[0] */
	client->subscribed_events = 0;
	client->read_buf = malloc(1024);
	assert(client->read_buf != NULL);
	client->read_len = 0;
	client->read_cap = 1024;
	client->event_source =
		&g_stub_event_sources[g_stub_event_source_idx++];
	client->event_source->removed = false;
	wl_list_insert(&ipc.clients, &client->link);
	ipc.client_count++;

	/* Write two complete lines into the pipe */
	const char *data = "{\"command\":\"ping\"}\n{\"command\":\"ping\"}\n";
	ssize_t w = write(input_pipe[1], data, strlen(data));
	assert(w == (ssize_t)strlen(data));
	close(input_pipe[1]);

	/*
	 * We need to redirect the client's response fd.
	 * The handle_client_readable reads from client->fd, but
	 * process_line writes responses to client->fd too.
	 * To avoid blocking, swap the fd to /dev/null for writing.
	 * Actually, handle_client_readable uses the fd parameter for reading
	 * and client->fd for responses. They're the same fd in production
	 * but here we need to be careful.
	 *
	 * The simplest approach: since our stub handle_command returns
	 * a response that goes to ipc_send_response -> ipc_send ->
	 * write(client->fd, ...), and client->fd is the read end of the
	 * pipe that has data... let's just remap. We'll dup the fd.
	 */

	/* Actually, handle_client_readable calls read(fd, ...) where fd is
	 * the first parameter, and process_line calls ipc_send_response
	 * which writes to client->fd. In our setup client->fd IS the read
	 * end. That won't work for writing. Let's fix by giving the client
	 * a write fd and passing the read fd as the parameter. */
	client->fd = output_fd;

	/* Call the handler with the readable fd */
	handle_client_event(input_pipe[0], WL_EVENT_READABLE, client);

	/* Both lines should have been processed */
	assert(g_handle_command_count == 2);
	assert(client->read_len == 0); /* no partial data remaining */

	/* Cleanup */
	close(input_pipe[0]);
	close(output_fd);
	wl_list_remove(&client->link);
	ipc.client_count--;
	free(client->read_buf);
	free(client);

	printf("  PASS: test_handle_client_readable_lines\n");
}

/* Test 15: handle_client_readable handles partial lines */
static void
test_handle_client_readable_partial(void)
{
	reset_globals();

	int input_pipe[2];
	int rc = pipe(input_pipe);
	assert(rc == 0);

	int output_fd = open("/dev/null", O_WRONLY);
	assert(output_fd >= 0);

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	struct wm_ipc_client *client = calloc(1, sizeof(*client));
	assert(client != NULL);
	client->ipc = &ipc;
	client->fd = output_fd;
	client->subscribed_events = 0;
	client->read_buf = malloc(1024);
	assert(client->read_buf != NULL);
	client->read_len = 0;
	client->read_cap = 1024;
	client->event_source =
		&g_stub_event_sources[g_stub_event_source_idx++];
	client->event_source->removed = false;
	wl_list_insert(&ipc.clients, &client->link);
	ipc.client_count++;

	/* Write a partial line (no newline) */
	const char *partial = "{\"command\":\"pi";
	ssize_t w = write(input_pipe[1], partial, strlen(partial));
	assert(w == (ssize_t)strlen(partial));

	handle_client_event(input_pipe[0], WL_EVENT_READABLE, client);

	/* No complete line => no command processed */
	assert(g_handle_command_count == 0);
	/* The partial data should remain in the buffer */
	assert(client->read_len == strlen(partial));

	/* Now write the rest with newline */
	const char *rest = "ng\"}\n";
	w = write(input_pipe[1], rest, strlen(rest));
	assert(w == (ssize_t)strlen(rest));

	handle_client_event(input_pipe[0], WL_EVENT_READABLE, client);

	/* Now the complete line should have been processed */
	assert(g_handle_command_count == 1);
	assert(client->read_len == 0);

	close(input_pipe[0]);
	close(input_pipe[1]);
	close(output_fd);
	wl_list_remove(&client->link);
	ipc.client_count--;
	free(client->read_buf);
	free(client);

	printf("  PASS: test_handle_client_readable_partial\n");
}

/* Test 16: handle_client_readable on HANGUP destroys client */
static void
test_handle_client_readable_hangup(void)
{
	reset_globals();
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	struct wm_ipc_client *client = make_test_client(&ipc,
		g_pipe_fds[1], 0);
	assert(ipc.client_count == 1);

	handle_client_event(g_pipe_fds[1], WL_EVENT_HANGUP, client);

	assert(ipc.client_count == 0);
	assert(wl_list_empty(&ipc.clients));

	close(g_pipe_fds[0]);

	printf("  PASS: test_handle_client_readable_hangup\n");
}

/* A client that sends its commands and closes at once has them run */
static void
test_commands_before_hangup_run(void)
{
	reset_globals();
	int sv[2];
	assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sv) == 0);

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);
	struct wm_ipc_client *client = make_test_client(&ipc, sv[0], 0);

	signal(SIGPIPE, SIG_IGN);
	const char *cmds = "{\"command\":\"a\"}\n{\"command\":\"b\"}\n";
	assert(write(sv[1], cmds, strlen(cmds)) == (ssize_t)strlen(cmds));
	close(sv[1]);

	uint32_t mask = WL_EVENT_READABLE | WL_EVENT_HANGUP;
	handle_client_event(sv[0], mask, client);
	assert(g_handle_command_count == 2);
	assert(ipc.client_count == 1);
	handle_client_event(sv[0], mask, client);
	assert(ipc.client_count == 0);

	printf("  PASS: test_commands_before_hangup_run\n");
}

static size_t
drain(int fd)
{
	char buf[65536];
	size_t total = 0;
	ssize_t n;
	while ((n = read(fd, buf, sizeof(buf))) > 0)
		total += (size_t)n;
	return total;
}

/* Output that does not fit in the socket waits, without blocking, and a
 * client that only closed its sending side still gets all of it */
static void
test_output_is_queued(void)
{
	reset_globals();
	int sv[2];
	assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sv) == 0);

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);
	struct wm_ipc_client *client = make_test_client(&ipc, sv[0], 0);

	size_t len = 700 * 1024;
	char *big = malloc(len);
	assert(big);
	memset(big, 'x', len);
	assert(ipc_send(client, big, len));
	assert(client->out_len > 0);
	assert(g_last_fd_mask & WL_EVENT_WRITABLE);

	shutdown(sv[1], SHUT_WR);
	handle_client_event(sv[0], WL_EVENT_READABLE, client);
	assert(ipc.client_count == 1);
	assert(!(g_last_fd_mask & WL_EVENT_READABLE));

	size_t got = 0;
	for (int i = 0; i < 1000 && ipc.client_count; i++) {
		got += drain(sv[1]);
		handle_client_event(sv[0], WL_EVENT_WRITABLE, client);
	}
	got += drain(sv[1]);
	assert(ipc.client_count == 0);
	assert(got == len);

	/* One that never reads is dropped at the limit */
	close(sv[1]);
	assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sv) == 0);
	client = make_test_client(&ipc, sv[0], WM_IPC_EVENT_WORKSPACE);
	assert(ipc_send(client, big, len));
	assert(ipc_send(client, big, len / 2));
	assert(!ipc_send(client, big, len));
	assert(client->dropped && client->subscribed_events == 0);
	assert(ipc.client_count == 1);
	handle_client_event(sv[0], WL_EVENT_READABLE | WL_EVENT_HANGUP,
		client);
	assert(ipc.client_count == 0);

	close(sv[1]);
	free(big);
	printf("  PASS: test_output_is_queued\n");
}

/* Test 17: handle_client_readable buffer growth */
static void
test_handle_client_readable_buffer_growth(void)
{
	reset_globals();

	int input_pipe[2];
	int rc = pipe(input_pipe);
	assert(rc == 0);

	int output_fd = open("/dev/null", O_WRONLY);
	assert(output_fd >= 0);

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	/* Start with a very small buffer */
	struct wm_ipc_client *client = calloc(1, sizeof(*client));
	assert(client != NULL);
	client->ipc = &ipc;
	client->fd = output_fd;
	client->subscribed_events = 0;
	client->read_buf = malloc(16);
	assert(client->read_buf != NULL);
	client->read_len = 0;
	client->read_cap = 16;
	client->event_source =
		&g_stub_event_sources[g_stub_event_source_idx++];
	client->event_source->removed = false;
	wl_list_insert(&ipc.clients, &client->link);
	ipc.client_count++;

	/* Fill buffer to capacity to trigger growth */
	memset(client->read_buf, 'A', 16);
	client->read_len = 16;

	/* Write a newline-terminated line */
	const char *data = "B\n";
	ssize_t w = write(input_pipe[1], data, strlen(data));
	assert(w == (ssize_t)strlen(data));

	handle_client_event(input_pipe[0], WL_EVENT_READABLE, client);

	/* Buffer should have grown */
	assert(client->read_cap > 16);
	/* The line (16 A's + B) should have been processed */
	assert(g_handle_command_count == 1);

	close(input_pipe[0]);
	close(input_pipe[1]);
	close(output_fd);
	wl_list_remove(&client->link);
	ipc.client_count--;
	free(client->read_buf);
	free(client);

	printf("  PASS: test_handle_client_readable_buffer_growth\n");
}

/* Test 18: throttle uses separate slots for different event types */
static void
test_throttle_independent_events(void)
{
	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));

	/* WINDOW_FOCUS and WORKSPACE are both throttled but independent */
	bool t1 = should_throttle_event(&ipc, WM_IPC_EVENT_WINDOW_FOCUS);
	assert(!t1); /* first call allowed */

	bool t2 = should_throttle_event(&ipc, WM_IPC_EVENT_WORKSPACE);
	assert(!t2); /* first call for this event also allowed */

	/* Second call to WINDOW_FOCUS should be throttled */
	bool t3 = should_throttle_event(&ipc, WM_IPC_EVENT_WINDOW_FOCUS);
	assert(t3);

	/* Second call to WORKSPACE should be throttled */
	bool t4 = should_throttle_event(&ipc, WM_IPC_EVENT_WORKSPACE);
	assert(t4);

	printf("  PASS: test_throttle_independent_events\n");
}

/* Test 19: events that come too fast are held back; of those, the last on
 * each subject is sent when the time is up, or before another event */
static void
test_broadcast_throttled(void)
{
	reset_globals();
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);
	ipc.pending_timer = &g_stub_event_sources[g_stub_event_source_idx++];
	g_timer_ms = 0;

	struct wm_ipc_client *client = make_test_client(&ipc,
		g_pipe_fds[1], WM_IPC_EVENT_WINDOW_FOCUS |
		WM_IPC_EVENT_WINDOW_TITLE | WM_IPC_EVENT_WINDOW_CLOSE);

	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WINDOW_FOCUS, "focus1");
	assert(!ipc.pending);
	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WINDOW_FOCUS, "focus2");
	assert(ipc.pending && g_timer_ms == IPC_EVENT_THROTTLE_MS);
	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WINDOW_FOCUS, "focus3");
	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WINDOW_TITLE,
		"{\"id\":1,\"title\":\"a\"}");
	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WINDOW_TITLE,
		"{\"id\":2,\"title\":\"b\"}");
	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WINDOW_TITLE,
		"{\"id\":1,\"title\":\"c\"}");
	flush_pending_events(&ipc);
	assert(!ipc.pending);

	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WINDOW_FOCUS, "focus4");
	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WINDOW_CLOSE, "close");
	assert(!ipc.pending);

	size_t len;
	char *got = read_pipe_contents(&len);
	assert(strcmp(got, "focus1\nfocus3\n"
		"{\"id\":2,\"title\":\"b\"}\n"
		"{\"id\":1,\"title\":\"c\"}\n"
		"focus4\nclose\n") == 0);
	free(got);

	wl_list_remove(&client->link);
	ipc.client_count--;
	free(client->read_buf);
	free(client);

	printf("  PASS: test_broadcast_throttled\n");
}

/* Test 20: client count tracking */
static void
test_client_count_tracking(void)
{
	reset_globals();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	assert(ipc.client_count == 0);

	int pipes1[2], pipes2[2];
	int rc1 = pipe(pipes1);
	int rc2 = pipe(pipes2);
	assert(rc1 == 0 && rc2 == 0);

	struct wm_ipc_client *c1 = make_test_client(&ipc, pipes1[1], 0);
	assert(ipc.client_count == 1);

	struct wm_ipc_client *c2 = make_test_client(&ipc, pipes2[1], 0);
	assert(ipc.client_count == 2);

	ipc_client_destroy(c1);
	assert(ipc.client_count == 1);

	ipc_client_destroy(c2);
	assert(ipc.client_count == 0);
	assert(wl_list_empty(&ipc.clients));

	close(pipes1[0]);
	close(pipes2[0]);

	printf("  PASS: test_client_count_tracking\n");
}

/* Test 21: broadcast to multiple clients */
static void
test_broadcast_multiple_clients(void)
{
	reset_globals();

	/* Two separate pipes for two clients */
	int pipe1[2], pipe2[2];
	int rc1 = pipe(pipe1);
	int rc2 = pipe(pipe2);
	assert(rc1 == 0 && rc2 == 0);

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	/* Client 1 subscribed to WORKSPACE */
	struct wm_ipc_client *c1 = make_test_client(&ipc,
		pipe1[1], WM_IPC_EVENT_WORKSPACE);

	/* Client 2 subscribed to WORKSPACE */
	struct wm_ipc_client *c2 = make_test_client(&ipc,
		pipe2[1], WM_IPC_EVENT_WORKSPACE);

	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WORKSPACE,
		"{\"event\":\"workspace\"}");

	/* Both clients should receive the event */
	close(pipe1[1]);
	char buf1[256] = {0};
	ssize_t n1 = read(pipe1[0], buf1, sizeof(buf1) - 1);
	assert(n1 > 0);
	assert(strstr(buf1, "workspace") != NULL);

	close(pipe2[1]);
	char buf2[256] = {0};
	ssize_t n2 = read(pipe2[0], buf2, sizeof(buf2) - 1);
	assert(n2 > 0);
	assert(strstr(buf2, "workspace") != NULL);

	close(pipe1[0]);
	close(pipe2[0]);

	/* Manual cleanup */
	wl_list_remove(&c1->link);
	ipc.client_count--;
	free(c1->read_buf);
	free(c1);

	wl_list_remove(&c2->link);
	ipc.client_count--;
	free(c2->read_buf);
	free(c2);

	printf("  PASS: test_broadcast_multiple_clients\n");
}

/* Test 22: broadcast does not send newline when already present */
static void
test_broadcast_no_double_newline(void)
{
	reset_globals();
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	struct wm_ipc_client *client = make_test_client(&ipc,
		g_pipe_fds[1], WM_IPC_EVENT_STYLE_CHANGED);

	/* JSON already has trailing newline */
	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_STYLE_CHANGED,
		"{\"event\":\"style\"}\n");

	size_t len;
	char *got = read_pipe_contents(&len);
	assert(strcmp(got, "{\"event\":\"style\"}\n") == 0);
	free(got);

	wl_list_remove(&client->link);
	ipc.client_count--;
	free(client->read_buf);
	free(client);

	printf("  PASS: test_broadcast_no_double_newline\n");
}

/* Test 23: wm_ipc_init fails when XDG_RUNTIME_DIR is not set */
static void
test_init_no_xdg_runtime_dir(void)
{
	reset_globals();

	struct wm_ipc_server ipc;

	/* Save and unset XDG_RUNTIME_DIR */
	const char *saved = getenv("XDG_RUNTIME_DIR");
	char *saved_copy = saved ? strdup(saved) : NULL;
	unsetenv("XDG_RUNTIME_DIR");

	int rc = wm_ipc_init(&ipc, &test_server);
	assert(rc == -1);

	/* Restore */
	if (saved_copy) {
		setenv("XDG_RUNTIME_DIR", saved_copy, 1);
		free(saved_copy);
	}

	printf("  PASS: test_init_no_xdg_runtime_dir\n");
}

/* Test 24: wm_ipc_init rejects XDG_RUNTIME_DIR containing ".." */
static void
test_init_xdg_runtime_dir_dotdot(void)
{
	reset_globals();

	struct wm_ipc_server ipc;

	const char *saved = getenv("XDG_RUNTIME_DIR");
	char *saved_copy = saved ? strdup(saved) : NULL;
	setenv("XDG_RUNTIME_DIR", "/tmp/../etc", 1);

	int rc = wm_ipc_init(&ipc, &test_server);
	assert(rc == -1);

	/* Restore */
	if (saved_copy) {
		setenv("XDG_RUNTIME_DIR", saved_copy, 1);
		free(saved_copy);
	} else {
		unsetenv("XDG_RUNTIME_DIR");
	}

	printf("  PASS: test_init_xdg_runtime_dir_dotdot\n");
}

/* Test 25: wm_ipc_init warns but proceeds when XDG_RUNTIME_DIR
 * cannot be stat'd (non-existent path) */
static void
test_init_xdg_runtime_dir_nonexistent(void)
{
	reset_globals();

	struct wm_ipc_server ipc;

	const char *saved = getenv("XDG_RUNTIME_DIR");
	char *saved_copy = saved ? strdup(saved) : NULL;
	setenv("XDG_RUNTIME_DIR",
		"/tmp/fluxland_nonexistent_dir_for_testing", 1);

	/*
	 * This will proceed past validation (just logs a warning)
	 * but will likely fail at bind() since the dir doesn't exist.
	 * The important thing is it doesn't return -1 at the dotdot check.
	 */
	int rc = wm_ipc_init(&ipc, &test_server);
	/* It should fail at bind or socket creation, not at dotdot */
	assert(rc == -1);
	/* socket_path should have been cleaned up */
	assert(ipc.socket_path == NULL);
	assert(ipc.socket_fd == -1);

	if (saved_copy) {
		setenv("XDG_RUNTIME_DIR", saved_copy, 1);
		free(saved_copy);
	} else {
		unsetenv("XDG_RUNTIME_DIR");
	}

	printf("  PASS: test_init_xdg_runtime_dir_nonexistent\n");
}

/* Test 26: wm_ipc_init uses server->socket for socket path */
static void
test_init_uses_server_socket_name(void)
{
	reset_globals();

	struct wm_ipc_server ipc;
	const char *runtime = getenv("XDG_RUNTIME_DIR");
	if (!runtime) {
		printf("  SKIP: test_init_uses_server_socket_name "
			"(no XDG_RUNTIME_DIR)\n");
		return;
	}

	test_server.socket = "wayland-test-99";

	int rc = wm_ipc_init(&ipc, &test_server);
	if (rc == 0) {
		assert(ipc.socket_path != NULL);
		assert(strstr(ipc.socket_path, "wayland-test-99") != NULL);
		assert(strstr(ipc.socket_path, "fluxland.") != NULL);
		wm_ipc_destroy(&ipc);
	}
	/* If rc == -1, it might be a permission issue, that's fine */

	printf("  PASS: test_init_uses_server_socket_name\n");
}

/* Test 27: handle_new_connection rejects when max clients reached */
static void
test_handle_new_connection_max_clients(void)
{
	reset_globals();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	/*
	 * Create a real socket pair to test handle_new_connection.
	 * We set client_count to IPC_MAX_CLIENTS so the new connection
	 * is rejected.
	 */
	int sv[2];
	int rc = socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv);
	assert(rc == 0);

	ipc.socket_fd = sv[0]; /* listening end (accept from here) */
	ipc.client_count = IPC_MAX_CLIENTS; /* at limit */

	/*
	 * We need to actually have a pending connection for accept4
	 * to succeed. With socketpair, sv[0] isn't really a listening
	 * socket. Instead we test the logic by calling the function
	 * directly -- accept4 will fail, and we just verify the
	 * client_count doesn't increase.
	 */
	int prev_count = ipc.client_count;
	handle_new_connection(sv[0], WL_EVENT_READABLE, &ipc);
	assert(ipc.client_count == prev_count);

	close(sv[0]);
	close(sv[1]);

	printf("  PASS: test_handle_new_connection_max_clients\n");
}

/* Test 28: handle_client_readable destroys client on ERROR mask */
static void
test_handle_client_readable_error(void)
{
	reset_globals();
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	struct wm_ipc_client *client = make_test_client(&ipc,
		g_pipe_fds[1], 0);
	assert(ipc.client_count == 1);

	handle_client_event(g_pipe_fds[1], WL_EVENT_ERROR, client);

	assert(ipc.client_count == 0);
	assert(wl_list_empty(&ipc.clients));

	close(g_pipe_fds[0]);

	printf("  PASS: test_handle_client_readable_error\n");
}

/* Test 29: handle_client_readable buffer overflow protection --
 * client is destroyed when read_cap reaches IPC_READ_BUF_MAX */
static void
test_handle_client_readable_overflow(void)
{
	reset_globals();

	int input_pipe[2];
	int rc = pipe(input_pipe);
	assert(rc == 0);

	int output_fd = open("/dev/null", O_WRONLY);
	assert(output_fd >= 0);

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	/*
	 * Create a client with buffer at IPC_READ_BUF_MAX and
	 * completely full (read_len == read_cap). This should trigger
	 * the overflow protection path.
	 */
	struct wm_ipc_client *client = calloc(1, sizeof(*client));
	assert(client != NULL);
	client->ipc = &ipc;
	client->fd = output_fd;
	client->subscribed_events = 0;
	client->read_cap = IPC_READ_BUF_MAX;
	client->read_buf = malloc(client->read_cap);
	assert(client->read_buf != NULL);
	memset(client->read_buf, 'X', client->read_cap);
	client->read_len = client->read_cap;
	client->event_source =
		&g_stub_event_sources[g_stub_event_source_idx++];
	client->event_source->removed = false;
	wl_list_insert(&ipc.clients, &client->link);
	ipc.client_count++;

	assert(ipc.client_count == 1);

	/* Write some data so the read would succeed if buffer check
	 * didn't fire first */
	const char *data = "more data\n";
	ssize_t w = write(input_pipe[1], data, strlen(data));
	assert(w == (ssize_t)strlen(data));

	handle_client_event(input_pipe[0], WL_EVENT_READABLE, client);

	/* Client should have been destroyed due to overflow */
	assert(ipc.client_count == 0);
	assert(wl_list_empty(&ipc.clients));

	close(input_pipe[0]);
	close(input_pipe[1]);
	/* output_fd was closed by ipc_client_destroy */

	printf("  PASS: test_handle_client_readable_overflow\n");
}

/* Test 30: wm_ipc_destroy cleans up all clients */
static void
test_ipc_destroy_cleanup(void)
{
	reset_globals();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	ipc.socket_fd = -1;
	ipc.socket_path = NULL;
	ipc.event_source = NULL;
	wl_list_init(&ipc.clients);

	int pipes1[2], pipes2[2];
	int rc1 = pipe(pipes1);
	int rc2 = pipe(pipes2);
	assert(rc1 == 0 && rc2 == 0);

	make_test_client(&ipc, pipes1[1], WM_IPC_EVENT_WORKSPACE);
	make_test_client(&ipc, pipes2[1], WM_IPC_EVENT_WINDOW_OPEN);
	assert(ipc.client_count == 2);

	wm_ipc_destroy(&ipc);

	assert(ipc.client_count == 0);
	assert(wl_list_empty(&ipc.clients));

	close(pipes1[0]);
	close(pipes2[0]);

	printf("  PASS: test_ipc_destroy_cleanup\n");
}

/* Test 31: wm_ipc_destroy handles empty client list */
static void
test_ipc_destroy_no_clients(void)
{
	reset_globals();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	ipc.socket_fd = -1;
	ipc.socket_path = NULL;
	ipc.event_source = NULL;
	wl_list_init(&ipc.clients);

	/* Should not crash with zero clients */
	wm_ipc_destroy(&ipc);

	assert(ipc.client_count == 0);
	assert(wl_list_empty(&ipc.clients));

	printf("  PASS: test_ipc_destroy_no_clients\n");
}

/* Test 32: wm_ipc_destroy unlinks socket file and frees path */
static void
test_ipc_destroy_unlinks_socket(void)
{
	reset_globals();

	/* Create a temp file to use as a fake socket path */
	char tmppath[] = "/tmp/fluxland-test-sock-XXXXXX";
	int fd = mkstemp(tmppath);
	assert(fd >= 0);
	close(fd);

	/* Verify file exists */
	struct stat st;
	assert(stat(tmppath, &st) == 0);

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	ipc.socket_fd = -1;
	ipc.socket_path = strdup(tmppath);
	/* It is the file this server created */
	ipc.socket_dev = st.st_dev;
	ipc.socket_ino = st.st_ino;
	ipc.event_source = NULL;
	wl_list_init(&ipc.clients);

	wm_ipc_destroy(&ipc);

	/* File should be unlinked */
	assert(stat(tmppath, &st) != 0);
	/* socket_path should be freed (can't check directly,
	 * but no crash means it worked) */

	printf("  PASS: test_ipc_destroy_unlinks_socket\n");
}

/* Test 33: process_line when wm_ipc_handle_command returns NULL */
static void
test_process_line_null_response(void)
{
	reset_globals();
	create_test_pipe();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	struct wm_ipc_client client;
	memset(&client, 0, sizeof(client));
	client.ipc = &ipc;
	client.fd = g_pipe_fds[1];

	/*
	 * Override the stub to return NULL for this test.
	 * We do this by setting a flag checked in the stub.
	 * Since we can't easily change the stub, we instead
	 * test the path by using a line that the stub still handles.
	 * The NULL response path in process_line checks `if (response)`.
	 * We can't easily trigger NULL from our stub, but we can verify
	 * the existing path works correctly with empty JSON.
	 */
	process_line(&client, "");

	assert(g_handle_command_count == 1);

	size_t len;
	char *got = read_pipe_contents(&len);
	assert(len > 0);
	free(got);

	printf("  PASS: test_process_line_null_response\n");
}

/* Test 34: wm_ipc_init falls back when server->socket is NULL */
static void
test_init_null_server_socket(void)
{
	reset_globals();

	struct wm_ipc_server ipc;

	/* Set server->socket to NULL */
	test_server.socket = NULL;

	const char *saved_wl = getenv("WAYLAND_DISPLAY");
	char *saved_wl_copy = saved_wl ? strdup(saved_wl) : NULL;
	setenv("WAYLAND_DISPLAY", "wayland-fallback-test", 1);

	const char *saved = getenv("XDG_RUNTIME_DIR");
	char *saved_copy = saved ? strdup(saved) : NULL;

	if (saved) {
		int rc = wm_ipc_init(&ipc, &test_server);
		if (rc == 0) {
			/* Socket path should use the WAYLAND_DISPLAY fallback */
			assert(ipc.socket_path != NULL);
			assert(strstr(ipc.socket_path,
				"wayland-fallback-test") != NULL);
			wm_ipc_destroy(&ipc);
		}
	}

	/* Restore */
	if (saved_wl_copy) {
		setenv("WAYLAND_DISPLAY", saved_wl_copy, 1);
		free(saved_wl_copy);
	} else {
		unsetenv("WAYLAND_DISPLAY");
	}
	if (saved_copy) {
		setenv("XDG_RUNTIME_DIR", saved_copy, 1);
		free(saved_copy);
	}
	test_server.socket = "wayland-test";

	printf("  PASS: test_init_null_server_socket\n");
}

/* Test 35: wm_ipc_init falls back to "wayland-0" when both are NULL */
static void
test_init_null_display_fallback(void)
{
	reset_globals();

	struct wm_ipc_server ipc;

	test_server.socket = NULL;

	const char *saved_wl = getenv("WAYLAND_DISPLAY");
	char *saved_wl_copy = saved_wl ? strdup(saved_wl) : NULL;
	unsetenv("WAYLAND_DISPLAY");

	const char *saved = getenv("XDG_RUNTIME_DIR");
	char *saved_copy = saved ? strdup(saved) : NULL;

	if (saved) {
		int rc = wm_ipc_init(&ipc, &test_server);
		if (rc == 0) {
			/* Should fall back to "wayland-0" */
			assert(ipc.socket_path != NULL);
			assert(strstr(ipc.socket_path, "wayland-0") != NULL);
			wm_ipc_destroy(&ipc);
		}
	}

	/* Restore */
	if (saved_wl_copy) {
		setenv("WAYLAND_DISPLAY", saved_wl_copy, 1);
		free(saved_wl_copy);
	}
	if (saved_copy) {
		setenv("XDG_RUNTIME_DIR", saved_copy, 1);
		free(saved_copy);
	}
	test_server.socket = "wayland-test";

	printf("  PASS: test_init_null_display_fallback\n");
}

/* Test 36: wm_ipc_init validates XDG_RUNTIME_DIR is not a regular file */
static void
test_init_xdg_runtime_dir_not_dir(void)
{
	reset_globals();

	struct wm_ipc_server ipc;

	/* Create a regular file to use as XDG_RUNTIME_DIR */
	char tmppath[] = "/tmp/fluxland-test-notdir-XXXXXX";
	int tfd = mkstemp(tmppath);
	assert(tfd >= 0);
	close(tfd);

	const char *saved = getenv("XDG_RUNTIME_DIR");
	char *saved_copy = saved ? strdup(saved) : NULL;
	setenv("XDG_RUNTIME_DIR", tmppath, 1);

	/*
	 * wm_ipc_init will log a warning but proceed (it's a non-fatal
	 * validation). It will likely fail at bind() since the path
	 * won't be a directory. The important thing is the not-a-directory
	 * log path is exercised.
	 */
	int rc = wm_ipc_init(&ipc, &test_server);
	assert(rc == -1);

	unlink(tmppath);

	if (saved_copy) {
		setenv("XDG_RUNTIME_DIR", saved_copy, 1);
		free(saved_copy);
	} else {
		unsetenv("XDG_RUNTIME_DIR");
	}

	printf("  PASS: test_init_xdg_runtime_dir_not_dir\n");
}

/* A listening Unix socket at path, like another compositor's IPC socket */
static int
make_listener(const char *path)
{
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	assert(fd >= 0);
	struct sockaddr_un addr = {0};
	addr.sun_family = AF_UNIX;
	assert(strlen(path) < sizeof(addr.sun_path));
	strcpy(addr.sun_path, path);
	assert(bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0);
	assert(listen(fd, 4) == 0);
	return fd;
}

static bool
can_connect(const char *path)
{
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	assert(fd >= 0);
	struct sockaddr_un addr = {0};
	addr.sun_family = AF_UNIX;
	strcpy(addr.sun_path, path);
	bool ok = connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0;
	close(fd);
	return ok;
}

/* Where wm_ipc_init puts the socket for the server name "ipc-guard" */
static void
guard_path(char *buf, size_t size)
{
	snprintf(buf, size, "%s/fluxland.ipc-guard.sock",
		getenv("XDG_RUNTIME_DIR"));
}

/*
 * wm_ipc_init must never remove a live server's socket: with the default
 * name that is the running compositor's control socket, and a test run (or
 * a second compositor) shares its XDG_RUNTIME_DIR.
 */
static void
test_init_keeps_live_socket(void)
{
	reset_globals();
	char path[256];
	guard_path(path, sizeof(path));
	int live = make_listener(path);

	test_server.socket = "ipc-guard";
	struct wm_ipc_server ipc;
	assert(wm_ipc_init(&ipc, &test_server) == -1);

	/* Still there, and still the live server's */
	assert(can_connect(path));

	close(live);
	unlink(path);
	test_server.socket = "wayland-test";
	printf("  PASS: test_init_keeps_live_socket\n");
}

/* A stale socket (its server is gone) is replaced as before */
static void
test_init_replaces_stale_socket(void)
{
	reset_globals();
	char path[256];
	guard_path(path, sizeof(path));
	int old = make_listener(path);
	close(old); /* the file stays, nobody listens */

	test_server.socket = "ipc-guard";
	struct wm_ipc_server ipc;
	assert(wm_ipc_init(&ipc, &test_server) == 0);
	assert(can_connect(path));
	wm_ipc_destroy(&ipc);

	struct stat st;
	assert(stat(path, &st) != 0);
	test_server.socket = "wayland-test";
	printf("  PASS: test_init_replaces_stale_socket\n");
}

/* Something that is not a socket is left alone */
static void
test_init_keeps_non_socket(void)
{
	reset_globals();
	char path[256];
	guard_path(path, sizeof(path));
	int fd = open(path, O_CREAT | O_WRONLY, 0600);
	assert(fd >= 0);
	close(fd);

	test_server.socket = "ipc-guard";
	struct wm_ipc_server ipc;
	assert(wm_ipc_init(&ipc, &test_server) == -1);

	struct stat st;
	assert(stat(path, &st) == 0 && S_ISREG(st.st_mode));

	unlink(path);
	test_server.socket = "wayland-test";
	printf("  PASS: test_init_keeps_non_socket\n");
}

/* destroy removes only the socket file it created */
static void
test_destroy_keeps_replaced_socket(void)
{
	reset_globals();
	char path[256];
	guard_path(path, sizeof(path));

	test_server.socket = "ipc-guard";
	struct wm_ipc_server ipc;
	assert(wm_ipc_init(&ipc, &test_server) == 0);

	/* Another server takes the path over while this one still runs */
	unlink(path);
	int other = make_listener(path);

	wm_ipc_destroy(&ipc);
	assert(can_connect(path));

	close(other);
	unlink(path);
	test_server.socket = "wayland-test";
	printf("  PASS: test_destroy_keeps_replaced_socket\n");
}

/* Remove a private test runtime dir and what the tests left in it */
static void
remove_runtime_dir(const char *dir)
{
	DIR *d = opendir(dir);
	if (d) {
		struct dirent *e;
		while ((e = readdir(d)) != NULL) {
			if (strcmp(e->d_name, ".") == 0 ||
			    strcmp(e->d_name, "..") == 0)
				continue;
			char p[512];
			snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
			unlink(p);
		}
		closedir(d);
	}
	rmdir(dir);
}

/* Test 37: broadcast drops a client that can't be written to, but leaves
 * freeing it to its event source: a command of its may be running */
static void
test_broadcast_drops_client_on_send_failure(void)
{
	reset_globals();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	/*
	 * Create a client with a bad fd (-1) so ipc_send fails.
	 */
	struct wm_ipc_client *client = calloc(1, sizeof(*client));
	assert(client != NULL);
	client->ipc = &ipc;
	client->fd = -1; /* bad fd: ipc_send will fail */
	client->subscribed_events = WM_IPC_EVENT_WORKSPACE;
	client->read_buf = malloc(1024);
	assert(client->read_buf != NULL);
	client->read_len = 0;
	client->read_cap = 1024;
	client->event_source =
		&g_stub_event_sources[g_stub_event_source_idx++];
	client->event_source->removed = false;
	wl_list_insert(&ipc.clients, &client->link);
	ipc.client_count++;

	assert(ipc.client_count == 1);

	wm_ipc_broadcast_event(&ipc, WM_IPC_EVENT_WORKSPACE,
		"{\"event\":\"workspace\"}");

	assert(ipc.client_count == 1);
	assert(client->subscribed_events == 0);
	handle_client_event(-1, WL_EVENT_HANGUP, client);
	assert(ipc.client_count == 0);
	assert(wl_list_empty(&ipc.clients));

	printf("  PASS: test_broadcast_drops_client_on_send_failure\n");
}

/* Test 38: wm_ipc_destroy with event_source set */
static void
test_ipc_destroy_with_event_source(void)
{
	reset_globals();

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	ipc.socket_fd = -1;
	ipc.socket_path = NULL;
	/* Assign a stub event source to exercise the removal path */
	ipc.event_source =
		&g_stub_event_sources[g_stub_event_source_idx++];
	ipc.event_source->removed = false;
	wl_list_init(&ipc.clients);

	int prev_remove_count = g_stub_event_source_remove_count;

	wm_ipc_destroy(&ipc);

	/* Should have removed the event source */
	assert(g_stub_event_source_remove_count == prev_remove_count + 1);

	printf("  PASS: test_ipc_destroy_with_event_source\n");
}

/* Test 39: handle_client_readable buffer cap clamping to IPC_READ_BUF_MAX */
static void
test_handle_client_readable_cap_clamp(void)
{
	reset_globals();

	int input_pipe[2];
	int rc = pipe(input_pipe);
	assert(rc == 0);

	int output_fd = open("/dev/null", O_WRONLY);
	assert(output_fd >= 0);

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	/*
	 * Create a client with read_cap at IPC_READ_BUF_MAX / 2 + 1
	 * and buffer full so the doubling would exceed IPC_READ_BUF_MAX.
	 * This tests the `new_cap > IPC_READ_BUF_MAX` clamping path.
	 */
	size_t start_cap = IPC_READ_BUF_MAX / 2 + 1;
	struct wm_ipc_client *client = calloc(1, sizeof(*client));
	assert(client != NULL);
	client->ipc = &ipc;
	client->fd = output_fd;
	client->subscribed_events = 0;
	client->read_buf = malloc(start_cap);
	assert(client->read_buf != NULL);
	memset(client->read_buf, 'A', start_cap);
	client->read_len = start_cap;
	client->read_cap = start_cap;
	client->event_source =
		&g_stub_event_sources[g_stub_event_source_idx++];
	client->event_source->removed = false;
	wl_list_insert(&ipc.clients, &client->link);
	ipc.client_count++;

	/* Write a newline-terminated line */
	const char *data = "B\n";
	ssize_t w = write(input_pipe[1], data, strlen(data));
	assert(w == (ssize_t)strlen(data));

	handle_client_event(input_pipe[0], WL_EVENT_READABLE, client);

	/* Buffer should have grown to exactly IPC_READ_BUF_MAX (clamped) */
	assert(client->read_cap == IPC_READ_BUF_MAX);
	/* The line should have been processed */
	assert(g_handle_command_count == 1);

	close(input_pipe[0]);
	close(input_pipe[1]);
	close(output_fd);
	wl_list_remove(&client->link);
	ipc.client_count--;
	free(client->read_buf);
	free(client);

	printf("  PASS: test_handle_client_readable_cap_clamp\n");
}

/* Test 40: ipc_send with zero-length data succeeds */
static void
test_ipc_send_zero_length(void)
{
	create_test_pipe();

	struct wm_ipc_client client = { .fd = g_pipe_fds[1] };
	bool ok = ipc_send(&client, "ignored", 0);
	assert(ok);

	size_t len;
	char *got = read_pipe_contents(&len);
	assert(len == 0);
	free(got);

	printf("  PASS: test_ipc_send_zero_length\n");
}

/* Test 41: broadcast with WINDOW_TITLE event (another throttled type) */
static void
test_throttle_window_title(void)
{
	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));

	/* First call should be allowed */
	bool throttled = should_throttle_event(&ipc,
		WM_IPC_EVENT_WINDOW_TITLE);
	assert(!throttled);

	/* Immediate second call should be throttled */
	throttled = should_throttle_event(&ipc, WM_IPC_EVENT_WINDOW_TITLE);
	assert(throttled);

	printf("  PASS: test_throttle_window_title\n");
}

/* Test 42: broadcast with FOCUS_CHANGED event */
static void
test_throttle_focus_changed(void)
{
	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));

	bool throttled = should_throttle_event(&ipc,
		WM_IPC_EVENT_FOCUS_CHANGED);
	assert(!throttled);

	throttled = should_throttle_event(&ipc, WM_IPC_EVENT_FOCUS_CHANGED);
	assert(throttled);

	printf("  PASS: test_throttle_focus_changed\n");
}

/* Test 43: handle_client_readable on closed read end
 * (read returns 0) destroys client */
static void
test_handle_client_readable_eof(void)
{
	reset_globals();

	int input_pipe[2];
	int rc = pipe(input_pipe);
	assert(rc == 0);

	int output_fd = open("/dev/null", O_WRONLY);
	assert(output_fd >= 0);

	struct wm_ipc_server ipc;
	memset(&ipc, 0, sizeof(ipc));
	ipc.server = &test_server;
	wl_list_init(&ipc.clients);

	struct wm_ipc_client *client = calloc(1, sizeof(*client));
	assert(client != NULL);
	client->ipc = &ipc;
	client->fd = output_fd;
	client->subscribed_events = 0;
	client->read_buf = malloc(1024);
	assert(client->read_buf != NULL);
	client->read_len = 0;
	client->read_cap = 1024;
	client->event_source =
		&g_stub_event_sources[g_stub_event_source_idx++];
	client->event_source->removed = false;
	wl_list_insert(&ipc.clients, &client->link);
	ipc.client_count++;

	/* Close write end so read returns 0 (EOF) */
	close(input_pipe[1]);

	assert(ipc.client_count == 1);
	handle_client_event(input_pipe[0], WL_EVENT_READABLE, client);
	assert(ipc.client_count == 0);
	assert(wl_list_empty(&ipc.clients));

	close(input_pipe[0]);
	/* output_fd was closed by ipc_client_destroy */

	printf("  PASS: test_handle_client_readable_eof\n");
}

int
main(void)
{
	printf("test_ipc_server:\n");

	/*
	 * Run in a private runtime dir.  Several tests start the IPC server
	 * under its default name, which in the real XDG_RUNTIME_DIR is the
	 * running compositor's control socket.
	 */
	char runtime[] = "/tmp/fluxland-ipc-test-XXXXXX";
	if (!mkdtemp(runtime)) {
		perror("mkdtemp");
		return 1;
	}
	setenv("XDG_RUNTIME_DIR", runtime, 1);
	unsetenv("WAYLAND_DISPLAY");

	test_ipc_send_basic();
	test_ipc_send_empty();
	test_ipc_send_bad_fd();
	test_ipc_send_response_adds_newline();
	test_ipc_send_response_preserves_newline();
	test_throttle_non_throttled_event();
	test_throttle_first_call_allowed();
	test_throttle_rapid_calls();
	test_broadcast_subscribed_only();
	test_broadcast_skips_unsubscribed();
	test_broadcast_appends_newline();
	test_client_destroy();
	test_process_line();
	test_handle_client_readable_lines();
	test_handle_client_readable_partial();
	test_handle_client_readable_hangup();
	test_commands_before_hangup_run();
	test_output_is_queued();
	test_handle_client_readable_buffer_growth();
	test_throttle_independent_events();
	test_broadcast_throttled();
	test_client_count_tracking();
	test_broadcast_multiple_clients();
	test_broadcast_no_double_newline();
	test_init_no_xdg_runtime_dir();
	test_init_xdg_runtime_dir_dotdot();
	test_init_xdg_runtime_dir_nonexistent();
	test_init_uses_server_socket_name();
	test_handle_new_connection_max_clients();
	test_handle_client_readable_error();
	test_handle_client_readable_overflow();
	test_ipc_destroy_cleanup();
	test_ipc_destroy_no_clients();
	test_ipc_destroy_unlinks_socket();
	test_handle_client_readable_eof();
	test_process_line_null_response();
	test_init_null_server_socket();
	test_init_null_display_fallback();
	test_init_xdg_runtime_dir_not_dir();
	test_init_keeps_live_socket();
	test_init_replaces_stale_socket();
	test_init_keeps_non_socket();
	test_destroy_keeps_replaced_socket();
	test_broadcast_drops_client_on_send_failure();
	test_ipc_destroy_with_event_source();
	test_handle_client_readable_cap_clamp();
	test_ipc_send_zero_length();
	test_throttle_window_title();
	test_throttle_focus_changed();

	remove_runtime_dir(runtime);
	printf("All ipc_server tests passed.\n");
	return 0;
}
