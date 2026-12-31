/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 *
 * fluxland-run.c - a window to type a program in (fbrun's place)
 *
 * An ordinary Wayland client: an xdg-shell window that the compositor
 * frames (xdg-decoration) like any other, with a line of text to edit.
 * It begins with the last line run, selected, and what is typed is finished
 * from the lines run before, the programs and the files there are, with the
 * part added selected (as gRun does): typing on replaces it.  Return runs
 * the line through the shell (a program that needs a terminal in one, and a
 * file with the program for it), Escape closes the window, Tab
 * completes program and file names (and goes through them on the next presses), Up
 * and Down go through the lines run before.  Holding a key repeats it, as
 * the compositor says (wl_keyboard.repeat_info): the repeating is the
 * client's.
 */

#define _GNU_SOURCE
#include <cairo.h>
#include <errno.h>
#include <getopt.h>
#include <linux/input-event-codes.h>
#include <locale.h>
#include <poll.h>
#include <pango/pangocairo.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#ifdef WM_HAS_SYSTRAY
#include <systemd/sd-bus.h>
#endif

#include "cursor-shape-v1-client-protocol.h"
#include "i18n.h"
#include "run_dialog.h"
#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

#define WIDTH 200
#define ARROW_WIDTH 16
#define LIST_ROWS 10
#define GAP 4		/* around the buttons */
#define TEXT_MAX 1024
#define DEFAULT_FONT "Sans 12"

enum { BUTTON_OK, BUTTON_CANCEL, BUTTON_BROWSE, BUTTONS };

struct app {
	struct wl_display *display;
	struct wl_compositor *compositor;
	struct wl_shm *shm;
	struct xdg_wm_base *wm_base;
	struct zxdg_decoration_manager_v1 *deco_manager;
	struct wl_seat *seat;
	struct wl_keyboard *keyboard;
	struct wl_pointer *pointer;
	struct wp_cursor_shape_manager_v1 *shape_manager;
	struct wp_cursor_shape_device_v1 *shape_device;
	struct wl_surface *surface;
	struct xdg_surface *xdg_surface;
	struct xdg_toplevel *toplevel;
	struct zxdg_toplevel_decoration_v1 *deco;

	struct xkb_context *xkb_context;
	struct xkb_keymap *keymap;
	struct xkb_state *xkb_state;

	/* Key repeat: what the compositor says, and the key held */
	int repeat_rate, repeat_delay;	/* per second, ms */
	int timer_fd;
	xkb_keycode_t held;

	PangoFontDescription *font;
	int width, height, line_height;
	int nbuttons;		/* 0: only the line */
	int scroll;		/* of the text, as drawn */
	bool configured, closing;

	/* The line */
	char text[TEXT_MAX];
	size_t len, cursor;
	size_t anchor;	/* the selection is from it to the cursor */
	struct wm_run_history history;
	char *history_path;
	size_t history_pos;	/* in history; history.count: the new line */
	char *draft;		/* the line as it was before going up */
	char **cands;		/* what Tab is going through */
	size_t ncands, cand_next, cand_start;

	const char *terminal;	/* NULL: the one there is */
	bool persist;		/* running a line doesn't close the window */

	/* The pointer: where, over the list or the window, on which button
	 * (-1: none), and what a press began */
	double pointer_x, pointer_y;
	bool on_list, dragging;
	int hover, pressed;
	uint32_t serial, enter_serial;

	/* The lines run before, dropped down from the arrow */
	struct {
		struct wl_surface *surface;
		struct xdg_surface *xdg_surface;
		struct xdg_popup *popup;	/* NULL: closed */
		bool configured;
		int rows, first, current;	/* current: -1, none */
		double scrolled;
	} list;

#ifdef WM_HAS_SYSTRAY
	sd_bus *bus;
	sd_bus_slot *browse_slot;	/* a file is being chosen */
	unsigned browse_count;
#endif
};

/* --- Drawing --- */

static const char *
button_label(const struct app *app, int i)
{
	switch (i) {
	case BUTTON_OK:
		return _("OK");
	case BUTTON_CANCEL:
		return app->persist ? _("Close") : _("Cancel");
	default:
		return _("Browse");
	}
}

static PangoLayout *
make_layout(cairo_t *cr, struct app *app, const char *text, size_t len)
{
	PangoLayout *layout = pango_cairo_create_layout(cr);
	pango_layout_set_font_description(layout, app->font);
	pango_layout_set_text(layout, text, (int)len);
	return layout;
}

/* Where the character at a byte of the text begins */
static int
index_x(PangoLayout *layout, size_t index)
{
	PangoRectangle pos;
	pango_layout_get_cursor_pos(layout, (int)index, &pos, NULL);
	return PANGO_PIXELS(pos.x);
}

static void
buffer_release(void *data, struct wl_buffer *buffer)
{
	(void)data;
	wl_buffer_destroy(buffer);
}

static const struct wl_buffer_listener buffer_listener = {
	.release = buffer_release,
};

/* What a surface shows next, being drawn */
struct canvas {
	int w, h, fd;
	size_t size;
	void *data;
	cairo_surface_t *surface;
	cairo_t *cr;
};

static bool
canvas_begin(struct canvas *c, int w, int h)
{
	int stride = w * 4;
	*c = (struct canvas){ .w = w, .h = h, .size = (size_t)stride * h };
	c->fd = memfd_create("fluxland-run", MFD_CLOEXEC);
	if (c->fd < 0)
		return false;
	if (ftruncate(c->fd, (off_t)c->size) == 0)
		c->data = mmap(NULL, c->size, PROT_READ | PROT_WRITE,
			MAP_SHARED, c->fd, 0);
	if (!c->data || c->data == MAP_FAILED) {
		close(c->fd);
		return false;
	}
	c->surface = cairo_image_surface_create_for_data(c->data,
		CAIRO_FORMAT_ARGB32, w, h, stride);
	c->cr = cairo_create(c->surface);
	return true;
}

static void
canvas_show(struct canvas *c, struct app *app, struct wl_surface *surface)
{
	cairo_destroy(c->cr);
	cairo_surface_destroy(c->surface);
	struct wl_shm_pool *pool = wl_shm_create_pool(app->shm, c->fd,
		(int)c->size);
	struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, c->w,
		c->h, c->w * 4, WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	munmap(c->data, c->size);
	close(c->fd);
	wl_buffer_add_listener(buffer, &buffer_listener, NULL);
	wl_surface_attach(surface, buffer, 0, 0);
	wl_surface_damage_buffer(surface, 0, 0, c->w, c->h);
	wl_surface_commit(surface);
}

static void
fill_rect(cairo_t *cr, const double rgb[3], double x, double y, double w,
	double h)
{
	cairo_set_source_rgb(cr, rgb[0], rgb[1], rgb[2]);
	cairo_rectangle(cr, x, y, w, h);
	cairo_fill(cr);
}

static const double white[3] = { 1, 1, 1 }, black[3] = { 0, 0, 0 },
	selected[3] = { 0.68, 0.80, 0.96 }, plain[3] = { 0.90, 0.90, 0.90 },
	raised[3] = { 0.97, 0.97, 0.97 }, sunken[3] = { 0.78, 0.78, 0.78 };

/* The width of the line's text: up to the arrow that opens the list */
static int
text_width(const struct app *app)
{
	return app->width - ARROW_WIDTH;
}

/* Where a button is */
static void
button_box(const struct app *app, int i, int *x, int *y, int *w, int *h)
{
	*w = (app->width - GAP * (app->nbuttons + 1)) / app->nbuttons;
	*x = GAP + i * (*w + GAP);
	*y = app->line_height + GAP;
	*h = app->height - *y - GAP;
}

static void
draw_line(struct app *app, cairo_t *cr)
{
	int w = text_width(app), h = app->line_height;
	fill_rect(cr, white, 0, 0, app->width, h);

	/* The text, scrolled to keep the cursor in */
	cairo_save(cr);
	cairo_rectangle(cr, 0, 0, w, h);
	cairo_clip(cr);
	PangoRectangle logical;
	PangoLayout *layout = make_layout(cr, app, app->text, app->len);
	int cursor_x = index_x(layout, app->cursor);
	int anchor_x = index_x(layout, app->anchor);
	int scroll = cursor_x > w - 4 ? cursor_x - (w - 4) : 0;
	app->scroll = scroll;
	fill_rect(cr, selected, 2 - scroll +
		(anchor_x < cursor_x ? anchor_x : cursor_x), 2,
		abs(anchor_x - cursor_x), h - 4);
	pango_layout_get_pixel_extents(layout, NULL, &logical);
	cairo_set_source_rgb(cr, 0, 0, 0);
	cairo_move_to(cr, 2 - scroll, (h - logical.height) / 2.0);
	pango_cairo_show_layout(cr, layout);
	g_object_unref(layout);
	fill_rect(cr, black, 2 + cursor_x - scroll, 2, 1, h - 4);
	cairo_restore(cr);

	/* The arrow, dim when there is nothing to list */
	fill_rect(cr, plain, w, 0, ARROW_WIDTH, h);
	double x = w + ARROW_WIDTH / 2.0, y = h / 2.0;
	if (app->history.count == 0)
		cairo_set_source_rgb(cr, 0.65, 0.65, 0.65);
	else
		cairo_set_source_rgb(cr, 0, 0, 0);
	cairo_move_to(cr, x - 4, y - 2);
	cairo_line_to(cr, x + 4, y - 2);
	cairo_line_to(cr, x, y + 3);
	cairo_fill(cr);
}

static void
draw_buttons(struct app *app, cairo_t *cr)
{
	fill_rect(cr, plain, 0, app->line_height, app->width,
		app->height - app->line_height);
	for (int i = 0; i < app->nbuttons; i++) {
		int x, y, w, h;
		button_box(app, i, &x, &y, &w, &h);
		bool over = app->hover == i;
		fill_rect(cr, app->pressed == i && over ? sunken :
			over && app->pressed < 0 ? white : raised, x, y, w, h);
		cairo_set_source_rgb(cr, 0.5, 0.5, 0.5);
		cairo_set_line_width(cr, 1);
		cairo_rectangle(cr, x + 0.5, y + 0.5, w - 1, h - 1);
		cairo_stroke(cr);
		const char *label = button_label(app, i);
		PangoRectangle logical;
		PangoLayout *layout = make_layout(cr, app, label,
			strlen(label));
		pango_layout_get_pixel_extents(layout, NULL, &logical);
		cairo_set_source_rgb(cr, 0, 0, 0);
		cairo_move_to(cr, x + (w - logical.width) / 2,
			y + (h - logical.height) / 2);
		pango_cairo_show_layout(cr, layout);
		g_object_unref(layout);
	}
}

static void
draw(struct app *app)
{
	struct canvas c;
	if (!app->configured || !canvas_begin(&c, app->width, app->height))
		return;
	draw_line(app, c.cr);
	if (app->nbuttons > 0)
		draw_buttons(app, c.cr);
	canvas_show(&c, app, app->surface);
}

/* --- The list of the lines run before, the newest on top --- */

/* A row's line; the first row of all is 0 */
static const char *
list_line(const struct app *app, int row)
{
	return app->history.items[app->history.count - 1 - (size_t)row];
}

static void
draw_list(struct app *app)
{
	struct canvas c;
	int row_height = app->line_height;
	if (!app->list.configured || !canvas_begin(&c, app->width,
			app->list.rows * row_height + 2))
		return;
	fill_rect(c.cr, white, 0, 0, c.w, c.h);
	for (int i = 0; i < app->list.rows; i++) {
		int row = app->list.first + i;
		const char *line = list_line(app, row);
		if (row == app->list.current)
			fill_rect(c.cr, selected, 1, 1 + i * row_height,
				c.w - 2, row_height);
		PangoLayout *layout = make_layout(c.cr, app, line,
			strlen(line));
		pango_layout_set_width(layout, (c.w - 6) * PANGO_SCALE);
		pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
		pango_layout_set_single_paragraph_mode(layout, TRUE);
		cairo_set_source_rgb(c.cr, 0, 0, 0);
		cairo_move_to(c.cr, 3, 3 + i * row_height);
		pango_cairo_show_layout(c.cr, layout);
		g_object_unref(layout);
	}
	cairo_set_source_rgb(c.cr, 0.5, 0.5, 0.5);
	cairo_set_line_width(c.cr, 1);
	cairo_rectangle(c.cr, 0.5, 0.5, c.w - 1, c.h - 1);
	cairo_stroke(c.cr);
	canvas_show(&c, app, app->list.surface);
}

static void
close_list(struct app *app)
{
	if (!app->list.popup)
		return;
	xdg_popup_destroy(app->list.popup);
	xdg_surface_destroy(app->list.xdg_surface);
	wl_surface_destroy(app->list.surface);
	memset(&app->list, 0, sizeof(app->list));
	app->on_list = false;
}

static void
list_configure(void *data, struct xdg_surface *surface, uint32_t serial)
{
	struct app *app = data;
	xdg_surface_ack_configure(surface, serial);
	app->list.configured = true;
	draw_list(app);
}

static const struct xdg_surface_listener list_surface_listener = {
	.configure = list_configure,
};

static void
popup_configure(void *data, struct xdg_popup *popup, int32_t x, int32_t y,
	int32_t width, int32_t height)
{
	(void)data; (void)popup; (void)x; (void)y; (void)width; (void)height;
}

static void
popup_done(void *data, struct xdg_popup *popup)
{
	(void)popup;
	close_list(data);
}

static const struct xdg_popup_listener popup_listener = {
	.configure = popup_configure,
	.popup_done = popup_done,
};

static void
open_list(struct app *app)
{
	if (app->list.popup || app->history.count == 0)
		return;
	app->list.rows = app->history.count < LIST_ROWS ?
		(int)app->history.count : LIST_ROWS;
	app->list.current = -1;
	struct xdg_positioner *at = xdg_wm_base_create_positioner(app->wm_base);
	xdg_positioner_set_size(at, app->width,
		app->list.rows * app->line_height + 2);
	xdg_positioner_set_anchor_rect(at, 0, 0, app->width, app->line_height);
	xdg_positioner_set_anchor(at, XDG_POSITIONER_ANCHOR_BOTTOM_LEFT);
	xdg_positioner_set_gravity(at, XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
	xdg_positioner_set_constraint_adjustment(at,
		XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y |
		XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X);
	app->list.surface = wl_compositor_create_surface(app->compositor);
	app->list.xdg_surface = xdg_wm_base_get_xdg_surface(app->wm_base,
		app->list.surface);
	xdg_surface_add_listener(app->list.xdg_surface,
		&list_surface_listener, app);
	app->list.popup = xdg_surface_get_popup(app->list.xdg_surface,
		app->xdg_surface, at);
	xdg_popup_add_listener(app->list.popup, &popup_listener, app);
	xdg_positioner_destroy(at);
	xdg_popup_grab(app->list.popup, app->seat, app->serial);
	wl_surface_commit(app->list.surface);
}

/* Another row, kept in sight */
static void
list_move(struct app *app, int row)
{
	int count = (int)app->history.count;
	row = row < 0 ? 0 : row >= count ? count - 1 : row;
	app->list.current = row;
	if (row < app->list.first)
		app->list.first = row;
	else if (row >= app->list.first + app->list.rows)
		app->list.first = row - app->list.rows + 1;
	draw_list(app);
}

/* --- Editing --- */

static size_t
utf8_prev(const char *s, size_t i)
{
	while (i > 0 && ((unsigned char)s[--i] & 0xC0) == 0x80)
		;
	return i;
}

static size_t
utf8_next(const char *s, size_t len, size_t i)
{
	while (i < len && ((unsigned char)s[++i] & 0xC0) == 0x80)
		;
	return i;
}

static void
delete_range(struct app *a, size_t from, size_t to)
{
	memmove(a->text + from, a->text + to, a->len - to + 1);
	a->len -= to - from;
	a->cursor = a->anchor = from;
}

static bool
delete_selection(struct app *a)
{
	if (a->anchor == a->cursor)
		return false;
	if (a->anchor < a->cursor)
		delete_range(a, a->anchor, a->cursor);
	else
		delete_range(a, a->cursor, a->anchor);
	return true;
}

/* A whole line in place of what there is, the cursor at its end */
static void
set_line(struct app *a, const char *line)
{
	snprintf(a->text, sizeof(a->text), "%s", line);
	a->len = a->cursor = a->anchor = strlen(a->text);
}

/* All of it selected, for typing to replace; the cursor is at the start,
 * where a long line is read from */
static void
select_all(struct app *a)
{
	a->cursor = 0;
	a->anchor = a->len;
}

/* What the line could become, with what that adds selected */
static void
suggest(struct app *a)
{
	if (a->cursor != a->len)
		return;
	char *line = wm_run_suggest(&a->history, a->text);
	if (line && strlen(line) < sizeof(a->text)) {
		size_t cursor = a->cursor;
		set_line(a, line);
		a->cursor = cursor;
	}
	free(line);
}

static void
insert(struct app *a, const char *s)
{
	size_t n = strlen(s);
	delete_selection(a);
	if (a->len + n >= sizeof(a->text))
		return;
	memmove(a->text + a->cursor + n, a->text + a->cursor,
		a->len - a->cursor + 1);
	memcpy(a->text + a->cursor, s, n);
	a->len += n;
	a->cursor += n;
	a->anchor = a->cursor;
	suggest(a);
}

/* Left and Right, Home and End: with Shift the selection goes along,
 * without it there is none any more */
static void
move_cursor(struct app *a, size_t to, bool shift)
{
	a->cursor = to;
	if (!shift)
		a->anchor = to;
}

static size_t
selection_edge(const struct app *a, bool end)
{
	return (a->anchor > a->cursor) == end ? a->anchor : a->cursor;
}

static void
forget_candidates(struct app *a)
{
	wm_run_free_list(a->cands, a->ncands);
	a->cands = NULL;
	a->ncands = a->cand_next = 0;
}

/* Replace text[from..cursor) with s */
static void
replace_word(struct app *a, size_t from, const char *s)
{
	size_t n = strlen(s), tail = a->len - a->cursor;
	if (from + n + tail >= sizeof(a->text))
		return;
	memmove(a->text + from + n, a->text + a->cursor, tail + 1);
	memcpy(a->text + from, s, n);
	a->len = from + n + tail;
	a->cursor = a->anchor = from + n;
}

/*
 * Tab: finish the word before the cursor as far as all the names that
 * could finish it agree, and with nothing more to add, go through them one
 * by one on the next presses.  What was only suggested is dropped first, or
 * taken when there are no such names.
 */
static void
complete(struct app *a)
{
	if (a->ncands > 1) {
		replace_word(a, a->cand_start, a->cands[a->cand_next]);
		a->cand_next = (a->cand_next + 1) % a->ncands;
		return;
	}
	char **cands;
	size_t start;
	size_t n = wm_run_candidates(a->text, a->cursor, &cands, &start);
	if (n == 0) {
		wm_run_free_list(cands, 0);
		a->cursor = a->anchor = selection_edge(a, true);
		return;
	}
	delete_selection(a);
	char *common = wm_run_common_prefix(cands, n);
	if (common && strlen(common) > a->cursor - start) {
		replace_word(a, start, common);
		if (n == 1) {	/* done */
			wm_run_free_list(cands, n);
			cands = NULL;
			n = 0;
		}
	}
	free(common);
	if (n == 1) {
		wm_run_free_list(cands, n);
		cands = NULL;
		n = 0;
	}
	a->cands = cands;
	a->ncands = n;
	a->cand_start = start;
	a->cand_next = 0;
}

/* Up and Down: the lines run before */
static void
browse_history(struct app *a, int direction)
{
	size_t count = a->history.count;
	if (direction < 0) {
		if (a->history_pos == 0)
			return;
		if (a->history_pos == count) {
			free(a->draft);
			a->draft = strdup(a->text);
		}
		a->history_pos--;
	} else {
		if (a->history_pos >= count)
			return;
		a->history_pos++;
	}
	const char *line = a->history_pos < count ?
		a->history.items[a->history_pos] : (a->draft ? a->draft : "");
	set_line(a, line);
}

/* Run a line apart from us (a child of init's), and remember it unless it
 * names nothing there is.  The commands are not given what we have. */
static void
launch(struct app *a, const char *line)
{
	if (wm_run_is_known(line)) {
		wm_run_history_add(&a->history, line);
		wm_run_history_save(&a->history, a->history_path);
	}
	char *command = wm_run_command(line, a->terminal);
	if (!command)
		return;
	pid_t pid = fork();
	if (pid == 0) {
		setsid();
		if (fork() == 0) {
			execl("/bin/sh", "sh", "-c", command, (char *)NULL);
			_exit(127);
		}
		_exit(0);
	}
	if (pid > 0)
		waitpid(pid, NULL, 0);
	free(command);
}

/* The line without the blanks around it; NULL when that leaves nothing */
static char *
trimmed(const char *text)
{
	text += strspn(text, " \t");
	size_t n = strlen(text);
	while (n > 0 && (text[n - 1] == ' ' || text[n - 1] == '\t'))
		n--;
	return n > 0 ? strndup(text, n) : NULL;
}

/* Return: run the line, and close, or with --persist be ready for another */
static void
run_line(struct app *a)
{
	char *line = trimmed(a->text);
	if (line)
		launch(a, line);
	if (a->persist) {
		if (line) {
			set_line(a, line);
			select_all(a);
		}
		a->history_pos = a->history.count;
		if (a->history_pos > 0 && line && strcmp(line,
				a->history.items[a->history_pos - 1]) == 0)
			a->history_pos--;
		free(a->draft);
		a->draft = NULL;
	} else {
		a->closing = true;
	}
	free(line);
}

/* A row of the list chosen: its line, to be run or changed */
static void
list_take(struct app *a)
{
	if (a->list.current >= 0) {
		set_line(a, list_line(a, a->list.current));
		a->history_pos = a->history.count - 1 -
			(size_t)a->list.current;
	}
	close_list(a);
	draw(a);
}

/* --- Browse: a file, asked of the desktop portal --- */

#ifdef WM_HAS_SYSTRAY	/* there is sd-bus */
#define PORTAL "org.freedesktop.portal.Desktop"

static int
browse_response(sd_bus_message *m, void *data, sd_bus_error *error)
{
	struct app *a = data;
	(void)error;
	uint32_t response = 2;
	const char *key, *uri = NULL;
	if (sd_bus_message_read(m, "u", &response) >= 0 && response == 0 &&
	    sd_bus_message_enter_container(m, 'a', "{sv}") >= 0) {
		while (!uri && sd_bus_message_enter_container(m, 'e', "sv") > 0) {
			sd_bus_message_read(m, "s", &key);
			if (strcmp(key, "uris") == 0) {
				sd_bus_message_enter_container(m, 'v', "as");
				sd_bus_message_enter_container(m, 'a', "s");
				if (sd_bus_message_read(m, "s", &uri) <= 0)
					break;
			} else {
				sd_bus_message_skip(m, "v");
				sd_bus_message_exit_container(m);
			}
		}
	}
	char *path = uri ? wm_run_uri_path(uri) : NULL;
	char *word = path ? wm_run_quote(path) : NULL;
	if (word) {
		set_line(a, word);
		draw(a);
	}
	free(word);
	free(path);
	a->browse_slot = sd_bus_slot_unref(a->browse_slot);
	return 0;
}

static int
browse_asked(sd_bus_message *m, void *data, sd_bus_error *error)
{
	struct app *a = data;
	(void)error;
	if (sd_bus_message_is_method_error(m, NULL)) {
		fprintf(stderr, "fluxland-run: no file to choose from the "
			"desktop portal: %s\n",
			sd_bus_message_get_error(m)->message);
		a->browse_slot = sd_bus_slot_unref(a->browse_slot);
	}
	return 0;
}

static void
browse(struct app *a)
{
	if (a->browse_slot)	/* it is open already */
		return;
	const char *name;
	if ((!a->bus && sd_bus_open_user(&a->bus) < 0) ||
	    sd_bus_get_unique_name(a->bus, &name) < 0) {
		fprintf(stderr, "fluxland-run: no session bus to ask the "
			"desktop portal for a file on\n");
		a->bus = sd_bus_close_unref(a->bus);
		return;
	}
	/* The answer comes from an object named after us and the token */
	char sender[64], token[32], path[160];
	snprintf(sender, sizeof(sender), "%s", name + 1);
	for (char *p = sender; *p; p++)
		if (*p == '.')
			*p = '_';
	snprintf(token, sizeof(token), "run%u", ++a->browse_count);
	snprintf(path, sizeof(path),
		"/org/freedesktop/portal/desktop/request/%s/%s", sender, token);
	if (sd_bus_match_signal(a->bus, &a->browse_slot, PORTAL, path,
			"org.freedesktop.portal.Request", "Response",
			browse_response, a) < 0 ||
	    sd_bus_call_method_async(a->bus, NULL, PORTAL,
			"/org/freedesktop/portal/desktop",
			"org.freedesktop.portal.FileChooser", "OpenFile",
			browse_asked, a, "ssa{sv}", "", _("Choose a program"),
			1, "handle_token", "s", token) < 0)
		a->browse_slot = sd_bus_slot_unref(a->browse_slot);
}

/* What came on the bus, and how long poll() may wait for more (ms) */
static int
process_bus(struct app *a)
{
	if (!a->bus)
		return -1;
	int r;
	while ((r = sd_bus_process(a->bus, NULL)) > 0)
		;
	uint64_t until;
	if (r < 0) {	/* the bus is gone */
		a->browse_slot = sd_bus_slot_unref(a->browse_slot);
		a->bus = sd_bus_close_unref(a->bus);
		return -1;
	}
	if (sd_bus_get_timeout(a->bus, &until) < 0 || until == UINT64_MAX)
		return -1;
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	uint64_t now = (uint64_t)ts.tv_sec * 1000000 +
		(uint64_t)ts.tv_nsec / 1000;
	return until <= now ? 0 : (int)((until - now) / 1000 + 1);
}
#endif

static void
press_button(struct app *a, int i)
{
	switch (i) {
	case BUTTON_OK:
		run_line(a);
		break;
	case BUTTON_CANCEL:
		a->closing = true;
		break;
#ifdef WM_HAS_SYSTRAY
	case BUTTON_BROWSE:
		browse(a);
		break;
#endif
	}
}

/* One key press (or repeat): true when the line changed */
static void
handle_key(struct app *a, xkb_keycode_t code)
{
	xkb_keysym_t sym = xkb_state_key_get_one_sym(a->xkb_state, code);
	char utf8[16] = "";
	xkb_state_key_get_utf8(a->xkb_state, code, utf8, sizeof(utf8));
	bool ctrl = xkb_state_mod_name_is_active(a->xkb_state,
		XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0;
	bool alt = xkb_state_mod_name_is_active(a->xkb_state,
		XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0;
	bool shift = xkb_state_mod_name_is_active(a->xkb_state,
		XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0;
	bool logo = xkb_state_mod_name_is_active(a->xkb_state,
		XKB_MOD_NAME_LOGO, XKB_STATE_MODS_EFFECTIVE) > 0;

	if (sym != XKB_KEY_Tab && a->ncands > 0)
		forget_candidates(a);
	if (a->list.popup) {
		int row = a->list.current;
		switch (sym) {
		case XKB_KEY_Up:
		case XKB_KEY_KP_Up:
			list_move(a, row - 1);
			return;
		case XKB_KEY_Down:
		case XKB_KEY_KP_Down:
			list_move(a, row + 1);
			return;
		case XKB_KEY_Return:
		case XKB_KEY_KP_Enter:
			list_take(a);
			return;
		case XKB_KEY_Escape:
			close_list(a);
			return;
		}
		close_list(a);
	}
	switch (sym) {
	case XKB_KEY_Return:
	case XKB_KEY_KP_Enter:
		run_line(a);
		return;
	case XKB_KEY_Escape:
		a->closing = true;
		return;
	case XKB_KEY_Tab:
		complete(a);
		break;
	case XKB_KEY_Up:
	case XKB_KEY_KP_Up:
		browse_history(a, -1);
		break;
	case XKB_KEY_Down:
	case XKB_KEY_KP_Down:
		if (alt) {
			open_list(a);
			return;
		}
		browse_history(a, 1);
		break;
	case XKB_KEY_BackSpace:
		if (!delete_selection(a) && a->cursor > 0)
			delete_range(a, utf8_prev(a->text, a->cursor),
				a->cursor);
		break;
	case XKB_KEY_Delete:
	case XKB_KEY_KP_Delete:
		if (!delete_selection(a) && a->cursor < a->len)
			delete_range(a, a->cursor,
				utf8_next(a->text, a->len, a->cursor));
		break;
	case XKB_KEY_Left:
	case XKB_KEY_KP_Left:
		move_cursor(a, a->anchor != a->cursor && !shift ?
			selection_edge(a, false) :
			utf8_prev(a->text, a->cursor), shift);
		break;
	case XKB_KEY_Right:
	case XKB_KEY_KP_Right:
		move_cursor(a, a->anchor != a->cursor && !shift ?
			selection_edge(a, true) :
			utf8_next(a->text, a->len, a->cursor), shift);
		break;
	case XKB_KEY_Home:
	case XKB_KEY_KP_Home:
		move_cursor(a, 0, shift);
		break;
	case XKB_KEY_End:
	case XKB_KEY_KP_End:
		move_cursor(a, a->len, shift);
		break;
	default:
		/* Ctrl+A, E, U and K as a shell has them */
		if (ctrl && (sym == XKB_KEY_a || sym == XKB_KEY_A)) {
			move_cursor(a, 0, false);
		} else if (ctrl && (sym == XKB_KEY_e || sym == XKB_KEY_E)) {
			move_cursor(a, a->len, false);
		} else if (ctrl && (sym == XKB_KEY_u || sym == XKB_KEY_U)) {
			delete_range(a, 0, a->cursor);
		} else if (ctrl && (sym == XKB_KEY_k || sym == XKB_KEY_K)) {
			delete_range(a, a->cursor, a->len);
		} else if (!ctrl && !alt && !logo &&
			   (unsigned char)utf8[0] >= 0x20 &&
			   utf8[0] != 0x7f) {
			insert(a, utf8);
		}
		break;
	}
	draw(a);
}

/* --- Key repeat --- */

static void
set_timer(struct app *a, int first_ms, int interval_ms)
{
	struct itimerspec spec = {
		.it_value = { first_ms / 1000, (first_ms % 1000) * 1000000L },
		.it_interval = { interval_ms / 1000,
			(interval_ms % 1000) * 1000000L },
	};
	timerfd_settime(a->timer_fd, 0, &spec, NULL);
}

static void
stop_repeat(struct app *a)
{
	a->held = XKB_KEYCODE_INVALID;
	set_timer(a, 0, 0);
}

/* --- wl_keyboard --- */

static void
keyboard_keymap(void *data, struct wl_keyboard *kb, uint32_t format,
	int32_t fd, uint32_t size)
{
	struct app *a = data;
	(void)kb;
	if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
		close(fd);
		return;
	}
	char *map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (map == MAP_FAILED)
		return;
	struct xkb_keymap *keymap = xkb_keymap_new_from_buffer(a->xkb_context,
		map, size - 1, XKB_KEYMAP_FORMAT_TEXT_V1,
		XKB_KEYMAP_COMPILE_NO_FLAGS);
	munmap(map, size);
	if (!keymap)
		return;
	xkb_state_unref(a->xkb_state);
	xkb_keymap_unref(a->keymap);
	a->keymap = keymap;
	a->xkb_state = xkb_state_new(keymap);
}

static void
keyboard_enter(void *data, struct wl_keyboard *kb, uint32_t serial,
	struct wl_surface *surface, struct wl_array *keys)
{
	(void)data; (void)kb; (void)serial; (void)surface; (void)keys;
}

static void
keyboard_leave(void *data, struct wl_keyboard *kb, uint32_t serial,
	struct wl_surface *surface)
{
	(void)kb; (void)serial; (void)surface;
	stop_repeat(data);
}

static void
keyboard_key(void *data, struct wl_keyboard *kb, uint32_t serial,
	uint32_t time, uint32_t key, uint32_t state)
{
	struct app *a = data;
	(void)kb; (void)time;
	if (!a->xkb_state)
		return;
	xkb_keycode_t code = key + 8;
	if (state == WL_KEYBOARD_KEY_STATE_RELEASED) {
		if (a->held == code)
			stop_repeat(a);
		return;
	}
	a->serial = serial;
	handle_key(a, code);
	if (a->repeat_rate > 0 && !a->closing &&
	    xkb_keymap_key_repeats(a->keymap, code)) {
		a->held = code;
		set_timer(a, a->repeat_delay, 1000 / a->repeat_rate);
	} else {
		stop_repeat(a);
	}
}

static void
keyboard_modifiers(void *data, struct wl_keyboard *kb, uint32_t serial,
	uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t group)
{
	struct app *a = data;
	(void)kb; (void)serial;
	if (a->xkb_state)
		xkb_state_update_mask(a->xkb_state, depressed, latched, locked,
			0, 0, group);
}

static void
keyboard_repeat_info(void *data, struct wl_keyboard *kb, int32_t rate,
	int32_t delay)
{
	struct app *a = data;
	(void)kb;
	a->repeat_rate = rate;
	a->repeat_delay = delay;
}

static const struct wl_keyboard_listener keyboard_listener = {
	.keymap = keyboard_keymap,
	.enter = keyboard_enter,
	.leave = keyboard_leave,
	.key = keyboard_key,
	.modifiers = keyboard_modifiers,
	.repeat_info = keyboard_repeat_info,
};

/* --- wl_pointer --- */

/* The byte of the text at x: the nearer edge of the character there */
static size_t
index_at(struct app *a, double x)
{
	cairo_surface_t *surface = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, 1, 1);
	cairo_t *cr = cairo_create(surface);
	PangoLayout *layout = make_layout(cr, a, a->text, a->len);
	int index = 0, trailing = 0;
	pango_layout_xy_to_index(layout,
		(int)((x - 2 + a->scroll) * PANGO_SCALE), 0, &index,
		&trailing);
	size_t at = (size_t)index;
	while (trailing-- > 0)
		at = utf8_next(a->text, a->len, at);
	g_object_unref(layout);
	cairo_destroy(cr);
	cairo_surface_destroy(surface);
	return at < a->len ? at : a->len;
}

static bool
over_text(const struct app *a)
{
	return !a->on_list && a->pointer_y < a->line_height &&
		a->pointer_x < text_width(a);
}

static int
button_at(const struct app *a, double px, double py)
{
	for (int i = 0; i < a->nbuttons && !a->on_list; i++) {
		int x, y, w, h;
		button_box(a, i, &x, &y, &w, &h);
		if (px >= x && px < x + w && py >= y && py < y + h)
			return i;
	}
	return -1;
}

/* Another place of the pointer: what is under it, and its shape */
static void
pointer_moved(struct app *a, wl_fixed_t x, wl_fixed_t y)
{
	a->pointer_x = wl_fixed_to_double(x);
	a->pointer_y = wl_fixed_to_double(y);
	if (a->shape_device)
		wp_cursor_shape_device_v1_set_shape(a->shape_device,
			a->enter_serial, a->dragging || over_text(a) ?
			WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT :
			WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
	if (a->dragging) {
		a->cursor = index_at(a, a->pointer_x);
		draw(a);
	} else if (a->on_list) {
		int row = ((int)a->pointer_y - 1) / a->line_height;
		if (row < a->list.rows && a->list.first + row !=
				a->list.current)
			list_move(a, a->list.first + row);
	} else {
		int hover = button_at(a, a->pointer_x, a->pointer_y);
		if (hover != a->hover) {
			a->hover = hover;
			draw(a);
		}
	}
}

static void
pointer_enter(void *data, struct wl_pointer *pointer, uint32_t serial,
	struct wl_surface *surface, wl_fixed_t x, wl_fixed_t y)
{
	struct app *a = data;
	(void)pointer;
	a->enter_serial = serial;
	a->on_list = surface && surface == a->list.surface;
	pointer_moved(a, x, y);
}

static void
pointer_leave(void *data, struct wl_pointer *pointer, uint32_t serial,
	struct wl_surface *surface)
{
	struct app *a = data;
	(void)pointer; (void)serial; (void)surface;
	a->on_list = a->dragging = false;
	if (a->hover >= 0) {
		a->hover = -1;
		draw(a);
	}
}

static void
pointer_motion(void *data, struct wl_pointer *pointer, uint32_t time,
	wl_fixed_t x, wl_fixed_t y)
{
	(void)pointer; (void)time;
	pointer_moved(data, x, y);
}

static void
pointer_button(void *data, struct wl_pointer *pointer, uint32_t serial,
	uint32_t time, uint32_t button, uint32_t state)
{
	struct app *a = data;
	(void)pointer; (void)time;
	if (button != BTN_LEFT)
		return;
	if (state == WL_POINTER_BUTTON_STATE_RELEASED) {
		int pressed = a->pressed;
		a->dragging = false;
		a->pressed = -1;
		if (a->on_list) {
			list_take(a);
		} else if (pressed >= 0) {
			if (pressed == a->hover)
				press_button(a, pressed);
			draw(a);
		}
		return;
	}
	a->serial = serial;
	if (a->on_list)
		return;		/* taken when it is let go */
	forget_candidates(a);
	bool was_open = a->list.popup != NULL;
	close_list(a);
	if (over_text(a)) {
		bool shift = a->xkb_state && xkb_state_mod_name_is_active(
			a->xkb_state, XKB_MOD_NAME_SHIFT,
			XKB_STATE_MODS_EFFECTIVE) > 0;
		move_cursor(a, index_at(a, a->pointer_x), shift);
		a->dragging = true;
	} else if (a->pointer_y < a->line_height) {
		if (!was_open)
			open_list(a);
	} else {
		a->pressed = a->hover;
	}
	draw(a);
}

static void
pointer_axis(void *data, struct wl_pointer *pointer, uint32_t time,
	uint32_t axis, wl_fixed_t value)
{
	struct app *a = data;
	(void)pointer; (void)time;
	if (!a->on_list || axis != WL_POINTER_AXIS_VERTICAL_SCROLL)
		return;
	/* A row for every 10 (a wheel's step is 15 or so) */
	a->list.scrolled += wl_fixed_to_double(value);
	int rows = (int)(a->list.scrolled / 10);
	int last = (int)a->history.count - a->list.rows;
	int first = a->list.first + rows;
	first = first < 0 ? 0 : first > last ? last : first;
	a->list.scrolled -= rows * 10;
	if (rows == 0 || first == a->list.first)
		return;
	a->list.first = first;
	int row = ((int)a->pointer_y - 1) / a->line_height;
	list_move(a, first + (row < a->list.rows ? row : a->list.rows - 1));
}

static void
pointer_frame(void *data, struct wl_pointer *pointer)
{
	(void)data; (void)pointer;
}

static void
pointer_axis_source(void *data, struct wl_pointer *pointer, uint32_t source)
{
	(void)data; (void)pointer; (void)source;
}

static void
pointer_axis_stop(void *data, struct wl_pointer *pointer, uint32_t time,
	uint32_t axis)
{
	(void)data; (void)pointer; (void)time; (void)axis;
}

static void
pointer_axis_discrete(void *data, struct wl_pointer *pointer, uint32_t axis,
	int32_t steps)
{
	(void)data; (void)pointer; (void)axis; (void)steps;
}

static const struct wl_pointer_listener pointer_listener = {
	.enter = pointer_enter,
	.leave = pointer_leave,
	.motion = pointer_motion,
	.button = pointer_button,
	.axis = pointer_axis,
	.frame = pointer_frame,
	.axis_source = pointer_axis_source,
	.axis_stop = pointer_axis_stop,
	.axis_discrete = pointer_axis_discrete,
};

/* --- wl_seat, registry, xdg-shell --- */

static void
seat_capabilities(void *data, struct wl_seat *seat, uint32_t caps)
{
	struct app *a = data;
	if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !a->keyboard) {
		a->keyboard = wl_seat_get_keyboard(seat);
		wl_keyboard_add_listener(a->keyboard, &keyboard_listener, a);
	}
	/* The last one is gone (unplugged): this is dead, and another is to
	 * be asked for when there is one again */
	if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && a->keyboard) {
		stop_repeat(a);
		if (wl_keyboard_get_version(a->keyboard) >=
				WL_KEYBOARD_RELEASE_SINCE_VERSION)
			wl_keyboard_release(a->keyboard);
		else
			wl_keyboard_destroy(a->keyboard);
		a->keyboard = NULL;
	}
	if (!(caps & WL_SEAT_CAPABILITY_POINTER) && a->pointer) {
		pointer_leave(a, a->pointer, 0, NULL);
		a->pressed = -1;
		if (a->shape_device)
			wp_cursor_shape_device_v1_destroy(a->shape_device);
		a->shape_device = NULL;
		if (wl_pointer_get_version(a->pointer) >=
				WL_POINTER_RELEASE_SINCE_VERSION)
			wl_pointer_release(a->pointer);
		else
			wl_pointer_destroy(a->pointer);
		a->pointer = NULL;
	}
	if ((caps & WL_SEAT_CAPABILITY_POINTER) && !a->pointer) {
		a->pointer = wl_seat_get_pointer(seat);
		wl_pointer_add_listener(a->pointer, &pointer_listener, a);
		if (a->shape_manager)
			a->shape_device =
				wp_cursor_shape_manager_v1_get_pointer(
					a->shape_manager, a->pointer);
	}
}

static void
seat_name(void *data, struct wl_seat *seat, const char *name)
{
	(void)data; (void)seat; (void)name;
}

static const struct wl_seat_listener seat_listener = {
	.capabilities = seat_capabilities,
	.name = seat_name,
};

static void
wm_base_ping(void *data, struct xdg_wm_base *wm_base, uint32_t serial)
{
	(void)data;
	xdg_wm_base_pong(wm_base, serial);
}

static const struct xdg_wm_base_listener wm_base_listener = {
	.ping = wm_base_ping,
};

static void
registry_global(void *data, struct wl_registry *registry, uint32_t name,
	const char *interface, uint32_t version)
{
	struct app *a = data;
	if (strcmp(interface, wl_compositor_interface.name) == 0) {
		a->compositor = wl_registry_bind(registry, name,
			&wl_compositor_interface, 4);
	} else if (strcmp(interface, wl_shm_interface.name) == 0) {
		a->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
	} else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
		a->wm_base = wl_registry_bind(registry, name,
			&xdg_wm_base_interface, 1);
		xdg_wm_base_add_listener(a->wm_base, &wm_base_listener, a);
	} else if (strcmp(interface,
			zxdg_decoration_manager_v1_interface.name) == 0) {
		a->deco_manager = wl_registry_bind(registry, name,
			&zxdg_decoration_manager_v1_interface, 1);
	} else if (strcmp(interface,
			wp_cursor_shape_manager_v1_interface.name) == 0) {
		a->shape_manager = wl_registry_bind(registry, name,
			&wp_cursor_shape_manager_v1_interface, 1);
		if (a->pointer && !a->shape_device)
			a->shape_device =
				wp_cursor_shape_manager_v1_get_pointer(
					a->shape_manager, a->pointer);
	} else if (strcmp(interface, wl_seat_interface.name) == 0 &&
		   !a->seat) {
		a->seat = wl_registry_bind(registry, name, &wl_seat_interface,
			version < 5 ? version : 5);
		wl_seat_add_listener(a->seat, &seat_listener, a);
	}
}

static void
registry_global_remove(void *data, struct wl_registry *registry,
	uint32_t name)
{
	(void)data; (void)registry; (void)name;
}

static const struct wl_registry_listener registry_listener = {
	.global = registry_global,
	.global_remove = registry_global_remove,
};

static void
xdg_surface_configure(void *data, struct xdg_surface *surface,
	uint32_t serial)
{
	struct app *a = data;
	xdg_surface_ack_configure(surface, serial);
	if (!a->configured) {
		a->configured = true;
		draw(a);
	}
}

static const struct xdg_surface_listener xdg_surface_listener = {
	.configure = xdg_surface_configure,
};

static void
toplevel_configure(void *data, struct xdg_toplevel *toplevel, int32_t width,
	int32_t height, struct wl_array *states)
{
	(void)data; (void)toplevel; (void)width; (void)height; (void)states;
}

static void
toplevel_close(void *data, struct xdg_toplevel *toplevel)
{
	struct app *a = data;
	(void)toplevel;
	a->closing = true;
}

static const struct xdg_toplevel_listener toplevel_listener = {
	.configure = toplevel_configure,
	.close = toplevel_close,
};

/* --- Main --- */

static const char usage[] =
	"usage: fluxland-run [OPTION...]\n"
	"       fluxland-run [OPTION...] COMMAND [ARGUMENT...]\n"
	"A window to type a program in; a COMMAND is run without it.\n\n"
	"  -f, --font FONT      Pango font description (default \"" DEFAULT_FONT
		"\")\n"
	"  -t, --terminal CMD   run what needs a terminal as CMD -e PROGRAM\n"
	"                       (default $TERMINAL, or the first one there is)\n"
	"  -p, --persist        stay open after running a line\n"
	"  -l, --preload        begin with COMMAND in the window, not run\n"
	"  -b, --buttons        with OK, Cancel and Browse buttons\n"
	"  -v, --version        show the version and exit\n"
	"  -h, --help           show this and exit\n";

/* The arguments left, as one line: a single one is a line already, several
 * are its words */
static char *
join_arguments(char **argv)
{
	if (!argv[1])
		return strdup(argv[0]);
	char *line = NULL;
	for (; *argv; argv++) {
		char *word = wm_run_quote(*argv), *longer;
		if (!word || asprintf(&longer, "%s%s%s", line ? line : "",
				line ? " " : "", word) < 0) {
			free(word);
			free(line);
			return NULL;
		}
		free(word);
		free(line);
		line = longer;
	}
	return line;
}

int
main(int argc, char **argv)
{
	static const struct option options[] = {
		{ "font", required_argument, NULL, 'f' },
		{ "terminal", required_argument, NULL, 't' },
		{ "persist", no_argument, NULL, 'p' },
		{ "preload", no_argument, NULL, 'l' },
		{ "buttons", no_argument, NULL, 'b' },
		{ "version", no_argument, NULL, 'v' },
		{ "help", no_argument, NULL, 'h' },
		{ 0 },
	};
	const char *font_name = DEFAULT_FONT, *terminal = NULL;
	setlocale(LC_ALL, "");
#ifdef HAVE_GETTEXT
	bindtextdomain("fluxland", LOCALEDIR);
	textdomain("fluxland");
#endif
	bool persist = false, preload = false, buttons = false;
	int c;
	/* +: the options after the command are its own */
	while ((c = getopt_long(argc, argv, "+f:t:plbvh", options, NULL)) != -1) {
		switch (c) {
		case 'f':
			font_name = optarg;
			break;
		case 't':
			terminal = optarg;
			break;
		case 'p':
			persist = true;
			break;
		case 'l':
			preload = true;
			break;
		case 'b':
			buttons = true;
			break;
		case 'v':
			printf("fluxland-run %s\n", FLUXLAND_VERSION);
			return 0;
		case 'h':
			printf("%s", usage);
			return 0;
		default:
			fprintf(stderr, "%s", usage);
			return 2;
		}
	}
	char *command = argv[optind] ? join_arguments(argv + optind) : NULL;

	struct app app = { .repeat_rate = 25, .repeat_delay = 600,
		.held = XKB_KEYCODE_INVALID, .terminal = terminal,
		.persist = persist, .hover = -1, .pressed = -1 };
	app.history_path = wm_run_history_path();
	wm_run_history_load(&app.history, app.history_path);
	if (command && !preload) {
		char *line = trimmed(command);
		if (line)
			launch(&app, line);
		return 0;
	}

	app.display = wl_display_connect(NULL);
	if (!app.display) {
		fprintf(stderr, "fluxland-run: cannot connect to Wayland\n");
		return 1;
	}
	app.xkb_context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	app.timer_fd = timerfd_create(CLOCK_MONOTONIC,
		TFD_CLOEXEC | TFD_NONBLOCK);
	struct wl_registry *registry = wl_display_get_registry(app.display);
	wl_registry_add_listener(registry, &registry_listener, &app);
	wl_display_roundtrip(app.display);
	wl_display_roundtrip(app.display);
	if (!app.compositor || !app.shm || !app.wm_base) {
		fprintf(stderr, "fluxland-run: the compositor lacks "
			"wl_compositor, wl_shm or xdg-shell\n");
		return 1;
	}

	/* The line: a font's height and a little room */
	app.font = pango_font_description_from_string(font_name);
	{
		cairo_surface_t *s = cairo_image_surface_create(
			CAIRO_FORMAT_ARGB32, 1, 1);
		cairo_t *cr = cairo_create(s);
		PangoLayout *layout = make_layout(cr, &app, "Mg", 2);
		PangoRectangle logical;
		pango_layout_get_pixel_extents(layout, NULL, &logical);
		app.line_height = app.height = logical.height + 4;
		app.width = WIDTH;
		g_object_unref(layout);
		if (buttons) {
#ifdef WM_HAS_SYSTRAY
			app.nbuttons = BUTTONS;
#else
			app.nbuttons = BUTTON_BROWSE;	/* no bus */
#endif
			/* All as wide as the widest */
			int widest = 0;
			for (int i = 0; i < app.nbuttons; i++) {
				const char *label = button_label(&app, i);
				layout = make_layout(cr, &app, label,
					strlen(label));
				pango_layout_get_pixel_extents(layout, NULL,
					&logical);
				if (logical.width > widest)
					widest = logical.width;
				g_object_unref(layout);
			}
			int width = app.nbuttons * (widest + 16 + GAP) + GAP;
			if (width > app.width)
				app.width = width;
			app.height += app.line_height + 4 + 2 * GAP;
		}
		cairo_destroy(cr);
		cairo_surface_destroy(s);
	}

	app.history_pos = app.history.count;
	if (command) {
		set_line(&app, command);
		select_all(&app);
	} else if (app.history.count > 0) {
		set_line(&app, app.history.items[--app.history_pos]);
		select_all(&app);
	}

	app.surface = wl_compositor_create_surface(app.compositor);
	app.xdg_surface = xdg_wm_base_get_xdg_surface(app.wm_base,
		app.surface);
	xdg_surface_add_listener(app.xdg_surface, &xdg_surface_listener, &app);
	app.toplevel = xdg_surface_get_toplevel(app.xdg_surface);
	xdg_toplevel_add_listener(app.toplevel, &toplevel_listener, &app);
	xdg_toplevel_set_title(app.toplevel, "Run program");
	xdg_toplevel_set_app_id(app.toplevel, "fluxland-run");
	/* A window of one size */
	xdg_toplevel_set_min_size(app.toplevel, app.width, app.height);
	xdg_toplevel_set_max_size(app.toplevel, app.width, app.height);
	if (app.deco_manager) {
		app.deco = zxdg_decoration_manager_v1_get_toplevel_decoration(
			app.deco_manager, app.toplevel);
		zxdg_toplevel_decoration_v1_set_mode(app.deco,
			ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	}
	wl_surface_commit(app.surface);

	while (!app.closing) {
		int timeout = -1;
		struct pollfd fds[3] = {
			{ 0 },
			{ app.timer_fd, POLLIN, 0 },
			{ -1, 0, 0 },
		};
#ifdef WM_HAS_SYSTRAY
		timeout = process_bus(&app);
		if (app.bus) {
			fds[2].fd = sd_bus_get_fd(app.bus);
			fds[2].events = (short)sd_bus_get_events(app.bus);
		}
#endif
		fds[0].fd = wl_display_get_fd(app.display);
		fds[0].events = POLLIN;
		while (wl_display_prepare_read(app.display) != 0)
			wl_display_dispatch_pending(app.display);
		wl_display_flush(app.display);
		if (poll(fds, 3, timeout) < 0 && errno != EINTR) {
			wl_display_cancel_read(app.display);
			break;
		}
		if (fds[0].revents & POLLIN) {
			if (wl_display_read_events(app.display) < 0)
				break;
		} else {
			wl_display_cancel_read(app.display);
		}
		if (wl_display_dispatch_pending(app.display) < 0)
			break;
		if (fds[1].revents & POLLIN) {
			uint64_t expirations;
			if (read(app.timer_fd, &expirations,
				 sizeof(expirations)) > 0 &&
			    app.held != XKB_KEYCODE_INVALID && !app.closing) {
				for (uint64_t i = 0; i < expirations && i < 8;
				     i++)
					handle_key(&app, app.held);
			}
		}
	}
	return 0;
}
