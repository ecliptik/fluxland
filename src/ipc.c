/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 * ipc.c - Unix socket IPC server
 *
 * Creates a Unix domain socket for external tools (fluxland-ctl)
 * to query compositor state and execute commands.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <wlr/util/log.h>

#include "ipc.h"
#include "server.h"

#define IPC_READ_BUF_INITIAL 1024
#define IPC_READ_BUF_MAX     (64 * 1024)
#define IPC_WRITE_BUF_MAX    (1024 * 1024)
#define IPC_MAX_CLIENTS      128

static void
ipc_client_destroy(struct wm_ipc_client *client)
{
	wl_event_source_remove(client->event_source);
	close(client->fd);
	wl_list_remove(&client->link);
	client->ipc->client_count--;
	free(client->read_buf);
	free(client->out_buf);
	free(client);
}

/*
 * Drop a client that can't be written to. Its commands may be what is
 * running (they broadcast events), so only its event source frees it: the
 * shutdown makes that fire.
 */
static void
ipc_client_drop(struct wm_ipc_client *client)
{
	client->dropped = true;
	client->subscribed_events = 0;
	client->out_len = 0;
	shutdown(client->fd, SHUT_RDWR);
}

/* Write what the socket takes now. False on a write error. */
static bool
ipc_write(int fd, const char *data, size_t len, size_t *sent)
{
	*sent = 0;
	while (*sent < len) {
		ssize_t n = write(fd, data + *sent, len - *sent);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return errno == EAGAIN || errno == EWOULDBLOCK;
		}
		*sent += (size_t)n;
	}
	return true;
}

/* Wait for commands (until the last one), and for room if output is left */
static void
ipc_client_update_mask(struct wm_ipc_client *client)
{
	uint32_t mask = WL_EVENT_HANGUP;
	if (!client->closing)
		mask |= WL_EVENT_READABLE;
	if (client->out_len > 0)
		mask |= WL_EVENT_WRITABLE;
	wl_event_source_fd_update(client->event_source, mask);
}

/*
 * Send, never waiting for the client: what the socket does not take now is
 * kept until it does. A client that lets too much pile up is dropped.
 */
static bool
ipc_send(struct wm_ipc_client *client, const char *data, size_t len)
{
	if (client->dropped)
		return false;

	size_t sent = 0;
	if (client->out_len == 0 && !ipc_write(client->fd, data, len, &sent))
		goto drop;
	data += sent;
	len -= sent;
	if (len == 0)
		return true;

	size_t need = client->out_len + len;
	if (need > IPC_WRITE_BUF_MAX) {
		wlr_log(WLR_ERROR, "IPC client does not read, dropping it "
			"(fd %d)", client->fd);
		goto drop;
	}
	if (need > client->out_cap) {
		size_t cap = client->out_cap ? client->out_cap : 4096;
		while (cap < need)
			cap *= 2;
		char *buf = realloc(client->out_buf, cap);
		if (!buf)
			goto drop;
		client->out_buf = buf;
		client->out_cap = cap;
	}
	memcpy(client->out_buf + client->out_len, data, len);
	client->out_len = need;
	ipc_client_update_mask(client);
	return true;

drop:
	ipc_client_drop(client);
	ipc_client_update_mask(client);
	return false;
}

/* The socket has room again */
static void
ipc_flush(struct wm_ipc_client *client)
{
	size_t sent;
	if (!ipc_write(client->fd, client->out_buf, client->out_len, &sent)) {
		ipc_client_drop(client);
	} else {
		client->out_len -= sent;
		memmove(client->out_buf, client->out_buf + sent,
			client->out_len);
	}
	ipc_client_update_mask(client);
}

static void
ipc_send_response(struct wm_ipc_client *client, const char *json)
{
	size_t len = strlen(json);
	ipc_send(client, json, len);
	if (len == 0 || json[len - 1] != '\n') {
		ipc_send(client, "\n", 1);
	}
}

static void
process_line(struct wm_ipc_client *client, const char *line)
{
	char *response = wm_ipc_handle_command(client->ipc, client, line);
	if (response) {
		ipc_send_response(client, response);
		free(response);
	}
}

static int
handle_client_event(int fd, uint32_t mask, void *data)
{
	struct wm_ipc_client *client = data;

	if ((mask & WL_EVENT_WRITABLE) && client->out_len > 0)
		ipc_flush(client);
	if (client->closing) {
		if (client->out_len == 0 ||
		    (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)))
			ipc_client_destroy(client);
		return 0;
	}

	/* A client may send its commands and close at once: read them first,
	 * until the read below finds the end */
	if (!(mask & WL_EVENT_READABLE)) {
		if (mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
			wlr_log(WLR_DEBUG, "IPC client disconnected (fd %d)",
				fd);
			ipc_client_destroy(client);
		}
		return 0;
	}

	/* Ensure buffer space */
	if (client->read_len >= client->read_cap) {
		if (client->read_cap >= IPC_READ_BUF_MAX) {
			wlr_log(WLR_ERROR, "IPC client buffer overflow, fd %d", fd);
			ipc_client_destroy(client);
			return 0;
		}
		size_t new_cap = client->read_cap * 2;
		if (new_cap > IPC_READ_BUF_MAX)
			new_cap = IPC_READ_BUF_MAX;
		char *new_buf = realloc(client->read_buf, new_cap);
		if (!new_buf) {
			ipc_client_destroy(client);
			return 0;
		}
		client->read_buf = new_buf;
		client->read_cap = new_cap;
	}

	ssize_t n = read(fd, client->read_buf + client->read_len,
		client->read_cap - client->read_len);
	if (n <= 0) {
		if (n < 0 && (errno == EINTR || errno == EAGAIN))
			return 0;
		if (n == 0 && client->out_len > 0) {
			/* It may still be reading the answers */
			client->closing = true;
			client->subscribed_events = 0;
			ipc_client_update_mask(client);
			return 0;
		}
		wlr_log(WLR_DEBUG, "IPC client closed (fd %d)", fd);
		ipc_client_destroy(client);
		return 0;
	}
	client->read_len += (size_t)n;

	/* Process complete newline-delimited lines */
	char *start = client->read_buf;
	char *end = client->read_buf + client->read_len;
	char *nl;
	while ((nl = memchr(start, '\n', (size_t)(end - start))) != NULL) {
		*nl = '\0';
		process_line(client, start);
		start = nl + 1;
	}

	/* Move remaining partial data to front of buffer */
	size_t remaining = (size_t)(end - start);
	if (remaining > 0 && start != client->read_buf) {
		memmove(client->read_buf, start, remaining);
	}
	client->read_len = remaining;

	return 0;
}

static int
handle_new_connection(int fd, uint32_t mask, void *data)
{
	struct wm_ipc_server *ipc = data;

	(void)fd;
	(void)mask;

	if (ipc->client_count >= IPC_MAX_CLIENTS) {
		int reject_fd = accept4(ipc->socket_fd, NULL, NULL,
			SOCK_CLOEXEC);
		if (reject_fd >= 0)
			close(reject_fd);
		wlr_log(WLR_ERROR, "IPC: max clients (%d) reached, "
			"rejecting connection", IPC_MAX_CLIENTS);
		return 0;
	}

	int client_fd = accept4(ipc->socket_fd, NULL, NULL,
		SOCK_CLOEXEC | SOCK_NONBLOCK);
	if (client_fd < 0) {
		wlr_log(WLR_ERROR, "IPC accept failed: %s", strerror(errno));
		return 0;
	}

	/* Verify peer credentials — only allow connections from same UID */
	struct ucred cred;
	socklen_t cred_len = sizeof(cred);
	if (getsockopt(client_fd, SOL_SOCKET, SO_PEERCRED, &cred,
			&cred_len) == 0) {
		if (cred.uid != getuid()) {
			wlr_log(WLR_ERROR,
				"IPC: rejected connection from uid %d "
				"(expected %d)", cred.uid, getuid());
			close(client_fd);
			return 0;
		}
	}

	struct wm_ipc_client *client = calloc(1, sizeof(*client));
	if (!client) {
		close(client_fd);
		return 0;
	}

	client->ipc = ipc;
	client->fd = client_fd;
	client->subscribed_events = 0;
	client->read_buf = malloc(IPC_READ_BUF_INITIAL);
	client->read_len = 0;
	client->read_cap = IPC_READ_BUF_INITIAL;
	if (!client->read_buf) {
		free(client);
		close(client_fd);
		return 0;
	}

	struct wl_event_loop *loop =
		wl_display_get_event_loop(ipc->server->wl_display);
	client->event_source = wl_event_loop_add_fd(loop, client_fd,
		WL_EVENT_READABLE | WL_EVENT_HANGUP,
		handle_client_event, client);

	wl_list_insert(&ipc->clients, &client->link);
	ipc->client_count++;
	wlr_log(WLR_DEBUG, "IPC client connected (fd %d, total %d)",
		client_fd, ipc->client_count);

	return 0;
}

/*
 * Is a server listening on this socket path?  A connect that is accepted,
 * or would block because the listen backlog is full, means one is.
 */
static bool
socket_in_use(const char *path)
{
	struct sockaddr_un addr = {0};
	addr.sun_family = AF_UNIX;
	size_t len = strlen(path);
	if (len >= sizeof(addr.sun_path))
		return false;
	memcpy(addr.sun_path, path, len);

	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (fd < 0)
		return false;
	int rc = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
	int err = errno;
	close(fd);
	return rc == 0 || err == EAGAIN || err == EINPROGRESS;
}

static int flush_pending_events(void *data);

int
wm_ipc_init(struct wm_ipc_server *ipc, struct wm_server *server)
{
	memset(ipc, 0, sizeof(*ipc));
	ipc->server = server;
	ipc->socket_fd = -1;
	wl_list_init(&ipc->clients);

	/* Build socket path: $XDG_RUNTIME_DIR/fluxland.$WAYLAND_DISPLAY.sock */
	const char *runtime_dir = getenv("XDG_RUNTIME_DIR");
	if (!runtime_dir) {
		wlr_log(WLR_ERROR, "IPC: %s", "XDG_RUNTIME_DIR not set");
		return -1;
	}

	/* Validate XDG_RUNTIME_DIR for safety */
	if (strstr(runtime_dir, "..") != NULL) {
		wlr_log(WLR_ERROR,
			"IPC: XDG_RUNTIME_DIR contains '..': %s",
			runtime_dir);
		return -1;
	}

	struct stat runtime_st;
	if (stat(runtime_dir, &runtime_st) == 0) {
		if (!S_ISDIR(runtime_st.st_mode)) {
			wlr_log(WLR_INFO,
				"IPC: XDG_RUNTIME_DIR is not a directory: %s",
				runtime_dir);
		} else if (runtime_st.st_uid != getuid()) {
			wlr_log(WLR_INFO,
				"IPC: XDG_RUNTIME_DIR owned by uid %d, "
				"expected %d: %s",
				runtime_st.st_uid, getuid(), runtime_dir);
		} else if (runtime_st.st_mode & (S_IWGRP | S_IWOTH)) {
			wlr_log(WLR_INFO,
				"IPC: XDG_RUNTIME_DIR has unsafe "
				"permissions (0%o): %s",
				runtime_st.st_mode & 0777, runtime_dir);
		}
	} else {
		wlr_log(WLR_INFO,
			"IPC: cannot stat XDG_RUNTIME_DIR: %s: %s",
			runtime_dir, strerror(errno));
	}

	const char *wl_display = server->socket;
	if (!wl_display) {
		wl_display = getenv("WAYLAND_DISPLAY");
	}
	if (!wl_display) {
		wl_display = "wayland-0";
	}

	size_t path_len = strlen(runtime_dir) + strlen("/fluxland.") +
		strlen(wl_display) + strlen(".sock") + 1;
	ipc->socket_path = malloc(path_len);
	if (!ipc->socket_path) {
		return -1;
	}
	snprintf(ipc->socket_path, path_len, "%s/fluxland.%s.sock",
		runtime_dir, wl_display);

	/*
	 * Take the path over only if it is a stale socket.  Never remove a
	 * live server's socket (another compositor, or a test run that shares
	 * the runtime dir), or a file that is not a socket at all.
	 */
	struct stat old_st;
	if (lstat(ipc->socket_path, &old_st) == 0) {
		if (!S_ISSOCK(old_st.st_mode)) {
			wlr_log(WLR_ERROR, "IPC: %s exists and is not a socket; "
				"not replacing it", ipc->socket_path);
			goto err;
		}
		if (socket_in_use(ipc->socket_path)) {
			wlr_log(WLR_ERROR, "IPC: %s is in use by another "
				"process; not replacing it", ipc->socket_path);
			goto err;
		}
		unlink(ipc->socket_path);
	}

	/* Create Unix domain socket */
	ipc->socket_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (ipc->socket_fd < 0) {
		wlr_log(WLR_ERROR, "IPC: socket() failed: %s",
			strerror(errno));
		goto err;
	}

	/* Set non-blocking */
	int flags = fcntl(ipc->socket_fd, F_GETFL);
	if (flags >= 0) {
		fcntl(ipc->socket_fd, F_SETFL, flags | O_NONBLOCK);
	}

	struct sockaddr_un addr = {0};
	addr.sun_family = AF_UNIX;
	if (strlen(ipc->socket_path) >= sizeof(addr.sun_path)) {
		wlr_log(WLR_ERROR, "IPC: socket path too long: %s",
			ipc->socket_path);
		goto err;
	}
	strncpy(addr.sun_path, ipc->socket_path, sizeof(addr.sun_path) - 1);
	addr.sun_path[sizeof(addr.sun_path) - 1] = '\0';

	/* Set restrictive umask before bind to prevent race window
	 * where socket exists with permissive permissions */
	mode_t old_umask = umask(0077);
	if (bind(ipc->socket_fd, (struct sockaddr *)&addr,
			sizeof(addr)) < 0) {
		umask(old_umask);
		wlr_log(WLR_ERROR, "IPC: bind() failed: %s",
			strerror(errno));
		goto err;
	}
	umask(old_umask);

	/* Remember which file is ours, so destroy never removes another's */
	struct stat bound_st;
	if (lstat(ipc->socket_path, &bound_st) == 0) {
		ipc->socket_dev = bound_st.st_dev;
		ipc->socket_ino = bound_st.st_ino;
	}

	/* Defense-in-depth: also explicitly set permissions */
	if (fchmod(ipc->socket_fd, 0600) < 0) {
		wlr_log(WLR_ERROR, "IPC: fchmod() failed: %s",
			strerror(errno));
		goto err;
	}

	/* Bursts of short-lived clients (bars, scripts) queue up here */
	if (listen(ipc->socket_fd, SOMAXCONN) < 0) {
		wlr_log(WLR_ERROR, "IPC: listen() failed: %s",
			strerror(errno));
		goto err;
	}

	/* Register with wayland event loop */
	struct wl_event_loop *loop =
		wl_display_get_event_loop(server->wl_display);
	ipc->event_source = wl_event_loop_add_fd(loop, ipc->socket_fd,
		WL_EVENT_READABLE, handle_new_connection, ipc);
	ipc->pending_timer = wl_event_loop_add_timer(loop,
		flush_pending_events, ipc);

	/* Set environment variable for child processes */
	setenv("FLUXLAND_SOCK", ipc->socket_path, 1);

	wlr_log(WLR_INFO, "IPC server listening on %s", ipc->socket_path);
	return 0;

err:
	if (ipc->socket_fd >= 0) {
		close(ipc->socket_fd);
		ipc->socket_fd = -1;
	}
	free(ipc->socket_path);
	ipc->socket_path = NULL;
	return -1;
}

void
wm_ipc_destroy(struct wm_ipc_server *ipc)
{
	/* Close all connected clients */
	struct wm_ipc_client *client, *tmp;
	wl_list_for_each_safe(client, tmp, &ipc->clients, link) {
		ipc_client_destroy(client);
	}

	while (ipc->pending) {
		struct ipc_pending_event *p = ipc->pending;
		ipc->pending = p->next;
		free(p->json);
		free(p);
	}
	if (ipc->pending_timer) {
		wl_event_source_remove(ipc->pending_timer);
		ipc->pending_timer = NULL;
	}

	if (ipc->event_source) {
		wl_event_source_remove(ipc->event_source);
	}
	if (ipc->socket_fd >= 0) {
		close(ipc->socket_fd);
	}

	if (ipc->socket_path) {
		/* Only the file we bound: it may have been replaced since */
		struct stat st;
		if (lstat(ipc->socket_path, &st) == 0 &&
		    st.st_dev == ipc->socket_dev &&
		    st.st_ino == ipc->socket_ino)
			unlink(ipc->socket_path);
		free(ipc->socket_path);
	}

	unsetenv("FLUXLAND_SOCK");
}

/* Events that are high-frequency and should be rate-limited */
#define IPC_THROTTLED_EVENTS \
	(WM_IPC_EVENT_WINDOW_FOCUS | WM_IPC_EVENT_WINDOW_TITLE | \
	 WM_IPC_EVENT_WORKSPACE | WM_IPC_EVENT_FOCUS_CHANGED)

static bool
should_throttle_event(struct wm_ipc_server *ipc, enum wm_ipc_event event)
{
	if (!(event & IPC_THROTTLED_EVENTS))
		return false;

	int idx = __builtin_ctz((unsigned)event);
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);

	int64_t diff_ms =
		(now.tv_sec - ipc->event_throttle[idx].last_sent.tv_sec) * 1000 +
		(now.tv_nsec - ipc->event_throttle[idx].last_sent.tv_nsec) / 1000000;

	if (diff_ms < IPC_EVENT_THROTTLE_MS)
		return true;

	ipc->event_throttle[idx].last_sent = now;
	return false;
}

static void
send_event(struct wm_ipc_server *ipc, enum wm_ipc_event event,
	const char *json_event)
{
	struct wm_ipc_client *client, *tmp;
	wl_list_for_each_safe(client, tmp, &ipc->clients, link) {
		if (client->subscribed_events & event) {
			size_t len = strlen(json_event);
			ipc_send(client, json_event, len);
			if (len == 0 || json_event[len - 1] != '\n')
				ipc_send(client, "\n", 1);
		}
	}
}

/* Send the events held back, the last word on each thing they are about */
static int
flush_pending_events(void *data)
{
	struct wm_ipc_server *ipc = data;
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);

	while (ipc->pending) {
		struct ipc_pending_event *p = ipc->pending;
		ipc->pending = p->next;
		ipc->event_throttle[__builtin_ctz((unsigned)p->event)]
			.last_sent = now;
		send_event(ipc, p->event, p->json);
		free(p->json);
		free(p);
	}
	return 0;
}

static void
hold_event(struct wm_ipc_server *ipc, enum wm_ipc_event event,
	const char *json)
{
	/* A title is about its window: compare up to the title itself */
	const char *title = event == WM_IPC_EVENT_WINDOW_TITLE ?
		strstr(json, "\"title\":") : NULL;
	size_t key_len = title ? (size_t)(title - json) : 0;

	bool first = !ipc->pending;
	struct ipc_pending_event *held = NULL;
	struct ipc_pending_event **link = &ipc->pending;
	while (*link) {
		struct ipc_pending_event *p = *link;
		if (p->event == event && p->key_len == key_len &&
		    strncmp(p->json, json, key_len) == 0) {
			*link = p->next;
			held = p;
		} else {
			link = &p->next;
		}
	}

	char *copy = strdup(json);
	if (!held)
		held = calloc(1, sizeof(*held));
	else
		free(held->json);
	if (!held || !copy) {
		free(held);
		free(copy);
		return;
	}
	held->next = NULL;
	held->event = event;
	held->key_len = key_len;
	held->json = copy;
	*link = held;
	if (first && ipc->pending_timer)
		wl_event_source_timer_update(ipc->pending_timer,
			IPC_EVENT_THROTTLE_MS);
}

void
wm_ipc_broadcast_event(struct wm_ipc_server *ipc,
	enum wm_ipc_event event, const char *json_event)
{
	if (wl_list_empty(&ipc->clients))
		return;
	/* Once some are held back, the next ones wait too, to stay in order */
	if ((event & IPC_THROTTLED_EVENTS) &&
	    (ipc->pending || should_throttle_event(ipc, event))) {
		hold_event(ipc, event, json_event);
		return;
	}
	flush_pending_events(ipc);
	send_event(ipc, event, json_event);
}
