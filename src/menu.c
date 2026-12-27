/*
 * fluxland - A Fluxbox-inspired Wayland compositor
 * Copyright (c) 2025 fluxland contributors
 * SPDX-License-Identifier: MIT
 *
 * menu.c - Menu state management, input handling, and interaction
 */

#define _GNU_SOURCE
#include <cairo.h>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <linux/input-event-codes.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/util/log.h>
#include <xkbcommon/xkbcommon.h>

#include "config.h"
#include "decoration.h"
#include "foreign_toplevel.h"
#include "i18n.h"
#include "ipc.h"
#include "keyboard_actions.h"
#include "command.h"
#include "menu.h"
#include "menu_parse.h"
#include "menu_render.h"
#include "output.h"
#include "rules.h"
#include "server.h"
#include "style.h"
#include "slit.h"
#include "toolbar.h"
#ifdef WM_HAS_SYSTRAY
#include "systray_menu.h"
#endif
#include "util.h"
#include "view.h"
#include "workspace.h"

#define MENU_SEARCH_TIMEOUT_MS 500

static void cancel_pending_submenu(void);

/* --- Window menu --- */

/*
 * Fluxbox's default windowmenu (data/windowmenu); "Remember..." is
 * Fluxbox's [extramenus].
 */
static const char default_window_menu[] =
	"[begin]\n"
	"  [shade]\n"
	"  [stick]\n"
	"  [maximize]\n"
	"  [iconify]\n"
	"  [raise]\n"
	"  [lower]\n"
	"  [settitledialog]\n"
	"  [sendto]\n"
	"  [layer]\n"
	"  [alpha]\n"
	"  [extramenus]\n"
	"  [separator]\n"
	"  [close]\n"
	"[end]\n";

struct wm_menu *
wm_menu_create_window_menu(struct wm_server *server)
{
	struct wm_menu *menu = wm_menu_load_string(server, default_window_menu);
	if (menu) {
		free(menu->title);
		menu->title = strdup(_("Window"));
	}
	return menu;
}

/* --- Lists rebuilt each time a menu opens --- */

static void
clear_items(struct wm_menu *menu)
{
	struct wm_menu_item *item, *tmp;
	wl_list_for_each_safe(item, tmp, &menu->items, link) {
		wl_list_remove(&item->link);
		menu_item_destroy(item);
	}
	menu->selected_index = -1;
}

static struct wm_menu_item *
append_command(struct wm_menu *menu, const char *label, const char *cmd)
{
	struct wm_menu_item *item = menu_item_create(WM_MENU_COMMAND, label);
	if (item) {
		item->command = cmd ? strdup(cmd) : NULL;
		wl_list_insert(menu->items.prev, &item->link);
	}
	return item;
}

static const char *
workspace_label(struct wm_workspace *ws, char *buf, size_t len)
{
	if (ws->name && *ws->name)
		return ws->name;
	snprintf(buf, len, "%s %d", _("Workspace"), ws->index + 1);
	return buf;
}

/* [sendto]: the workspaces to send the window to (SendToMenu) */
static void
fill_sendto_menu(struct wm_menu *menu, struct wm_server *server)
{
	clear_items(menu);
	struct wm_workspace *ws;
	wl_list_for_each(ws, &server->workspaces, link) {
		char name[64], cmd[64];
		snprintf(cmd, sizeof(cmd), "SendToWorkspace %d", ws->index + 1);
		append_command(menu, workspace_label(ws, name, sizeof(name)),
			cmd);
		/* The middle button follows it (SendToMenu) */
		struct wm_menu_item *last = wl_container_of(menu->items.prev,
			last, link);
		snprintf(cmd, sizeof(cmd), "TakeToWorkspace %d", ws->index + 1);
		last->command2 = strdup(cmd);
	}
}

/* [workspaces]: switch, add, remove (WorkspaceMenu) */
static void
fill_workspaces_menu(struct wm_menu *menu, struct wm_server *server)
{
	clear_items(menu);
	struct wm_workspace *active = wm_workspace_get_active(server);
	struct wm_workspace *ws;
	wl_list_for_each(ws, &server->workspaces, link) {
		char name[64], cmd[64];
		snprintf(cmd, sizeof(cmd), "Workspace %d", ws->index + 1);
		struct wm_menu_item *item = append_command(menu,
			workspace_label(ws, name, sizeof(name)), cmd);
		if (item)
			item->checked = ws == active;
	}
	struct wm_menu_item *sep = menu_item_create(WM_MENU_SEPARATOR, NULL);
	if (sep)
		wl_list_insert(menu->items.prev, &sep->link);
	append_command(menu, _("New Workspace"), "AddWorkspace");
	append_command(menu, _("Remove Last"), "RemoveLastWorkspace");
}

/* A window list entry's icon: the window's (clientMenu.usePixmap) */
static void
set_window_icon(struct wm_menu_item *item, struct wm_view *view)
{
	struct wm_config *cfg = view->server ? view->server->config : NULL;
	if (view->icon && (!cfg || cfg->clientmenu_use_pixmap))
		item->icon = cairo_surface_reference(view->icon);
}

/* A window list entry */
static void
append_window(struct wm_menu *menu, struct wm_view *view, bool show_ws)
{
	const char *title = view->title && *view->title ? view->title :
		view->app_id ? view->app_id : _("(untitled)");
	char label[256];
	if (!view->scene_tree->node.enabled)
		snprintf(label, sizeof(label), "( %s )", title);
	else
		snprintf(label, sizeof(label), "%s", title);
	struct wm_menu_item *item = menu_item_create(WM_MENU_WINDOW_ENTRY,
		label);
	if (!item)
		return;
	item->data = view;
	set_window_icon(item, view);
	item->checked = view == view->server->focused_view;
	if (show_ws && view->workspace) {
		char cmd[32];
		snprintf(cmd, sizeof(cmd), "%d", view->workspace->index);
		item->command = strdup(cmd);
	}
	wl_list_insert(menu->items.prev, &item->link);
}

/* [icons]: the iconified windows (Fluxbox's icon menu) */
static void
fill_icons_menu(struct wm_menu *menu, struct wm_server *server)
{
	clear_items(menu);
	struct wm_view *view;
	wl_list_for_each(view, &server->views, link) {
		if (view->mapped && !view->docked && !view->icon_hidden &&
		    !view->scene_tree->node.enabled)
			append_window(menu, view, true);
	}
}

static struct wm_view *menu_target(struct wm_menu *menu);

/* Remember...: a toggle for each attribute of the window's apps entry
 * (Remember.cc's createRememberMenu) */
static void
fill_remember_menu(struct wm_menu *menu)
{
	static const char *const labels[WM_REM_COUNT] = {
		N_("Workspace"), N_("Jump to workspace"), N_("Head"),
		N_("Dimensions"), N_("Position"), N_("Sticky"),
		N_("Decorations"), N_("Shaded"), N_("Minimized"),
		N_("Maximized"), N_("Fullscreen"), N_("Transparency"),
		N_("Layer"), N_("Save on close"),
	};
	clear_items(menu);
	struct wm_server *server = menu->server;
	struct wm_view *target = menu_target(menu);
	const char *apps = server->config ? server->config->apps_file : NULL;
	bool workspace = target && apps &&
		wm_rules_is_remembered(target, apps, WM_REM_WORKSPACE);
	for (int a = 0; a < WM_REM_COUNT; a++) {
		/* Jump goes with a remembered workspace only */
		bool enabled = target && apps &&
			(a != WM_REM_JUMP || workspace);
		struct wm_menu_item *item = menu_item_create(enabled ?
			WM_MENU_REMEMBER : WM_MENU_NOP, _(labels[a]));
		if (!item)
			continue;
		item->data = (void *)(intptr_t)a;
		item->toggle = true;
		item->checked = enabled &&
			wm_rules_is_remembered(target, apps, a);
		wl_list_insert(menu->items.prev, &item->link);
	}
}

/* Bring a menu's lists up to date before it is shown */
static void
refresh_lists(struct wm_menu *menu, int depth)
{
	if (!menu || depth > 16)
		return;
	struct wm_menu_item *item;
	wl_list_for_each(item, &menu->items, link) {
		if (!item->submenu)
			continue;
		switch (item->type) {
		case WM_MENU_SENDTO:
			fill_sendto_menu(item->submenu, menu->server);
			break;
		case WM_MENU_WORKSPACES:
			fill_workspaces_menu(item->submenu, menu->server);
			break;
		case WM_MENU_ICONS:
			fill_icons_menu(item->submenu, menu->server);
			break;
		case WM_MENU_REMEMBER:
			fill_remember_menu(item->submenu);
			break;
		default:
			refresh_lists(item->submenu, depth + 1);
			break;
		}
	}
}

struct wm_menu *
wm_menu_create_workspace_menu(struct wm_server *server)
{
	struct wm_menu *menu = menu_create(server, _("Send To..."));
	if (menu)
		fill_sendto_menu(menu, server);
	return menu;
}

/* --- Configuration submenu --- */

/*
 * A setting changed from a menu saved in the init under Fluxbox's name,
 * as Fluxbox saves its own: a reconfigure (which reads the init) keeps
 * it, and so does the next session.
 */
static void
save_config_key(struct wm_config *cfg, const char *key)
{
	static const char *const bools[][2] = {
		{ "focus_new_windows", "session.screen0.focusNewWindows" },
		{ "opaque_move", "session.screen0.opaqueMove" },
		{ "opaque_resize", "session.screen0.opaqueResize" },
		{ "workspace_warping", "session.screen0.workspacewarping" },
		{ "full_maximization", "session.screen0.fullMaximization" },
		{ "toolbar_visible", "session.screen0.toolbar.visible" },
		{ "toolbar_auto_hide", "session.screen0.toolbar.autoHide" },
		{ "toolbar_max_over", "session.screen0.toolbar.maxOver" },
		{ "iconbar_use_pixmap", "session.screen0.iconbar.usePixmap" },
		{ "slit_auto_hide", "session.screen0.slit.autoHide" },
		{ "slit_max_over", "session.screen0.slit.maxOver" },
	};
	const bool values[] = { cfg->focus_new_windows, cfg->opaque_move,
		cfg->opaque_resize, cfg->workspace_warping,
		cfg->full_maximization, cfg->toolbar_visible,
		cfg->toolbar_auto_hide, cfg->toolbar_max_over,
		cfg->iconbar_use_pixmap, cfg->slit_auto_hide,
		cfg->slit_max_over };
	for (size_t i = 0; i < sizeof(bools) / sizeof(bools[0]); i++) {
		if (strcmp(key, bools[i][0]) == 0) {
			config_set_resource(cfg, bools[i][1],
				values[i] ? "true" : "false");
			return;
		}
	}

	static const char *const focus[] = { "ClickToFocus", "MouseFocus",
		"StrictMouseFocus" };
	static const char *const tabs[] = { "TopLeft", "Top", "TopRight",
		"BottomLeft", "Bottom", "BottomRight", "LeftTop", "Left",
		"LeftBottom", "RightTop", "Right", "RightBottom" };
	static const char *const toolbar[] = { "TopLeft", "TopCenter",
		"TopRight", "BottomLeft", "BottomCenter", "BottomRight",
		"LeftTop", "LeftCenter", "LeftBottom", "RightTop",
		"RightCenter", "RightBottom" };
	static const char *const slit[] = { "TopLeft", "TopCenter",
		"TopRight", "RightTop", "RightCenter", "RightBottom",
		"BottomLeft", "BottomCenter", "BottomRight", "LeftTop",
		"LeftCenter", "LeftBottom" };
	static const char *const aligns[] = { "Left", "Relative", "Right",
		"Center" };
#define NAME(list, i) ((i) >= 0 && (size_t)(i) < \
	sizeof(list) / sizeof((list)[0]) ? (list)[i] : NULL)
	const char *res = NULL, *val = NULL;
	if (strcmp(key, "focus_policy") == 0) {
		res = "session.screen0.focusModel";
		val = NAME(focus, (int)cfg->focus_policy);
	} else if (strcmp(key, "tab_placement") == 0) {
		res = "session.screen0.tab.placement";
		val = NAME(tabs, cfg->tab_placement);
	} else if (strcmp(key, "toolbar_placement") == 0) {
		res = "session.screen0.toolbar.placement";
		val = NAME(toolbar, (int)cfg->toolbar_placement);
	} else if (strcmp(key, "slit_placement") == 0) {
		res = "session.screen0.slit.placement";
		val = NAME(slit, cfg->slit_placement);
	} else if (strcmp(key, "iconbar_alignment") == 0) {
		res = "session.screen0.iconbar.alignment";
		val = NAME(aligns, cfg->iconbar_alignment);
	} else if (strcmp(key, "iconbar_mode") == 0) {
		res = "session.screen0.iconbar.mode";
		val = cfg->iconbar_mode_spec;
	} else if (strcmp(key, "toolbar_layer") == 0 ||
		   strcmp(key, "slit_layer") == 0) {
		int layer = key[0] == 't' ? cfg->toolbar_layer : cfg->slit_layer;
		res = key[0] == 't' ? "session.screen0.toolbar.layer" :
			"session.screen0.slit.layer";
		val = layer == 6 ? "AboveDock" : layer == 2 ? "Bottom" : "Dock";
	}
#undef NAME
	if (res && val)
		config_set_resource(cfg, res, val);
}

/*
 * Handle a "config:key value" command from the config submenu.
 * Modifies the in-memory config and triggers a reconfigure.
 */
static void
handle_config_command(struct wm_server *server, const char *cmd)
{
	if (!server->config || !cmd)
		return;

	/* Parse "key value" */
	char key[64];
	int value = 0;
	const char *space = strchr(cmd, ' ');
	if (!space)
		return;
	size_t klen = (size_t)(space - cmd);
	if (klen >= sizeof(key))
		klen = sizeof(key) - 1;
	memcpy(key, cmd, klen);
	key[klen] = '\0';
	if (!safe_atoi(space + 1, &value))
		return;

	struct wm_config *cfg = server->config;

	if (strcmp(key, "focus_policy") == 0) {
		cfg->focus_policy = value;
	} else if (strcmp(key, "focus_new_windows") == 0) {
		cfg->focus_new_windows = !cfg->focus_new_windows;
	} else if (strcmp(key, "opaque_move") == 0) {
		cfg->opaque_move = !cfg->opaque_move;
	} else if (strcmp(key, "opaque_resize") == 0) {
		cfg->opaque_resize = !cfg->opaque_resize;
	} else if (strcmp(key, "workspace_warping") == 0) {
		cfg->workspace_warping = !cfg->workspace_warping;
	} else if (strcmp(key, "full_maximization") == 0) {
		cfg->full_maximization = !cfg->full_maximization;
	} else if (strcmp(key, "tab_placement") == 0) {
		cfg->tab_placement = value;
	} else if (strcmp(key, "toolbar_visible") == 0) {
		cfg->toolbar_visible = !cfg->toolbar_visible;
	} else if (strcmp(key, "toolbar_auto_hide") == 0) {
		cfg->toolbar_auto_hide = !cfg->toolbar_auto_hide;
	} else if (strcmp(key, "toolbar_max_over") == 0) {
		cfg->toolbar_max_over = !cfg->toolbar_max_over;
	} else if (strcmp(key, "toolbar_placement") == 0) {
		cfg->toolbar_placement = value;
	} else if (strcmp(key, "toolbar_layer") == 0) {
		cfg->toolbar_layer = value;
	} else if (strcmp(key, "iconbar_mode") == 0) {
		static const char *const modes[] = { "none",
			"{static groups} (minimized=yes)",
			"{static groups} (minimized=no)",
			"{static groups} (minimized=yes) (workspace)",
			"{static groups} (minimized=no) (workspace)",
			"{static groups} (workspace)", "{static groups}" };
		if (value < 0 || value >= (int)(sizeof(modes) / sizeof(*modes)))
			return;
		free(cfg->iconbar_mode_spec);
		cfg->iconbar_mode_spec = strdup(modes[value]);
	} else if (strcmp(key, "iconbar_alignment") == 0) {
		cfg->iconbar_alignment = value;
	} else if (strcmp(key, "iconbar_use_pixmap") == 0) {
		cfg->iconbar_use_pixmap = !cfg->iconbar_use_pixmap;
	} else if (strcmp(key, "slit_auto_hide") == 0) {
		cfg->slit_auto_hide = !cfg->slit_auto_hide;
	} else if (strcmp(key, "slit_max_over") == 0) {
		cfg->slit_max_over = !cfg->slit_max_over;
	} else if (strcmp(key, "slit_placement") == 0) {
		cfg->slit_placement = value;
	} else if (strcmp(key, "slit_layer") == 0) {
		cfg->slit_layer = value;
	} else {
		wlr_log(WLR_ERROR, "config menu: unknown key '%s'", key);
		return;
	}

	save_config_key(cfg, key);

	/* Apply changes directly without full reconfigure.
	 * A full wm_server_reconfigure() would re-read the config file from
	 * disk, undoing the in-memory toggle, and would destroy/recreate all
	 * menus while we're still inside a menu click handler (UAF). */
	server->focus_policy = cfg->focus_policy;
	if (server->toolbar)
		wm_toolbar_relayout(server->toolbar);
	if (server->slit && strncmp(key, "slit_", 5) == 0)
		wm_slit_relayout(server->slit);
}

static void
add_config_item(struct wm_menu *menu, const char *label, const char *cmd,
	bool toggle, bool checked)
{
	struct wm_menu_item *item = menu_item_create(WM_MENU_COMMAND, label);
	if (!item)
		return;
	item->command = strdup(cmd);
	item->toggle = toggle;
	item->checked = checked;
	wl_list_insert(menu->items.prev, &item->link);
}

/* A "config:KEY VALUE" item, one of its menu's choices */
static void
add_choice_item(struct wm_menu *menu, const char *label, const char *key,
	int value, int current)
{
	struct wm_menu_item *item = menu_item_create(WM_MENU_COMMAND, label);
	if (!item)
		return;
	char cmd[64];
	snprintf(cmd, sizeof(cmd), "config:%s %d", key, value);
	item->command = strdup(cmd);
	item->toggle = item->choice = true;
	item->checked = value == current;
	wl_list_insert(menu->items.prev, &item->link);
}

static struct wm_menu *
create_focus_submenu(struct wm_server *server)
{
	struct wm_menu *menu = menu_create(server, _("Focus Model"));
	if (!menu)
		return NULL;

	static const char *const labels[] = {
		N_("Click To Focus"),
		N_("Sloppy Focus"),
		N_("Strict Mouse Focus"),
	};

	/* In the order of their values */
	struct wm_config *cfg = server->config;
	for (int i = 0; i < (int)(sizeof(labels) / sizeof(labels[0])); i++)
		add_choice_item(menu, _(labels[i]), "focus_policy", i,
			cfg ? (int)cfg->focus_policy : -1);

	return menu;
}

static struct wm_menu *
create_tab_placement_submenu(struct wm_server *server)
{
	struct wm_menu *menu = menu_create(server, _("Tab Placement"));
	if (!menu)
		return NULL;

	static const char *const labels[] = {
		N_("Top Left"),
		N_("Top Center"),
		N_("Top Right"),
		N_("Bottom Left"),
		N_("Bottom Center"),
		N_("Bottom Right"),
		N_("Left Top"),
		N_("Left Center"),
		N_("Left Bottom"),
		N_("Right Top"),
		N_("Right Center"),
		N_("Right Bottom"),
	};

	/* In the order of their values */
	struct wm_config *cfg = server->config;
	for (int i = 0; i < (int)(sizeof(labels) / sizeof(labels[0])); i++)
		add_choice_item(menu, _(labels[i]), "tab_placement", i,
			cfg ? (int)cfg->tab_placement : -1);

	return menu;
}

/* --- The toolbar's and the slit's menus (Fluxbox's) --- */

/* A submenu of "config:KEY N" choices, the current one checked */
static struct wm_menu *
add_choice_submenu(struct wm_server *server, struct wm_menu *menu,
	const char *title, const char *key, const char *const *labels,
	const int *values, int count, int current)
{
	struct wm_menu *sub = menu_create(server, title);
	if (!sub)
		return NULL;
	for (int i = 0; i < count; i++) {
		/* A blank cell (Fluxbox's "" items in its placement grids) */
		if (!labels[i]) {
			struct wm_menu_item *blank =
				menu_item_create(WM_MENU_NOP, "");
			if (blank)
				wl_list_insert(sub->items.prev, &blank->link);
			continue;
		}
		add_choice_item(sub, _(labels[i]), key, values[i], current);
	}
	struct wm_menu_item *item = menu_item_create(WM_MENU_SUBMENU, title);
	if (!item) {
		wm_menu_destroy(sub);
		return NULL;
	}
	item->submenu = sub;
	sub->parent = menu;
	wl_list_insert(menu->items.prev, &item->link);
	return sub;
}

static int
iconbar_mode_index(const char *spec)
{
	static const char *const modes[] = { "none",
		"{static groups} (minimized=yes)",
		"{static groups} (minimized=no)",
		"{static groups} (minimized=yes) (workspace)",
		"{static groups} (minimized=no) (workspace)",
		"{static groups} (workspace)", "{static groups}" };
	for (int i = 0; spec && i < 7; i++) {
		if (strcmp(spec, modes[i]) == 0)
			return i;
	}
	return -1;
}

/*
 * Fluxbox's toolbar menu (Toolbar::setupMenus and IconbarTool's items):
 * a middle click on the toolbar.
 */
static struct wm_menu *
create_toolbar_menu(struct wm_server *server)
{
	struct wm_config *cfg = server ? server->config : NULL;
	if (!cfg)
		return NULL;
	struct wm_menu *menu = menu_create(server, _("Toolbar"));
	if (!menu)
		return NULL;
	add_config_item(menu, _("Visible"), "config:toolbar_visible 0", true,
		cfg->toolbar_visible);
	add_config_item(menu, _("Auto hide"), "config:toolbar_auto_hide 0",
		true, cfg->toolbar_auto_hide);
	add_config_item(menu, _("Maximize Over"), "config:toolbar_max_over 0",
		true, cfg->toolbar_max_over);
	static const char *const layers[] = { N_("Above Dock"), N_("Dock"),
		N_("Bottom") };
	static const int layer_values[] = { 6, 4, 2 };
	add_choice_submenu(server, menu, _("Layer..."), "toolbar_layer",
		layers, layer_values, 3, cfg->toolbar_layer);
	/* Toolbar::setupMenus: shaped as the screen, 3 wide and 5 down */
	static const char *const places[] = { N_("Top Left"), N_("Left Top"),
		N_("Left Center"), N_("Left Bottom"), N_("Bottom Left"),
		N_("Top Center"), NULL, NULL, NULL, N_("Bottom Center"),
		N_("Top Right"), N_("Right Top"), N_("Right Center"),
		N_("Right Bottom"), N_("Bottom Right") };
	static const int place_values[] = { WM_TOOLBAR_TOP_LEFT,
		WM_TOOLBAR_LEFT_TOP, WM_TOOLBAR_LEFT_CENTER,
		WM_TOOLBAR_LEFT_BOTTOM, WM_TOOLBAR_BOTTOM_LEFT,
		WM_TOOLBAR_TOP_CENTER, 0, 0, 0, WM_TOOLBAR_BOTTOM_CENTER,
		WM_TOOLBAR_TOP_RIGHT, WM_TOOLBAR_RIGHT_TOP,
		WM_TOOLBAR_RIGHT_CENTER, WM_TOOLBAR_RIGHT_BOTTOM,
		WM_TOOLBAR_BOTTOM_RIGHT };
	struct wm_menu *placement = add_choice_submenu(server, menu,
		_("Placement"), "toolbar_placement", places, place_values, 15,
		(int)cfg->toolbar_placement);
	if (placement)
		placement->min_columns = 3;

	struct wm_menu_item *sep = menu_item_create(WM_MENU_SEPARATOR, NULL);
	if (sep)
		wl_list_insert(menu->items.prev, &sep->link);
	static const char *const modes[] = { N_("None"), N_("Icons"),
		N_("NoIcons"), N_("WorkspaceIcons"), N_("WorkspaceNoIcons"),
		N_("Workspace"), N_("All Windows") };
	static const int mode_values[] = { 0, 1, 2, 3, 4, 5, 6 };
	add_choice_submenu(server, menu, _("Iconbar Mode"), "iconbar_mode",
		modes, mode_values, 7, iconbar_mode_index(cfg->iconbar_mode_spec));
	static const char *const aligns[] = { N_("Left"), N_("Relative"),
		N_("Right") };
	static const int align_values[] = { 0, 1, 2 };
	add_choice_submenu(server, menu, _("Alignment"), "iconbar_alignment",
		aligns, align_values, 3, cfg->iconbar_alignment);
	add_config_item(menu, _("Show Pictures"), "config:iconbar_use_pixmap 0",
		true, cfg->iconbar_use_pixmap);
	return menu;
}

void
wm_menu_show_toolbar_menu(struct wm_server *server, int x, int y)
{
	if (!server)
		return;
	wm_menu_hide_all(server);
	struct wm_menu *menu = create_toolbar_menu(server);
	if (!menu)
		return;
	server->custom_menu = menu;
	wm_menu_show(menu, x, y);
}

/* Fluxbox's slit menu (Slit::setupMenu): a right click on the slit */
static struct wm_menu *
create_slit_menu(struct wm_server *server)
{
	struct wm_config *cfg = server ? server->config : NULL;
	if (!cfg)
		return NULL;
	struct wm_menu *menu = menu_create(server, _("Slit"));
	if (!menu)
		return NULL;
	/* Slit::setupMenu: 3 wide and 5 down, shaped as the screen */
	static const char *const places[] = { N_("Top Left"), N_("Left Top"),
		N_("Left Center"), N_("Left Bottom"), N_("Bottom Left"),
		N_("Top Center"), NULL, NULL, NULL, N_("Bottom Center"),
		N_("Top Right"), N_("Right Top"), N_("Right Center"),
		N_("Right Bottom"), N_("Bottom Right") };
	static const int place_values[] = { 0, 9, 10, 11, 6, 1, 0, 0, 0, 7, 2,
		3, 4, 5, 8 };
	struct wm_menu *placement = add_choice_submenu(server, menu,
		_("Placement"), "slit_placement", places, place_values, 15,
		cfg->slit_placement);
	if (placement)
		placement->min_columns = 3;
	static const char *const layers[] = { N_("Above Dock"), N_("Dock"),
		N_("Bottom") };
	static const int layer_values[] = { 6, 4, 2 };
	add_choice_submenu(server, menu, _("Layer..."), "slit_layer", layers,
		layer_values, 3, cfg->slit_layer);
	add_config_item(menu, _("Auto hide"), "config:slit_auto_hide 0", true,
		cfg->slit_auto_hide);
	add_config_item(menu, _("Maximize Over"), "config:slit_max_over 0",
		true, cfg->slit_max_over);
	return menu;
}

void
wm_menu_show_slit_menu(struct wm_server *server, int x, int y)
{
	if (!server)
		return;
	wm_menu_hide_all(server);
	struct wm_menu *menu = create_slit_menu(server);
	if (!menu)
		return;
	server->custom_menu = menu;
	wm_menu_show(menu, x, y);
}

struct wm_menu *
wm_menu_create_config_menu(struct wm_server *server)
{
	struct wm_menu *menu = menu_create(server, _("Configuration"));
	if (!menu)
		return NULL;

	/* Focus Model submenu */
	struct wm_menu_item *focus_item = menu_item_create(
		WM_MENU_SUBMENU, _("Focus Model"));
	if (focus_item) {
		focus_item->submenu = create_focus_submenu(server);
		if (focus_item->submenu)
			focus_item->submenu->parent = menu;
		wl_list_insert(menu->items.prev, &focus_item->link);
	}

	/* Boolean toggles */
	struct { const char *label; const char *cmd; } toggles[] = {
		{N_("Focus New Windows"),  "config:focus_new_windows 0"},
		{N_("Opaque Move"),        "config:opaque_move 0"},
		{N_("Opaque Resize"),      "config:opaque_resize 0"},
		{N_("Workspace Warping"),  "config:workspace_warping 0"},
		{N_("Full Maximization"),  "config:full_maximization 0"},
	};

	/* Current config state for toggle indicators */
	struct wm_config *cfg = server->config;
	bool checked[] = {
		cfg ? cfg->focus_new_windows : false,
		cfg ? cfg->opaque_move : false,
		cfg ? cfg->opaque_resize : false,
		cfg ? cfg->workspace_warping : false,
		cfg ? cfg->full_maximization : false,
	};

	for (size_t i = 0; i < sizeof(toggles) / sizeof(toggles[0]); i++) {
		struct wm_menu_item *item = menu_item_create(
			WM_MENU_COMMAND, _(toggles[i].label));
		if (item) {
			item->command = strdup(toggles[i].cmd);
			item->toggle = true;
			item->checked = checked[i];
			wl_list_insert(menu->items.prev, &item->link);
		}
	}

	/* Separator */
	struct wm_menu_item *sep = menu_item_create(
		WM_MENU_SEPARATOR, NULL);
	if (sep)
		wl_list_insert(menu->items.prev, &sep->link);

	/* Tab Placement submenu */
	struct wm_menu_item *tab_item = menu_item_create(
		WM_MENU_SUBMENU, _("Tab Placement"));
	if (tab_item) {
		tab_item->submenu = create_tab_placement_submenu(server);
		if (tab_item->submenu)
			tab_item->submenu->parent = menu;
		wl_list_insert(menu->items.prev, &tab_item->link);
	}

	/* The toolbar's and the slit's menus (Screen::addConfigMenu) */
	struct wm_menu *(*const create[])(struct wm_server *) = {
		create_toolbar_menu, create_slit_menu };
	const char *const titles[] = { N_("Toolbar"), N_("Slit") };
	for (int i = 0; i < 2; i++) {
		struct wm_menu_item *item = menu_item_create(WM_MENU_SUBMENU,
			_(titles[i]));
		if (!item)
			continue;
		item->submenu = create[i](server);
		if (item->submenu)
			item->submenu->parent = menu;
		wl_list_insert(menu->items.prev, &item->link);
	}

	return menu;
}

/* --- Workspace switching menu (for [workspaces] directive) --- */

struct wm_menu *
wm_menu_create_ws_switch_menu(struct wm_server *server)
{
	struct wm_menu *menu = menu_create(server, _("Workspaces"));
	if (menu)
		fill_workspaces_menu(menu, server);
	return menu;
}

/* --- Window list menu --- */

struct wm_menu *
wm_menu_create_window_list(struct wm_server *server)
{
	struct wm_menu *menu = menu_create(server, _("Windows"));
	if (!menu) {
		return NULL;
	}

	struct wm_workspace *ws;
	wl_list_for_each(ws, &server->workspaces, link) {
		/* Collect views on this workspace */
		bool has_views = false;
		struct wm_view *view;
		wl_list_for_each(view, &server->views, link) {
			if (view->workspace == ws || view->sticky) {
				has_views = true;
				break;
			}
		}
		if (!has_views) {
			continue;
		}

		/* Add workspace header as a nop/separator label */
		char ws_label[128];
		snprintf(ws_label, sizeof(ws_label), "%d: %s",
			ws->index + 1,
			ws->name ? ws->name : "Workspace");
		struct wm_menu_item *header = menu_item_create(
			WM_MENU_NOP, ws_label);
		if (header) {
			wl_list_insert(menu->items.prev, &header->link);
		}

		/* Add each view on this workspace */
		wl_list_for_each(view, &server->views, link) {
			if (view->workspace != ws && !view->sticky) {
				continue;
			}
			const char *title = view->title;
			if (!title || !*title) {
				title = view->app_id ? view->app_id :
					"(untitled)";
			}

			bool is_iconified =
				!view->scene_tree->node.enabled;
			bool is_focused =
				(view == server->focused_view);
			bool is_shaded = view->decoration &&
				view->decoration->content_height == 0;

			/* Build state indicator suffix */
			char suffix[16] = "";
			size_t spos = 0;
			if (view->sticky)
				spos += snprintf(suffix + spos,
					sizeof(suffix) - spos, " [s]");
			if (view->maximized)
				spos += snprintf(suffix + spos,
					sizeof(suffix) - spos, " [M]");
			if (is_shaded)
				snprintf(suffix + spos,
					sizeof(suffix) - spos, " [S]");

			char entry_label[256];
			if (is_iconified) {
				snprintf(entry_label, sizeof(entry_label),
					"[%s]%s", title, suffix);
			} else if (is_focused) {
				snprintf(entry_label, sizeof(entry_label),
					"* %s%s", title, suffix);
			} else {
				snprintf(entry_label, sizeof(entry_label),
					"  %s%s", title, suffix);
			}

			struct wm_menu_item *item = menu_item_create(
				WM_MENU_WINDOW_ENTRY, entry_label);
			if (item) {
				item->data = view;
				set_window_icon(item, view);
				/* Store workspace index for switching */
				char cmd[32];
				snprintf(cmd, sizeof(cmd), "%d",
					ws->index);
				item->command = strdup(cmd);
				wl_list_insert(menu->items.prev,
					&item->link);
			}
		}
	}

	return menu;
}

/* --- Display --- */

void
wm_menu_show(struct wm_menu *menu, int x, int y)
{
	/* A menu opening lists the workspaces and windows as they are */
	if (menu && !menu->parent)
		refresh_lists(menu, 0);
	if (!menu || !menu->server) {
		return;
	}

	struct wm_server *server = menu->server;
	struct wm_style *style = server->style;

	/* Hide if already visible (re-show) */
	if (menu->visible) {
		wm_menu_hide(menu);
	}

	menu_compute_layout(menu, style);

	/* Clamp menu position to the output containing the cursor */
	int out_x = 0, out_y = 0;
	int out_w = 0, out_h = 0;
	struct wlr_output *wlr_output =
		wlr_output_layout_output_at(server->output_layout, x, y);
	if (wlr_output) {
		/* Find our wm_output wrapper for usable area */
		struct wm_output *wm_out;
		wl_list_for_each(wm_out, &server->outputs, link) {
			if (wm_out->wlr_output == wlr_output) {
				/* usable_area is in layout coordinates */
				out_x = wm_out->usable_area.x;
				out_y = wm_out->usable_area.y;
				out_w = wm_out->usable_area.width;
				out_h = wm_out->usable_area.height;
				break;
			}
		}
	}
	if (out_w > 0 && out_h > 0) {
		if (x + menu->width > out_x + out_w) {
			x = out_x + out_w - menu->width;
		}
		if (y + menu->height > out_y + out_h) {
			y = out_y + out_h - menu->height;
		}
		if (x < out_x) {
			x = out_x;
		}
		if (y < out_y) {
			y = out_y;
		}
	}

	menu->x = x;
	menu->y = y;
	menu->selected_index = -1;

	/* Create scene tree for this menu */
	menu->scene_tree = wlr_scene_tree_create(server->scene->tree.node.parent ?
		&server->scene->tree : &server->scene->tree);
	if (!menu->scene_tree) {
		return;
	}
	wlr_scene_node_set_position(&menu->scene_tree->node, x, y);
	/* Raise menu tree above everything else */
	wlr_scene_node_raise_to_top(&menu->scene_tree->node);

	int bw = menu->border_width;

	/* Border background rect */
	/* menu.alpha (MenuTheme::setAlpha) */
	float alpha = (server->config ? server->config->menu_alpha : 255) /
		255.0f;
	float border_color[4];
	wm_color_to_float4(&style->menu_border_color, border_color);
	for (int i = 0; i < 4; i++)
		border_color[i] *= alpha;	/* premultiplied */
	/* menu.roundCorners (Menu's FbTk::Shape): every part cut at the
	 * menu's corners, the border drawn as a buffer to be cut */
	uint8_t corners = style->menu_round_corners;
	if (corners) {
		cairo_surface_t *bs = cairo_image_surface_create(
			CAIRO_FORMAT_ARGB32, menu->width, menu->height);
		cairo_t *bcr = cairo_create(bs);
		const struct wm_color *bc = &style->menu_border_color;
		cairo_set_source_rgb(bcr, bc->r / 255.0, bc->g / 255.0,
			bc->b / 255.0);
		cairo_paint(bcr);
		/* Only the lines: the title and items aren't over it, or
		 * menu.alpha would apply twice there */
		cairo_set_operator(bcr, CAIRO_OPERATOR_CLEAR);
		cairo_rectangle(bcr, bw, bw, menu->width - 2 * bw,
			menu->items_y - 2 * bw);
		cairo_rectangle(bcr, bw, menu->items_y, menu->width - 2 * bw,
			menu->height - menu->items_y - bw);
		cairo_fill(bcr);
		cairo_destroy(bcr);

		/*
		 * Shape::update cuts the inner area by its own corners
		 * (ShapeClip) and the whole window, border included, by
		 * its own (ShapeBounding): what lies between the two cuts
		 * is the border, so it follows the arc.  The pixels the
		 * inner cut takes get the border's color, then the outer
		 * cut takes its own.
		 */
		int iw = menu->width - 2 * bw, ih = menu->height - 2 * bw;
		if (bw > 0 && iw > 0 && ih > 0) {
			cairo_surface_flush(bs);
			unsigned char *bd = cairo_image_surface_get_data(bs);
			int bstride = cairo_image_surface_get_stride(bs);
			uint32_t bpx = 0xff000000u | ((uint32_t)bc->r << 16) |
				((uint32_t)bc->g << 8) | bc->b;
			for (int cy = 0; cy < 2; cy++) {
				for (int cx = 0; cx < 2; cx++) {
					int x0 = cx ? iw - 8 : 0;
					int y0 = cy ? ih - 8 : 0;
					for (int py = y0; py < y0 + 8; py++) {
						for (int px = x0; px < x0 + 8;
						     px++) {
							if (px < 0 || py < 0 ||
							    px >= iw || py >= ih ||
							    !wm_corner_cut_at(iw,
								ih, corners,
								px, py))
								continue;
							*(uint32_t *)(bd +
								(size_t)(bw + py) *
								bstride +
								(size_t)(bw + px) *
								4) = bpx;
						}
					}
				}
			}
			cairo_surface_mark_dirty(bs);
		}
		wm_cut_corners(bs, 0, 0, menu->width, menu->height, corners);
		struct wlr_buffer *bb = wlr_buffer_from_cairo(bs);
		struct wlr_scene_buffer *border =
			wlr_scene_buffer_create(menu->scene_tree, bb);
		if (border)
			wlr_scene_buffer_set_opacity(border, alpha);
		if (bb)
			wlr_buffer_drop(bb);
	} else if (bw > 0) {
		/* The border lines and the one under the title, nothing
		 * behind the title and items: menu.alpha applies once, as
		 * to Fluxbox's menu window */
		const struct { int x, y, w, h; } lines[] = {
			{ 0, 0, menu->width, bw },
			{ 0, menu->height - bw, menu->width, bw },
			{ 0, bw, bw, menu->height - 2 * bw },
			{ menu->width - bw, bw, bw, menu->height - 2 * bw },
			{ bw, menu->items_y - bw, menu->width - 2 * bw, bw },
		};
		for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++) {
			if (lines[i].w <= 0 || lines[i].h <= 0)
				continue;
			struct wlr_scene_rect *line = wlr_scene_rect_create(
				menu->scene_tree, lines[i].w, lines[i].h,
				border_color);
			if (line)
				wlr_scene_node_set_position(&line->node,
					lines[i].x, lines[i].y);
		}
	}

	/* Title bar */
	cairo_surface_t *title_surf = render_menu_title(menu, style);
	/* The inner area's own corners (see the border above) */
	wm_cut_corners(title_surf, 0, 0, menu->width - 2 * bw,
		menu->height - 2 * bw, corners);
	struct wlr_buffer *title_buf = wlr_buffer_from_cairo(title_surf);
	menu->title_buf = wlr_scene_buffer_create(menu->scene_tree, title_buf);
	if (title_buf) {
		wlr_buffer_drop(title_buf);
	}
	wlr_scene_node_set_position(&menu->title_buf->node, bw, bw);

	/* Items area */
	cairo_surface_t *items_surf = render_menu_items(menu, style);
	wm_cut_corners(items_surf, 0, menu->items_y - bw,
		menu->width - 2 * bw, menu->height - 2 * bw, corners);
	struct wlr_buffer *items_buf = wlr_buffer_from_cairo(items_surf);
	menu->items_buf = wlr_scene_buffer_create(menu->scene_tree, items_buf);
	if (items_buf) {
		wlr_buffer_drop(items_buf);
	}
	wlr_scene_node_set_position(&menu->items_buf->node,
		bw, menu->items_y);
	wlr_scene_buffer_set_opacity(menu->title_buf, alpha);
	wlr_scene_buffer_set_opacity(menu->items_buf, alpha);

	menu->visible = true;

	/* Broadcast menu_opened IPC event for screen readers */
	{
		char esc_title[256], buf[512];
		const char *t = menu->title ? menu->title : "";
		size_t j = 0;
		for (size_t i = 0; t[i] && j + 1 < sizeof(esc_title); i++) {
			unsigned char c = (unsigned char)t[i];
			if (c == '"' || c == '\\') {
				if (j + 2 >= sizeof(esc_title)) break;
				esc_title[j++] = '\\';
			}
			if (c >= 0x20) esc_title[j++] = c;
		}
		esc_title[j] = '\0';
		snprintf(buf, sizeof(buf),
			"{\"event\":\"menu_opened\","
			"\"title\":\"%s\","
			"\"items\":%d}",
			esc_title, menu->item_count);
		wm_ipc_broadcast_event(&server->ipc,
			WM_IPC_EVENT_MENU, buf);
	}
}

/*
 * A press in a menu, as FbTk::Menu keeps it: its title dragged with the
 * left button (or the right one, to close it on release), or an item
 * pressed, which runs on release over it
 */
static struct {
	struct wm_menu *menu;
	bool dragging, closing;
	double dx, dy;
} menu_press;

/* The menu whose item is being executed; NULL once it is destroyed */
static struct wm_menu *running_menu;

void
wm_menu_hide(struct wm_menu *menu)
{
	if (!menu || !menu->visible) {
		return;
	}
	if (menu_press.menu == menu)
		memset(&menu_press, 0, sizeof(menu_press));

	/* Hide any open submenu */
	struct wm_menu_item *item;
	wl_list_for_each(item, &menu->items, link) {
		if (item->submenu && item->submenu->visible) {
			wm_menu_hide(item->submenu);
		}
	}

	if (menu->scene_tree) {
		wlr_scene_node_destroy(&menu->scene_tree->node);
		menu->scene_tree = NULL;
	}

	menu->title_buf = NULL;
	menu->items_buf = NULL;
	menu->hilite_rect = NULL;
	menu->visible = false;
	menu->selected_index = -1;
	if (menu->on_close) {
		void (*on_close)(struct wm_menu *, void *) = menu->on_close;
		menu->on_close = NULL;
		on_close(menu, menu->on_close_data);
	}

	/* Clear search buffer */
	menu->search_len = 0;
	menu->search_buf[0] = '\0';

	cancel_pending_submenu();

	/* Broadcast menu_closed IPC event for screen readers */
	if (menu->server) {
		char esc_title[256], buf[512];
		const char *t = menu->title ? menu->title : "";
		size_t j = 0;
		for (size_t i = 0; t[i] && j + 1 < sizeof(esc_title); i++) {
			unsigned char c = (unsigned char)t[i];
			if (c == '"' || c == '\\') {
				if (j + 2 >= sizeof(esc_title)) break;
				esc_title[j++] = '\\';
			}
			if (c >= 0x20) esc_title[j++] = c;
		}
		esc_title[j] = '\0';
		snprintf(buf, sizeof(buf),
			"{\"event\":\"menu_closed\","
			"\"title\":\"%s\"}",
			esc_title);
		wm_ipc_broadcast_event(&menu->server->ipc,
			WM_IPC_EVENT_MENU, buf);
	}
}

void
wm_menu_hide_all(struct wm_server *server)
{
	if (!server) {
		return;
	}

	if (server->root_menu && server->root_menu->visible) {
		wm_menu_hide(server->root_menu);
	}
	if (server->window_menu && server->window_menu->visible) {
		wm_menu_hide(server->window_menu);
	}
	if (server->window_list_menu) {
		wm_menu_destroy(server->window_list_menu);
		server->window_list_menu = NULL;
	}
	if (server->workspace_menu) {
		wm_menu_destroy(server->workspace_menu);
		server->workspace_menu = NULL;
	}
	if (server->client_menu) {
		wm_menu_destroy(server->client_menu);
		server->client_menu = NULL;
	}
	if (server->custom_menu) {
		wm_menu_destroy(server->custom_menu);
		server->custom_menu = NULL;
	}
}

/* --- Hit testing --- */

/*
 * Given layout coordinates, determine if they hit this menu.
 * Returns the item index (0-based) or -1 if not hit.
 */
static int
menu_item_at(struct wm_menu *menu, double lx, double ly)
{
	if (!menu || !menu->visible) {
		return -1;
	}

	int bw = menu->border_width;
	double rx = lx - menu->x - bw;
	double ry = ly - menu->y - menu->items_y;

	if (rx < 0 || rx >= menu->width - 2 * bw) {
		return -1;
	}
	if (ry < 0) {
		return -1;
	}

	/* Its column, then its row (Menu::buttonPressEvent) */
	int ih = menu->item_height > 0 ? menu->item_height : 1;
	int rows = menu->rows > 0 ? menu->rows : menu->item_count;
	int item_w = menu->item_w > 0 ? menu->item_w : menu->width - 2 * bw;
	int column = (int)(rx / item_w);
	int row = (int)(ry / ih);
	if (row >= rows)
		return -1;
	int index = column * rows + row;
	return index < menu->item_count ? index : -1;
}

/*
 * Check if layout coordinates are within this menu's bounds (including border).
 */
static bool
menu_contains_point(struct wm_menu *menu, double lx, double ly)
{
	if (!menu || !menu->visible) {
		return false;
	}
	return lx >= menu->x && lx < menu->x + menu->width &&
	       ly >= menu->y && ly < menu->y + menu->height;
}

/*
 * Get the nth item from the menu.
 */
static struct wm_menu_item *
menu_get_item(struct wm_menu *menu, int index)
{
	int i = 0;
	struct wm_menu_item *item;
	wl_list_for_each(item, &menu->items, link) {
		if (i == index) {
			return item;
		}
		i++;
	}
	return NULL;
}

/* --- Find deepest visible menu --- */

static struct wm_menu *
find_deepest_visible(struct wm_menu *menu)
{
	if (!menu || !menu->visible) {
		return NULL;
	}

	struct wm_menu_item *item;
	wl_list_for_each(item, &menu->items, link) {
		if (item->submenu && item->submenu->visible) {
			struct wm_menu *deeper =
				find_deepest_visible(item->submenu);
			if (deeper) {
				return deeper;
			}
		}
	}

	return menu;
}

/* --- Find visible menu containing point --- */

static struct wm_menu *
find_menu_at(struct wm_menu *menu, double lx, double ly)
{
	if (!menu || !menu->visible) {
		return NULL;
	}

	/* Check submenus first (they're on top) */
	struct wm_menu_item *item;
	wl_list_for_each(item, &menu->items, link) {
		if (item->submenu && item->submenu->visible) {
			struct wm_menu *hit = find_menu_at(item->submenu,
				lx, ly);
			if (hit) {
				return hit;
			}
		}
	}

	if (menu_contains_point(menu, lx, ly)) {
		return menu;
	}

	return NULL;
}

/* --- Action execution --- */

static bool
view_alive(struct wm_server *server, struct wm_view *view)
{
	struct wm_view *v;
	wl_list_for_each(v, &server->views, link) {
		if (v == view)
			return true;
	}
	return false;
}

/*
 * The window an item acts on: for the window menu, the window it was
 * opened for (FbMenu::window()); otherwise the focused one.
 */
static struct wm_view *
menu_target(struct wm_menu *menu)
{
	struct wm_server *server = menu->server;
	struct wm_menu *root = menu;
	while (root->parent)
		root = root->parent;
	if (root == server->window_menu && server->menu_view &&
	    view_alive(server, server->menu_view))
		return server->menu_view;
	return server->focused_view;
}

static void execute_menu_item_now(struct wm_menu *menu,
	struct wm_menu_item *item, struct wm_view *target, uint32_t button);

/* Returns whether the menu is still there: Reconfigure, for one, destroys
 * them all */
static bool
execute_menu_item_button(struct wm_menu *menu, struct wm_menu_item *item,
	uint32_t button)
{
	if (!menu || !item) {
		return menu != NULL;
	}
	struct wm_server *server = menu->server;
	struct wm_view *target = menu_target(menu);
	running_menu = menu;
	server->menu_executing = true;
	execute_menu_item_now(menu, item, target, button);
	server->menu_executing = false;
	bool alive = running_menu == menu;
	running_menu = NULL;
	return alive;
}

static void
execute_menu_item(struct wm_menu *menu, struct wm_menu_item *item)
{
	execute_menu_item_button(menu, item, BTN_LEFT);
}

/*
 * Does clicking it close the menu (MenuItem::click)? Not the toggles
 * (BoolMenuItem, IntMenuItem) nor the ones taking several buttons
 * (MultiButtonMenuItem: Maximize, the SendTo workspaces), nor with
 * Control held.
 */
static bool
item_closes_menu(struct wm_menu *menu, struct wm_menu_item *item)
{
	struct wlr_keyboard *kb = menu->server && menu->server->seat ?
		wlr_seat_get_keyboard(menu->server->seat) : NULL;
	if (kb && (wlr_keyboard_get_modifiers(kb) & WLR_MODIFIER_CTRL))
		return false;
	switch (item->type) {
	case WM_MENU_SHADE:
	case WM_MENU_STICK:
	case WM_MENU_ICONIFY:
	case WM_MENU_MAXIMIZE:
	case WM_MENU_REMEMBER:
		return false;
	case WM_MENU_COMMAND:
		return !(item->command &&
			strncmp(item->command, "config:", 7) == 0) &&
			!item->command2;
	default:
		return true;
	}
}

static void
execute_menu_item_now(struct wm_menu *menu, struct wm_menu_item *item,
	struct wm_view *target, uint32_t button)
{
	struct wm_server *server = menu->server;

	switch (item->type) {
	case WM_MENU_EXEC:
		if (item->command) {
			wlr_log(WLR_INFO, "menu exec: %s", item->command);
			wm_spawn_command(item->command);
		}
		break;

	case WM_MENU_RECONFIG:
		wlr_log(WLR_INFO, "menu: %s", "reconfig");
		wm_execute_action(server, WM_ACTION_RECONFIGURE, NULL);
		break;

	case WM_MENU_RESTART:
		wlr_log(WLR_INFO, "menu: %s", "restart");
		if (item->command) {
			/* Restart with different window manager */
			wm_spawn_command(item->command);
			wl_display_terminate(server->wl_display);
		} else {
			/* Restart: reload configuration */
			wm_execute_action(server, WM_ACTION_RECONFIGURE,
				NULL);
		}
		break;

	case WM_MENU_EXIT:
		wlr_log(WLR_INFO, "menu: %s", "exit");
		wl_display_terminate(server->wl_display);
		break;

	case WM_MENU_STYLE:
		if (item->command) {
			wlr_log(WLR_INFO, "menu: load style %s",
				item->command);
			wm_server_set_style(server, item->command);
		}
		break;

	case WM_MENU_SHADE:
		wm_execute_action_on(server, WM_ACTION_SHADE, NULL, target);
		break;

	case WM_MENU_STICK:
		wm_execute_action_on(server, WM_ACTION_STICK, NULL, target);
		break;

	case WM_MENU_MAXIMIZE:
		/* Left: both ways, middle: up and down, right: across */
		wm_execute_action_on(server, button == BTN_MIDDLE ?
			WM_ACTION_MAXIMIZE_VERT : button == BTN_RIGHT ?
			WM_ACTION_MAXIMIZE_HORIZ : WM_ACTION_MAXIMIZE, NULL,
			target);
		break;

	case WM_MENU_ICONIFY:
		wm_execute_action_on(server, WM_ACTION_MINIMIZE, NULL, target);
		break;

	case WM_MENU_CLOSE:
		wm_execute_action_on(server, WM_ACTION_CLOSE, NULL, target);
		break;

	case WM_MENU_KILL:
		wm_execute_action_on(server, WM_ACTION_KILL, NULL, target);
		break;

	case WM_MENU_RAISE:
		wm_execute_action_on(server, WM_ACTION_RAISE, NULL, target);
		break;

	case WM_MENU_LOWER:
		wm_execute_action_on(server, WM_ACTION_LOWER, NULL, target);
		break;

	case WM_MENU_COMMAND:
		if (item->command) {
			/* The middle button's own (SendTo's: and follow) */
			const char *command = button == BTN_MIDDLE &&
				item->command2 ? item->command2 : item->command;
			wlr_log(WLR_INFO, "menu command: %s", command);
			/* Config submenu commands use "config:" prefix */
			if (strncmp(command, "config:", 7) == 0) {
				handle_config_command(server, command + 7);
				/* Show it: turned on or off, or chosen in
				 * place of the others */
				struct wm_menu_item *other;
				wl_list_for_each(other, &menu->items, link) {
					if (item->choice && other->choice)
						other->checked = false;
				}
				item->checked = item->choice || !item->checked;
				break;
			}
			/*
			 * Full command language (MacroCmd, If, ...). Parse
			 * first: the command may reconfigure and free the menu.
			 */
			struct wm_command *cmd = wm_command_parse(command);
			if (!cmd) {
				wlr_log(WLR_ERROR, "menu: bad command '%s'",
					command);
				break;
			}
			wm_command_execute(server, cmd, target);
			wm_command_destroy(cmd);
		}
		break;

	case WM_MENU_WINDOW_ENTRY: {
		/* Switch to workspace and focus the entry view */
		struct wm_view *entry = item->data;
		if (!entry) {
			break;
		}
		/* Validate the view still exists (may have been destroyed
		 * while the menu was open) */
		bool found = false;
		struct wm_view *v;
		wl_list_for_each(v, &server->views, link) {
			if (v == entry) {
				found = true;
				break;
			}
		}
		if (!found) {
			wlr_log(WLR_DEBUG, "%s", "menu: entry view no longer exists");
			break;
		}
		/* Switch to the view's workspace */
		if (item->command) {
			int ws_idx;
			if (safe_atoi(item->command, &ws_idx))
				wm_workspace_switch(server, ws_idx);
		}
		/* De-iconify if minimized */
		if (!entry->scene_tree->node.enabled) {
			entry->minimized = false;
			wlr_scene_node_set_enabled(
				&entry->scene_tree->node, true);
			wm_foreign_toplevel_set_minimized(entry, false);
		}
		/* Focus and raise */
		wm_focus_view(entry,
			wm_view_surface(entry));
		wm_view_raise(entry);
		break;
	}

	case WM_MENU_REMEMBER:
		/* One attribute remembered or forgotten (RememberMenuItem);
		 * the toggles shown again: Jump may come or go */
		if (target && server->config && server->config->apps_file) {
			wm_rules_toggle_remembered(target,
				server->config->apps_file,
				(enum wm_remember_attr)(intptr_t)item->data);
			fill_remember_menu(menu);
		}
		break;

	case WM_MENU_CALLBACK:
		if (item->callback)
			item->callback(server, item->callback_data);
		break;

	case WM_MENU_ICONS:
	case WM_MENU_CONFIG:
	case WM_MENU_DBUSMENU:
#ifdef WM_HAS_SYSTRAY
		/* command is "bus path id": the application is told */
		wm_systray_menu_activate(server, item->command);
#endif
		break;

	case WM_MENU_WORKSPACES:
	case WM_MENU_SENDTO:
	case WM_MENU_LAYER:
	case WM_MENU_SUBMENU:
	case WM_MENU_SEPARATOR:
	case WM_MENU_NOP:
	case WM_MENU_INCLUDE:
	case WM_MENU_STYLESDIR:
		/* These are handled structurally, not as actions */
		break;
	}
}

/* --- Submenu positioning helper --- */

/*
 * Compute the position for a submenu, flipping to the left if it would
 * go off the right edge of the output.
 */
static void
submenu_position(struct wm_menu *parent, int index, int *out_x, int *out_y)
{
	/* Menu::drawSubmenu: over the right border of the item's column,
	 * its first item level with the item (its title above, as the
	 * parent's) */
	struct wm_server *server = parent->server;
	int bw = parent->border_width;
	int rows = parent->rows > 0 ? parent->rows : parent->item_count;
	int column = rows > 0 ? index / rows : 0;
	int row = rows > 0 ? index % rows : index;
	int item_w = parent->item_w > 0 ? parent->item_w :
		parent->width - 2 * bw;
	int sub_x = parent->x + item_w * (column + 1) + bw;
	int sub_y = parent->y + row * parent->item_height;

	/* Get output bounds at the parent menu position */
	struct wlr_output *wlr_output = wlr_output_layout_output_at(
		server->output_layout, parent->x, parent->y);
	if (wlr_output) {
		struct wm_output *wm_out;
		wl_list_for_each(wm_out, &server->outputs, link) {
			if (wm_out->wlr_output == wlr_output) {
				int out_right = wm_out->usable_area.x +
					wm_out->usable_area.width;
				int out_left = wm_out->usable_area.x;
				/* Flip to left side if overflowing right */
				if (sub_x + parent->width > out_right) {
					sub_x = parent->x - parent->width + bw;
					if (sub_x < out_left) {
						sub_x = out_left;
					}
				}
				break;
			}
		}
	}

	*out_x = sub_x;
	*out_y = sub_y;
}

/* --- Type-ahead search --- */

static int
search_timer_cb(void *data)
{
	struct wm_menu *menu = data;
	menu->search_len = 0;
	menu->search_buf[0] = '\0';
	return 0;
}

static bool
menu_type_ahead(struct wm_menu *menu, char ch)
{
	if (!menu || !menu->server || !menu->server->config)
		return false;

	enum wm_menu_search mode = menu->server->config->menu_search;
	if (mode == WM_MENU_SEARCH_NOWHERE)
		return false;

	/* Append character to search buffer */
	if (menu->search_len >= (int)sizeof(menu->search_buf) - 1)
		return false;

	menu->search_buf[menu->search_len++] = tolower((unsigned char)ch);
	menu->search_buf[menu->search_len] = '\0';

	/* Reset search timer */
	if (!menu->search_timer) {
		menu->search_timer = wl_event_loop_add_timer(
			menu->server->wl_event_loop, search_timer_cb, menu);
	}
	if (menu->search_timer) {
		wl_event_source_timer_update(menu->search_timer,
			MENU_SEARCH_TIMEOUT_MS);
	}

	/* Search for matching item */
	int idx = 0;
	struct wm_menu_item *item;
	wl_list_for_each(item, &menu->items, link) {
		if (item->label && item->type != WM_MENU_SEPARATOR &&
		    item->type != WM_MENU_NOP) {
			bool match = false;
			if (mode == WM_MENU_SEARCH_ITEMSTART) {
				match = (strncasecmp(item->label,
					menu->search_buf,
					menu->search_len) == 0);
			} else {
				match = (strcasestr(item->label,
					menu->search_buf) != NULL);
			}
			if (match) {
				menu->selected_index = idx;
				menu_update_render(menu);
				return true;
			}
		}
		idx++;
	}

	return true; /* consumed even if no match */
}

/* --- Keyboard interaction --- */

/*
 * The menus that can be open, the most likely to be on top first: the
 * lists and the menus opened by a command, then the window menu, then
 * the root menu.
 */
static int
open_menus(struct wm_server *server, struct wm_menu *out[6])
{
	struct wm_menu *all[] = {
		server->window_list_menu, server->client_menu,
		server->workspace_menu, server->custom_menu,
		server->window_menu, server->root_menu,
	};
	int n = 0;
	for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
		if (all[i] && all[i]->visible)
			out[n++] = all[i];
	}
	return n;
}

bool
wm_menu_handle_key(struct wm_server *server, uint32_t keycode,
	xkb_keysym_t sym, bool pressed)
{
	(void)keycode;

	if (!pressed || !server) {
		return false;
	}

	struct wm_menu *menus[6];
	if (open_menus(server, menus) > 0)
		return wm_menu_handle_key_for(menus[0], sym);
	return false;
}

/*
 * Internal: handle key for a specific visible menu.
 * Called by the integration layer which knows the active root menu.
 */
bool
wm_menu_handle_key_for(struct wm_menu *root_menu, xkb_keysym_t sym)
{
	if (!root_menu || !root_menu->visible) {
		return false;
	}

	struct wm_menu *menu = find_deepest_visible(root_menu);
	if (!menu) {
		return false;
	}

	/*
	 * With type-ahead search on (session.menuSearch, Fluxbox's
	 * default), letters search; h/j/k/l move only when it is off.
	 */
	bool searching = menu->server && menu->server->config &&
		menu->server->config->menu_search != WM_MENU_SEARCH_NOWHERE;
	if (searching && (sym == XKB_KEY_h || sym == XKB_KEY_j ||
	    sym == XKB_KEY_k || sym == XKB_KEY_l))
		return menu_type_ahead(menu, (char)sym);

	switch (sym) {
	case XKB_KEY_BackSpace:
		/* Edit the search; with none, back to the parent menu */
		if (menu->search_len > 0) {
			menu->search_buf[--menu->search_len] = '\0';
			return true;
		}
		if (menu->parent && menu->parent->visible)
			wm_menu_hide(menu);
		return true;

	case XKB_KEY_Up:
	case XKB_KEY_k: {
		/* Move selection up, skip separators */
		int idx = menu->selected_index;
		for (int attempt = 0; attempt < menu->item_count; attempt++) {
			idx--;
			if (idx < 0) {
				idx = menu->item_count - 1;
			}
			struct wm_menu_item *item = menu_get_item(menu, idx);
			if (item && item->type != WM_MENU_SEPARATOR) {
				menu->selected_index = idx;
				menu_update_render(menu);
				/* Broadcast focus change for accessibility */
				if (menu->server && item->label) {
					char buf[512];
					snprintf(buf, sizeof(buf),
						"{\"event\":\"focus_changed\",\"data\":{"
						"\"target\":\"menu\",\"label\":\"%s\","
						"\"index\":%d,\"has_submenu\":%s}}",
						item->label,
						menu->selected_index,
						item->submenu ? "true" : "false");
					wm_ipc_broadcast_event(&menu->server->ipc,
						WM_IPC_EVENT_FOCUS_CHANGED, buf);
				}
				return true;
			}
		}
		return true;
	}

	case XKB_KEY_Down:
	case XKB_KEY_j: {
		/* Move selection down, skip separators */
		int idx = menu->selected_index;
		for (int attempt = 0; attempt < menu->item_count; attempt++) {
			idx++;
			if (idx >= menu->item_count) {
				idx = 0;
			}
			struct wm_menu_item *item = menu_get_item(menu, idx);
			if (item && item->type != WM_MENU_SEPARATOR) {
				menu->selected_index = idx;
				menu_update_render(menu);
				/* Broadcast focus change for accessibility */
				if (menu->server && item->label) {
					char buf[512];
					snprintf(buf, sizeof(buf),
						"{\"event\":\"focus_changed\",\"data\":{"
						"\"target\":\"menu\",\"label\":\"%s\","
						"\"index\":%d,\"has_submenu\":%s}}",
						item->label,
						menu->selected_index,
						item->submenu ? "true" : "false");
					wm_ipc_broadcast_event(&menu->server->ipc,
						WM_IPC_EVENT_FOCUS_CHANGED, buf);
				}
				return true;
			}
		}
		return true;
	}

	case XKB_KEY_Right:
	case XKB_KEY_l: {
		/* Enter submenu */
		struct wm_menu_item *item = menu_get_item(menu,
			menu->selected_index);
		if (item && item->submenu) {
			int sub_x, sub_y;
			submenu_position(menu, menu->selected_index, &sub_x,
				&sub_y);
			wm_menu_show(item->submenu, sub_x, sub_y);
			/* Select first non-separator in submenu */
			int first = 0;
			struct wm_menu_item *si;
			wl_list_for_each(si, &item->submenu->items, link) {
				if (si->type != WM_MENU_SEPARATOR) {
					item->submenu->selected_index = first;
					menu_update_render(item->submenu);
					break;
				}
				first++;
			}
			return true;
		}
		return true;
	}

	case XKB_KEY_Left:
	case XKB_KEY_h: {
		/* Go back to parent menu */
		if (menu->parent && menu->parent->visible) {
			wm_menu_hide(menu);
			return true;
		}
		return true;
	}

	case XKB_KEY_Return:
	case XKB_KEY_KP_Enter: {
		/* Activate selected item */
		struct wm_menu_item *item = menu_get_item(menu,
			menu->selected_index);
		if (!item) {
			return true;
		}

		if (item->submenu) {
			/* Enter submenu (same as Right) */
			return wm_menu_handle_key_for(root_menu,
				XKB_KEY_Right);
		}

		if (item->type != WM_MENU_SEPARATOR &&
		    item->type != WM_MENU_NOP) {
			/* Hide menus BEFORE executing to avoid UAF —
			 * see button handler comment for details. */
			wm_menu_hide(root_menu);
			execute_menu_item(menu, item);
		}
		return true;
	}

	case XKB_KEY_Escape:
		/* Close the menus (Fluxbox's Menu::keyPressEvent) */
		wm_menu_hide(root_menu);
		return true;

	default: {
		/* Type-ahead search for printable characters */
		char ch = 0;
		if (sym >= XKB_KEY_a && sym <= XKB_KEY_z)
			ch = 'a' + (sym - XKB_KEY_a);
		else if (sym >= XKB_KEY_A && sym <= XKB_KEY_Z)
			ch = 'a' + (sym - XKB_KEY_A);
		else if (sym >= XKB_KEY_0 && sym <= XKB_KEY_9)
			ch = '0' + (sym - XKB_KEY_0);
		else if (sym == XKB_KEY_space)
			ch = ' ';

		if (ch && menu_type_ahead(menu, ch))
			return true;

		return false;
	}
	}
}

/* --- Mouse interaction --- */

bool
wm_menu_handle_motion(struct wm_server *server, double lx, double ly)
{
	if (!server) {
		return false;
	}

	/* A title being dragged moves its menu (Menu::motionNotifyEvent);
	 * its open submenus go */
	if (menu_press.dragging && menu_press.menu &&
	    menu_press.menu->visible && menu_press.menu->scene_tree) {
		struct wm_menu *m = menu_press.menu;
		struct wm_menu_item *item;
		wl_list_for_each(item, &m->items, link) {
			if (item->submenu && item->submenu->visible)
				wm_menu_hide(item->submenu);
		}
		m->x = (int)(lx - menu_press.dx);
		m->y = (int)(ly - menu_press.dy);
		wlr_scene_node_set_position(&m->scene_tree->node, m->x, m->y);
		return true;
	}

	struct wm_menu *menus[6];
	int n = open_menus(server, menus);
	for (int i = 0; i < n; i++) {
		if (wm_menu_handle_motion_for(menus[i], lx, ly))
			return true;
	}
	return false;
}

/* Pending submenu open state (for menu_delay) */
static struct {
	struct wm_menu_item *item;
	int sub_x, sub_y;
	struct wl_event_source *timer;
} pending_submenu;

static int
submenu_delay_cb(void *data)
{
	(void)data;
	if (pending_submenu.item && pending_submenu.item->submenu) {
		wm_menu_show(pending_submenu.item->submenu,
			pending_submenu.sub_x, pending_submenu.sub_y);
	}
	pending_submenu.item = NULL;
	return 0;
}

static void
cancel_pending_submenu(void)
{
	if (pending_submenu.timer) {
		wl_event_source_timer_update(pending_submenu.timer, 0);
	}
	pending_submenu.item = NULL;
}

/*
 * Internal: handle motion for a specific menu tree.
 */
bool
wm_menu_handle_motion_for(struct wm_menu *root_menu, double lx, double ly)
{
	if (!root_menu || !root_menu->visible) {
		return false;
	}

	struct wm_menu *hit_menu = find_menu_at(root_menu, lx, ly);
	if (!hit_menu) {
		return false;
	}

	int idx = menu_item_at(hit_menu, lx, ly);
	if (idx >= 0 && idx != hit_menu->selected_index) {
		/* Close any open submenu from a different item */
		struct wm_menu_item *old_item = menu_get_item(hit_menu,
			hit_menu->selected_index);
		if (old_item && old_item->submenu &&
		    old_item->submenu->visible) {
			wm_menu_hide(old_item->submenu);
		}

		cancel_pending_submenu();

		hit_menu->selected_index = idx;
		menu_update_render(hit_menu);

		/* Auto-open submenu on hover (with optional delay) */
		struct wm_menu_item *item = menu_get_item(hit_menu, idx);
		if (item && item->submenu) {
			int sub_x, sub_y;
			submenu_position(hit_menu, idx, &sub_x, &sub_y);

			int delay = 0;
			if (hit_menu->server && hit_menu->server->config)
				delay = hit_menu->server->config->menu_delay;

			if (delay > 0) {
				pending_submenu.item = item;
				pending_submenu.sub_x = sub_x;
				pending_submenu.sub_y = sub_y;
				if (!pending_submenu.timer &&
				    hit_menu->server) {
					pending_submenu.timer =
						wl_event_loop_add_timer(
						hit_menu->server->wl_event_loop,
						submenu_delay_cb, NULL);
				}
				if (pending_submenu.timer) {
					wl_event_source_timer_update(
						pending_submenu.timer,
						delay);
				}
			} else {
				wm_menu_show(item->submenu, sub_x, sub_y);
			}
		}
	}

	return true;
}

bool
wm_menu_handle_button(struct wm_server *server, double lx, double ly,
	uint32_t button, bool pressed)
{
	if (!server) {
		return false;
	}

	struct wm_menu *menus[6];
	int n = open_menus(server, menus);
	for (int i = 0; i < n; i++) {
		if (wm_menu_handle_button_for(menus[i], lx, ly, button,
		    pressed))
			return true;
	}
	return false;
}

/*
 * Internal: handle button click for a specific menu tree.
 */
/* Over the menu's title (its border line under it too) */
static bool
menu_title_at(struct wm_menu *menu, double ly)
{
	return menu && menu->title && *menu->title &&
		ly >= menu->y && ly < menu->y + menu->items_y;
}

bool
wm_menu_handle_button_for(struct wm_menu *root_menu, double lx, double ly,
	uint32_t button, bool pressed)
{
	if (!root_menu || !root_menu->visible) {
		return false;
	}

	struct wm_menu *hit_menu = find_menu_at(root_menu, lx, ly);

	if (!pressed) {
		/* Menu::buttonReleaseEvent */
		if (menu_press.dragging || menu_press.closing) {
			struct wm_menu *m = menu_press.menu;
			bool close = menu_press.closing && button == BTN_RIGHT &&
				m == hit_menu && menu_title_at(m, ly);
			memset(&menu_press, 0, sizeof(menu_press));
			if (close)
				wm_menu_hide(m);
			return true;
		}
		if (!hit_menu)
			return false;
		int idx = menu_item_at(hit_menu, lx, ly);
		struct wm_menu_item *item = idx >= 0 ?
			menu_get_item(hit_menu, idx) : NULL;
		if (!item)
			return true;
		/* It runs when let go over it, highlighted (pressed or
		 * pointed at): items with submenus open on press */
		if (idx != hit_menu->selected_index || item->submenu ||
		    item->type == WM_MENU_SEPARATOR ||
		    item->type == WM_MENU_NOP) {
			hit_menu->selected_index = idx;
			menu_update_render(hit_menu);
			return true;
		}
		if (item_closes_menu(hit_menu, item)) {
			/* Hide menus BEFORE executing the action to avoid
			 * UAF: it may reconfigure, which destroys and
			 * recreates all menus */
			wm_menu_hide(root_menu);
			execute_menu_item_button(hit_menu, item, button);
		} else {
			/* Toggles and such stay, showing what they did */
			if (execute_menu_item_button(hit_menu, item, button) &&
			    hit_menu->visible)
				menu_update_render(hit_menu);
		}
		return true;
	}

	if (!hit_menu) {
		/* Click outside all menus - close */
		wm_menu_hide(root_menu);
		return false;
	}

	/* The title: dragged with the left button, closed with the right
	 * (Menu::buttonPressEvent) */
	if (menu_title_at(hit_menu, ly)) {
		memset(&menu_press, 0, sizeof(menu_press));
		menu_press.menu = hit_menu;
		menu_press.closing = button == BTN_RIGHT;
		menu_press.dragging = button == BTN_LEFT;
		menu_press.dx = lx - hit_menu->x;
		menu_press.dy = ly - hit_menu->y;
		return true;
	}

	int idx = menu_item_at(hit_menu, lx, ly);
	if (idx < 0) {
		return true; /* clicked on the border */
	}

	struct wm_menu_item *item = menu_get_item(hit_menu, idx);
	if (!item) {
		return true;
	}

	/* Highlighted; a submenu opens */
	hit_menu->selected_index = idx;
	menu_update_render(hit_menu);
	if (item->submenu && !item->submenu->visible) {
		int sub_x, sub_y;
		submenu_position(hit_menu, idx, &sub_x, &sub_y);
		wm_menu_show(item->submenu, sub_x, sub_y);
	}
	return true;
}

/* --- Lifecycle --- */

void
wm_menu_destroy(struct wm_menu *menu)
{
	if (!menu) {
		return;
	}

	wm_menu_hide(menu);
	if (running_menu == menu)
		running_menu = NULL;

	struct wm_menu_item *item, *tmp;
	wl_list_for_each_safe(item, tmp, &menu->items, link) {
		wl_list_remove(&item->link);
		menu_item_destroy(item);
	}

	if (menu->search_timer) {
		wl_event_source_remove(menu->search_timer);
	}

	for (int i = 0; i < menu->source_count; i++)
		free(menu->sources[i]);
	free(menu->sources);
	free(menu->title);
	free(menu);
}

/* --- Action dispatch --- */

void
wm_menu_show_root(struct wm_server *server, int x, int y)
{
	if (!server || !server->root_menu) {
		return;
	}

	/* Toggle: if root menu is already visible, hide it */
	if (server->root_menu->visible) {
		wm_menu_hide_all(server);
		return;
	}

	/* Hide any other menus first, then show root */
	wm_menu_hide_all(server);

	/*
	 * Like Fluxbox, read it again if its file, an included one or a
	 * listed directory changed; not while one of its items runs (the
	 * item would be freed under it).
	 */
	if (!server->menu_executing && server->config &&
	    server->config->menu_file &&
	    wm_menu_sources_changed(server->root_menu)) {
		struct wm_menu *fresh = wm_menu_load(server,
			server->config->menu_file);
		if (fresh) {
			wm_menu_destroy(server->root_menu);
			server->root_menu = fresh;
		}
	}

	wm_menu_show(server->root_menu, x, y);
}

void
wm_menu_show_window(struct wm_server *server, int x, int y)
{
	if (!server) {
		return;
	}

	/* Hide any existing menus first */
	wm_menu_hide_all(server);

	/* If a custom window menu file is configured, reload from it */
	if (server->config && server->config->window_menu_file) {
		if (server->window_menu) {
			wm_menu_destroy(server->window_menu);
		}
		server->window_menu = wm_menu_load(server,
			server->config->window_menu_file);
	}

	if (!server->window_menu) {
		return;
	}

	/* Checked states of the window it is for */
	struct wm_view *view = server->menu_view &&
		view_alive(server, server->menu_view) ?
		server->menu_view : server->focused_view;
	server->menu_view = view;
	if (view) {
		struct wm_menu_item *item;
		wl_list_for_each(item, &server->window_menu->items, link) {
			switch (item->type) {
			case WM_MENU_SHADE:
				item->toggle = true;
				item->checked = view->decoration &&
					view->decoration->shaded;
				break;
			case WM_MENU_STICK:
				item->toggle = true;
				item->checked = view->sticky;
				break;
			case WM_MENU_MAXIMIZE:
				item->toggle = true;
				item->checked = view->maximized;
				break;
			case WM_MENU_ICONIFY:
				item->checked = view->scene_tree &&
					!view->scene_tree->node.enabled;
				break;
			default:
				break;
			}
		}
	}

	wm_menu_show(server->window_menu, x, y);
}

void
wm_menu_show_window_list(struct wm_server *server, int x, int y)
{
	if (!server) {
		return;
	}

	/* Hide any existing menus first */
	wm_menu_hide_all(server);

	/* Build a fresh window list menu (it's dynamic) */
	server->window_list_menu = wm_menu_create_window_list(server);
	if (!server->window_list_menu) {
		return;
	}

	wm_menu_show(server->window_list_menu, x, y);
}

void
wm_menu_show_workspace_menu(struct wm_server *server, int x, int y)
{
	if (!server) {
		return;
	}

	wm_menu_hide_all(server);

	/* Build a dynamic workspace menu for switching (not "Send To") */
	struct wm_menu *menu = menu_create(server, _("Workspaces"));
	if (!menu) {
		return;
	}

	struct wm_workspace *ws;
	wl_list_for_each(ws, &server->workspaces, link) {
		char label[128];
		bool is_current = (ws == wm_workspace_get_active(server));
		snprintf(label, sizeof(label), "%s%d: %s",
			is_current ? "* " : "  ",
			ws->index + 1,
			ws->name ? ws->name : _("Workspace"));
		struct wm_menu_item *item = menu_item_create(
			WM_MENU_COMMAND, label);
		if (item) {
			char cmd[64];
			snprintf(cmd, sizeof(cmd), "Workspace %d",
				ws->index + 1);
			item->command = strdup(cmd);
			wl_list_insert(menu->items.prev, &item->link);
		}
	}

	server->workspace_menu = menu;
	wm_menu_show(server->workspace_menu, x, y);
}

void
wm_menu_show_client_menu(struct wm_server *server, const char *pattern,
	int x, int y)
{
	if (!server) {
		return;
	}

	wm_menu_hide_all(server);

	struct wm_menu *menu = menu_create(server, _("Clients"));
	if (!menu) {
		return;
	}

	struct wm_view *view;
	wl_list_for_each(view, &server->views, link) {
		/* Apply optional pattern filter on app_id */
		if (pattern && *pattern) {
			const char *app_id = view->app_id ? view->app_id : "";
			if (strcasestr(app_id, pattern) == NULL) {
				continue;
			}
		}

		const char *title = view->title;
		if (!title || !*title) {
			title = view->app_id ? view->app_id : "(untitled)";
		}

		bool is_iconified = !view->scene_tree->node.enabled;
		bool is_focused = (view == server->focused_view);
		bool is_shaded = view->decoration &&
			view->decoration->content_height == 0;

		/* Build state indicator suffix */
		char suffix[16] = "";
		size_t spos = 0;
		if (view->sticky)
			spos += snprintf(suffix + spos,
				sizeof(suffix) - spos, " [s]");
		if (view->maximized)
			spos += snprintf(suffix + spos,
				sizeof(suffix) - spos, " [M]");
		if (is_shaded)
			snprintf(suffix + spos,
				sizeof(suffix) - spos, " [S]");

		char entry_label[256];
		if (is_iconified) {
			snprintf(entry_label, sizeof(entry_label),
				"[%s]%s", title, suffix);
		} else if (is_focused) {
			snprintf(entry_label, sizeof(entry_label),
				"* %s%s", title, suffix);
		} else {
			snprintf(entry_label, sizeof(entry_label),
				"  %s%s", title, suffix);
		}

		struct wm_menu_item *item = menu_item_create(
			WM_MENU_WINDOW_ENTRY, entry_label);
		if (item) {
			item->data = view;
			set_window_icon(item, view);
			int ws_idx = view->workspace ?
				view->workspace->index : 0;
			char cmd[32];
			snprintf(cmd, sizeof(cmd), "%d", ws_idx);
			item->command = strdup(cmd);
			wl_list_insert(menu->items.prev, &item->link);
		}
	}

	server->client_menu = menu;
	wm_menu_show(server->client_menu, x, y);
}

void
wm_menu_show_custom(struct wm_server *server, const char *path,
	int x, int y)
{
	if (!server || !path || !*path) {
		return;
	}

	wm_menu_hide_all(server);

	server->custom_menu = wm_menu_load(server, path);
	if (!server->custom_menu) {
		return;
	}

	wm_menu_show(server->custom_menu, x, y);
}
