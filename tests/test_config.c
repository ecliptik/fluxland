/*
 * test_config.c - Unit tests for configuration parser
 */

#define _POSIX_C_SOURCE 200809L

#include "config.h"
#include <assert.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define TEST_DIR "/tmp/fluxland-test/wm-test-config"
#define TEST_INIT TEST_DIR "/init"

static void
setup(void)
{
	mkdir("/tmp/fluxland-test", 0755);
	mkdir(TEST_DIR, 0755);
}

static void
cleanup(void)
{
	unlink(TEST_INIT);
	rmdir(TEST_DIR);
}

static void
write_file(const char *path, const char *contents)
{
	FILE *f = fopen(path, "w");
	assert(f);
	fputs(contents, f);
	fclose(f);
}

/* Test: config_create returns valid defaults, config_destroy frees cleanly */
static void
test_create_destroy(void)
{
	struct wm_config *c = config_create();
	assert(c != NULL);

	/* Check defaults */
	assert(c->workspace_count == 4);
	assert(c->focus_policy == WM_FOCUS_CLICK);
	assert(c->click_raises == true);
	assert(c->focus_new_windows == true);
	assert(c->opaque_move == true);
	assert(c->opaque_resize == false);
	assert(c->grip_margin == 0);
	assert(c->edge_snap_threshold == 10);
	assert(c->placement_policy == WM_PLACEMENT_ROW_SMART);
	assert(c->toolbar_visible == true);
	assert(c->toolbar_placement == WM_TOOLBAR_BOTTOM_CENTER);
	assert(c->toolbar_auto_hide == false);
	assert(c->toolbar_auto_hide_delay_ms == 500);
	assert(c->toolbar_width_percent == 72);
	assert(c->workspace_warping == true);
	assert(c->raise_on_focus == true);	/* Fluxbox's autoRaise */
	assert(c->auto_raise_delay_ms == 250);

	/* Default workspace names */
	assert(c->workspace_name_count == 4);
	assert(c->workspace_names != NULL);
	assert(strcmp(c->workspace_names[0], "Workspace 1") == 0);
	assert(strcmp(c->workspace_names[3], "Workspace 4") == 0);

	/* New config defaults */
	assert(c->toolbar_height == 0);
	assert(c->toolbar_layer == 4);
	assert(c->toolbar_alpha == 255);
	assert(c->toolbar_on_head == 0);
	assert(c->titlebar_left != NULL);
	assert(strcmp(c->titlebar_left, "Stick") == 0);
	assert(c->titlebar_right != NULL);
	assert(strcmp(c->titlebar_right, "Minimize Maximize Close") == 0);
	assert(c->clock_format != NULL);
	assert(strcmp(c->clock_format, "%H:%M") == 0);
	assert(c->iconbar_mode == 0);
	assert(c->full_maximization == false);
	assert(c->window_focus_alpha == 255);
	assert(c->window_unfocus_alpha == 255);
	assert(c->slit_auto_hide == false);
	assert(c->slit_placement == 4);
	assert(c->slit_direction == 0);
	assert(c->slit_layer == 4);
	assert(c->slit_on_head == 0);

	config_destroy(c);
	printf("  PASS: test_create_destroy\n");
}

/* Test: config_destroy(NULL) is safe */
static void
test_destroy_null(void)
{
	config_destroy(NULL);
	printf("  PASS: test_destroy_null\n");
}

/* Test: config_load with non-existent file uses defaults */
static void
test_load_nonexistent(void)
{
	struct wm_config *c = config_create();
	assert(c != NULL);

	/* Point config_dir to a temp dir that has no init file */
	free(c->config_dir);
	c->config_dir = strdup(TEST_DIR);

	int ret = config_load(c, NULL);
	/* Should succeed (no file = use defaults) */
	assert(ret == 0);

	/* Defaults should still be in place */
	assert(c->workspace_count == 4);
	assert(c->focus_policy == WM_FOCUS_CLICK);

	config_destroy(c);
	printf("  PASS: test_load_nonexistent\n");
}

/* Test: config_load with explicit path parses settings */
static void
test_load_basic(void)
{
	write_file(TEST_INIT,
		"session.screen0.workspaces: 6\n"
		"session.screen0.focusModel: MouseFocus\n"
		"session.screen0.clickRaises: false\n"
		"session.screen0.opaqueMove: false\n"
		"session.screen0.opaqueResize: true\n"
		"session.screen0.gripMargin: 8\n"
		"session.screen0.edgeSnapThreshold: 20\n"
		"session.screen0.toolbar.visible: false\n"
		"session.autoRaiseDelay: 100\n"
	);

	struct wm_config *c = config_create();
	assert(c != NULL);

	int ret = config_load(c, TEST_INIT);
	assert(ret == 0);

	assert(c->workspace_count == 6);
	assert(c->focus_policy == WM_FOCUS_SLOPPY);
	assert(c->click_raises == false);
	assert(c->opaque_move == false);
	assert(c->opaque_resize == true);
	assert(c->grip_margin == 8);
	assert(c->edge_snap_threshold == 20);
	assert(c->toolbar_visible == false);
	assert(c->auto_raise_delay_ms == 100);

	config_destroy(c);
	printf("  PASS: test_load_basic\n");
}

/* Test: focus model parsing - all variants */
static void
test_focus_models(void)
{
	/* ClickFocus (default) */
	write_file(TEST_INIT,
		"session.screen0.focusModel: ClickToFocus\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->focus_policy == WM_FOCUS_CLICK);
	config_destroy(c);

	/* MouseFocus (sloppy) */
	write_file(TEST_INIT,
		"session.screen0.focusModel: MouseFocus\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->focus_policy == WM_FOCUS_SLOPPY);
	config_destroy(c);

	/* StrictMouseFocus */
	write_file(TEST_INIT,
		"session.screen0.focusModel: StrictMouseFocus\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->focus_policy == WM_FOCUS_STRICT_MOUSE);
	config_destroy(c);

	printf("  PASS: test_focus_models\n");
}

/* Test: session.dpi (0 = the style's, else 96) */
static void
test_dpi(void)
{
	write_file(TEST_INIT, "session.screen0.workspaces: 4\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->dpi == 0);

	write_file(TEST_INIT, "session.dpi: 120\n");
	config_load(c, TEST_INIT);
	assert(c->dpi == 120);

	write_file(TEST_INIT, "session.dpi: 99999\n");
	config_load(c, TEST_INIT);
	assert(c->dpi == 0);
	write_file(TEST_INIT, "session.dpi: -1\n");
	config_load(c, TEST_INIT);
	assert(c->dpi == 0);
	config_destroy(c);
	printf("  PASS: test_dpi\n");
}

/* Test: session.xwayland.keyboardGrab (default on) */
static void
test_xwayland_keyboard_grab(void)
{
	write_file(TEST_INIT, "session.screen0.workspaces: 4\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->xwayland_keyboard_grab == true);

	write_file(TEST_INIT, "session.xwayland.keyboardGrab: false\n");
	config_load(c, TEST_INIT);
	assert(c->xwayland_keyboard_grab == false);

	write_file(TEST_INIT, "session.xwayland.keyboardGrab: true\n");
	config_load(c, TEST_INIT);
	assert(c->xwayland_keyboard_grab == true);
	config_destroy(c);
	printf("  PASS: test_xwayland_keyboard_grab\n");
}

/* Test: xwayland.inputEmulation, who may inject input through XTest */
static void
test_input_emulation(void)
{
	/* Ask, with no lists, is what there is when it is not set */
	write_file(TEST_INIT, "session.screen0.workspaces: 4\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->eis_policy == WM_EIS_ASK);
	assert(c->eis_allow == NULL && c->eis_deny == NULL);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.xwayland.inputEmulation: allow\n"
		"session.xwayland.inputEmulation.allow: steam xdotool\n"
		"session.xwayland.inputEmulation.deny: x11vnc\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->eis_policy == WM_EIS_ALLOW);
	assert(strcmp(c->eis_allow, "steam xdotool") == 0);
	assert(strcmp(c->eis_deny, "x11vnc") == 0);
	/* Loaded again: the lists are the new ones, not added to */
	write_file(TEST_INIT,
		"session.xwayland.inputEmulation: Deny\n"
		"session.xwayland.inputEmulation.allow: steam\n");
	config_load(c, TEST_INIT);
	assert(c->eis_policy == WM_EIS_DENY);
	assert(strcmp(c->eis_allow, "steam") == 0);
	assert(c->eis_deny == NULL);
	config_destroy(c);

	printf("  PASS: test_input_emulation\n");
}

/* Test: placement policy parsing */
static void
test_placement_policies(void)
{
	write_file(TEST_INIT,
		"session.screen0.windowPlacement: ColSmartPlacement\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->placement_policy == WM_PLACEMENT_COL_SMART);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.windowPlacement: CascadePlacement\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->placement_policy == WM_PLACEMENT_CASCADE);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.windowPlacement: UnderMousePlacement\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->placement_policy == WM_PLACEMENT_UNDER_MOUSE);
	config_destroy(c);

	printf("  PASS: test_placement_policies\n");
}

/* Test: workspace names parsing */
static void
test_workspace_names(void)
{
	write_file(TEST_INIT,
		"session.screen0.workspaces: 3\n"
		"session.screen0.workspaceNames: Main,Code,Web\n");

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->workspace_count == 3);
	assert(c->workspace_name_count == 3);
	assert(strcmp(c->workspace_names[0], "Main") == 0);
	assert(strcmp(c->workspace_names[1], "Code") == 0);
	assert(strcmp(c->workspace_names[2], "Web") == 0);

	config_destroy(c);
	printf("  PASS: test_workspace_names\n");
}

/* Test: workspace count clamping */
static void
test_workspace_count_clamp(void)
{
	/* Too low */
	write_file(TEST_INIT,
		"session.screen0.workspaces: 0\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->workspace_count == 1);
	config_destroy(c);

	/* Too high */
	write_file(TEST_INIT,
		"session.screen0.workspaces: 100\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->workspace_count == 32);
	config_destroy(c);

	printf("  PASS: test_workspace_count_clamp\n");
}

/* Test: XKB keyboard layout settings */
static void
test_xkb_settings(void)
{
	write_file(TEST_INIT,
		"session.xkb.rules: evdev\n"
		"session.xkb.model: pc105\n"
		"session.xkb.layout: us,de\n"
		"session.xkb.variant: ,nodeadkeys\n"
		"session.xkb.options: grp:alt_shift_toggle\n");

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->xkb_rules != NULL);
	assert(strcmp(c->xkb_rules, "evdev") == 0);
	assert(strcmp(c->xkb_model, "pc105") == 0);
	assert(strcmp(c->xkb_layout, "us,de") == 0);
	assert(strcmp(c->xkb_variant, ",nodeadkeys") == 0);
	assert(strcmp(c->xkb_options, "grp:alt_shift_toggle") == 0);

	config_destroy(c);
	printf("  PASS: test_xkb_settings\n");
}

/* Test: new config options (Phase 1) */
static void
test_new_config_options(void)
{
	write_file(TEST_INIT,
		"session.screen0.toolbar.height: 30\n"
		"session.screen0.toolbar.layer: 2\n"
		"session.screen0.toolbar.alpha: 200\n"
		"session.screen0.toolbar.onhead: 1\n"
		"session.titlebar.left: Close\n"
		"session.titlebar.right: Minimize Maximize\n"
		"session.screen0.strftimeFormat: %Y-%m-%d %H:%M:%S\n"
		"session.screen0.iconbar.mode: AllWindows\n"
		"session.screen0.fullMaximization: true\n"
		"session.screen0.window.focus.alpha: 240\n"
		"session.screen0.window.unfocus.alpha: 180\n"
		"session.screen0.slit.autoHide: true\n"
		"session.screen0.slit.placement: BottomRight\n"
		"session.screen0.slit.direction: Horizontal\n"
		"session.screen0.slit.layer: 6\n"
		"session.screen0.slit.onhead: 2\n"
	);

	struct wm_config *c = config_create();
	assert(c != NULL);
	int ret = config_load(c, TEST_INIT);
	assert(ret == 0);

	assert(c->toolbar_height == 30);
	assert(c->toolbar_layer == 6);  /* Fluxbox's 2: AboveDock */
	assert(c->toolbar_alpha == 200);
	assert(c->toolbar_on_head == 1);
	assert(strcmp(c->titlebar_left, "Close") == 0);
	assert(strcmp(c->titlebar_right, "Minimize Maximize") == 0);
	assert(strcmp(c->clock_format, "%Y-%m-%d %H:%M:%S") == 0);
	assert(c->iconbar_mode == 1); /* AllWindows */
	assert(c->full_maximization == true);
	assert(c->window_focus_alpha == 240);
	assert(c->window_unfocus_alpha == 180);
	assert(c->slit_auto_hide == true);
	assert(c->slit_placement == 8); /* BottomRight */
	assert(c->slit_direction == 1); /* Horizontal */
	assert(c->slit_layer == 4);  /* Fluxbox's 6: Top */
	assert(c->slit_on_head == 2);

	config_destroy(c);
	printf("  PASS: test_new_config_options\n");
}

/* Test: alpha clamping */
static void
test_alpha_clamping(void)
{
	write_file(TEST_INIT,
		"session.screen0.toolbar.alpha: 300\n"
		"session.screen0.window.focus.alpha: -10\n"
		"session.screen0.window.unfocus.alpha: 999\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->toolbar_alpha == 255);
	assert(c->window_focus_alpha == 0);
	assert(c->window_unfocus_alpha == 255);

	config_destroy(c);
	printf("  PASS: test_alpha_clamping\n");
}

/* Test: iconbar mode parsing - all variants */
static void
test_iconbar_modes(void)
{
	/* Workspace (default) */
	write_file(TEST_INIT,
		"session.screen0.iconbar.mode: Workspace\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->iconbar_mode == 0);
	config_destroy(c);

	/* Icons */
	write_file(TEST_INIT,
		"session.screen0.iconbar.mode: Icons\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->iconbar_mode == 2);
	config_destroy(c);

	/* NoIcons */
	write_file(TEST_INIT,
		"session.screen0.iconbar.mode: NoIcons\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->iconbar_mode == 3);
	config_destroy(c);

	/* WorkspaceIcons */
	write_file(TEST_INIT,
		"session.screen0.iconbar.mode: WorkspaceIcons\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->iconbar_mode == 4);
	config_destroy(c);

	printf("  PASS: test_iconbar_modes\n");
}

/* Test: a line taken out of the init is back to its default on reload */
static void
test_reload_removed_lines(void)
{
	write_file(TEST_INIT,
		"session.screen0.toolbar.tools: clock\n"
		"session.screen0.strftimeFormat: XX\n"
		"session.screen0.wallpaperColor: #ff0000\n"
		"session.screen0.iconbar.alignment: Left\n"
		"session.xkb.layout: br\n"
		"session.keyFile: /somewhere/keys\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(strcmp(c->toolbar_tools, "clock") == 0);
	assert(strcmp(c->keys_file, "/somewhere/keys") == 0);

	write_file(TEST_INIT, "session.screen0.workspaces: 2\n");
	config_load(c, TEST_INIT);
	struct wm_config *d = config_create();
	assert(strcmp(c->toolbar_tools, d->toolbar_tools) == 0);
	assert(strcmp(c->clock_format, d->clock_format) == 0);
	assert(strcmp(c->keys_file, "/somewhere/keys") != 0);
	assert(!c->wallpaper_color && !c->xkb_layout);
	assert(c->iconbar_alignment == d->iconbar_alignment);

	config_destroy(d);
	config_destroy(c);
	printf("  PASS: test_reload_removed_lines\n");
}

/* Test: config_reload re-reads file */
static void
test_reload(void)
{
	write_file(TEST_INIT,
		"session.screen0.workspaces: 2\n");

	struct wm_config *c = config_create();
	free(c->config_dir);
	c->config_dir = strdup(TEST_DIR);

	config_load(c, NULL);
	assert(c->workspace_count == 2);

	/* Change file and reload */
	write_file(TEST_INIT,
		"session.screen0.workspaces: 8\n");

	config_reload(c);
	assert(c->workspace_count == 8);

	config_destroy(c);
	printf("  PASS: test_reload\n");
}

/* Test: Phase 5B new config options */
static void
test_phase5b_config_options(void)
{
	write_file(TEST_INIT,
		"session.doubleClickInterval: 500\n"
		"session.screen0.rootCommand: xsetroot -solid grey\n"
		"session.screen0.menu.alpha: 200\n"
		"session.screen0.toolbar.maxOver: true\n"
		"session.screen0.edgeResizeSnapThreshold: 15\n"
		"session.screen0.defaultDeco: BORDER\n"
		"session.screen0.struts: 0 0 32 0\n"
		"session.styleOverlay: /tmp/claude-test-fluxland/overlay\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->double_click_interval == 500);
	assert(c->root_command &&
		strcmp(c->root_command, "xsetroot -solid grey") == 0);
	assert(c->menu_alpha == 200);
	assert(c->toolbar_max_over == true);
	assert(c->edge_resize_snap_threshold == 15);
	assert(c->default_deco &&
		strcmp(c->default_deco, "BORDER") == 0);
	assert(c->struts[0] == 0);
	assert(c->struts[1] == 0);
	assert(c->struts[2] == 32);
	assert(c->struts[3] == 0);
	assert(c->style_overlay != NULL);

	config_destroy(c);
	printf("  PASS: test_phase5b_config_options\n");
}

/* Test: the keys and values a Fluxbox init has */
static void
test_fluxbox_init_keys(void)
{
	write_file(TEST_INIT,
		"session.screen0.titlebar.left:	Stick \n"
		"session.screen0.titlebar.right:	Minimize Maximize Close \n"
		"session.screen0.showwindowposition:	true\n"
		"session.tabPadding:	3\n"
		"session.screen0.iconbar.mode:	{static groups} (workspace) (minimized=no)\n"
		"session.screen0.iconbar.alignment:	Left\n"
		"session.screen0.iconbar.iconWidth:	96\n"
		"session.screen0.toolbar.layer:	Top\n"
		"session.screen0.slit.layer:	12\n"
		"session.screen0.struts:	1,2,3,4\n"
		"session.screen0.struts.2:	0,0,30,0\n"
		"session.screen0.focusSameHead:	true\n"
		"session.screen0.noFocusWhileTypingDelay:	750\n"
		"session.keyRepeatRate:	20\n"
		"session.ignoreBorder:	true\n"
		"session.tabsAttachArea:	Titlebar\n"
		"session.screen0.toolbar.autoRaise:	true\n"
		"session.screen0.slit.autoRaise:	true\n"
		"session.screen0.workspacewarpingvertical:	false\n"
		"session.screen0.workspacewarpinghorizontaloffset:	2\n"
	);
	struct wm_config *c = config_create();
	/* Fluxbox's defaults */
	assert(!c->focus_same_head && c->no_focus_while_typing_ms == 0);
	assert(c->key_repeat_rate == 10);
	assert(!c->ignore_border && !c->tabs_attach_titlebar);
	assert(c->workspace_warping_vertical &&
		c->workspace_warping_vertical_offset == 1);
	config_load(c, TEST_INIT);

	assert(c->focus_same_head && c->no_focus_while_typing_ms == 750);
	assert(c->key_repeat_rate == 20);
	assert(c->ignore_border && c->tabs_attach_titlebar);
	assert(c->toolbar_auto_raise && c->slit_auto_raise);
	assert(!c->workspace_warping_vertical &&
		c->workspace_warping_horizontal);
	assert(c->workspace_warping_horizontal_offset == 2);

	assert(strncmp(c->titlebar_left, "Stick", 5) == 0);
	assert(strncmp(c->titlebar_right, "Minimize Maximize Close", 23) == 0);
	assert(c->show_window_position == true);
	assert(c->tab_padding == 3);
	assert(strcmp(c->iconbar_mode_spec,
		"{static groups} (workspace) (minimized=no)") == 0);
	assert(c->iconbar_alignment == 0 && c->iconbar_icon_width == 96);
	assert(c->toolbar_layer == 4);	/* Top: with the windows above */
	assert(c->slit_layer == 2);	/* Desktop: below the windows */
	assert(c->struts[0] == 1 && c->struts[3] == 4);
	assert(c->head_struts[0][2] == 3);
	assert(c->head_struts[1][0] == 0 && c->head_struts[1][2] == 30);
	config_destroy(c);

	/* Fluxbox 1.0 iconbar names become window lists */
	write_file(TEST_INIT,
		"session.screen0.iconbar.mode: WorkspaceIcons\n"
		"session.screen0.iconbar.alignment: Relative\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(strcmp(c->iconbar_mode_spec,
		"{static groups} (minimized=yes) (workspace)") == 0);
	assert(c->iconbar_alignment == 1);
	config_destroy(c);
	printf("  PASS: test_fluxbox_init_keys\n");
}

/* Test: a resource set in the init (SetResourceValue, menus) */
static void
test_set_resource(void)
{
	write_file(TEST_INIT,
		"# mine\n"
		"session.screen0.showwindowposition:\tfalse\n"
		"session.screen0.workspaces: 4\n"
		"! not this: session.screen0.workspaces: 9\n"
		"session.screen0.toolbar.visible: true");	/* no newline */
	struct wm_config *c = config_create();
	free(c->config_dir);
	c->config_dir = strdup(TEST_DIR);

	/* Any case, the file's spelling kept; a new key at the end */
	assert(config_set_resource(c, "session.screen0.showWindowPosition",
		"true") == 0);
	assert(config_set_resource(c, "session.screen0.workspaces", "6") == 0);
	assert(config_set_resource(c, "session.screen0.focusModel",
		"MouseFocus") == 0);
	FILE *f = fopen(TEST_INIT, "r");
	char buf[1024];
	size_t n = fread(buf, 1, sizeof(buf) - 1, f);
	buf[n] = '\0';
	fclose(f);
	assert(strcmp(buf,
		"# mine\n"
		"session.screen0.showwindowposition:\ttrue\n"
		"session.screen0.workspaces:\t6\n"
		"! not this: session.screen0.workspaces: 9\n"
		"session.screen0.toolbar.visible: true\n"
		"session.screen0.focusModel:\tMouseFocus\n") == 0);

	/* And it reads back */
	config_load(c, TEST_INIT);
	assert(c->workspace_count == 6 && c->show_window_position);
	assert(c->focus_policy == WM_FOCUS_SLOPPY);
	config_destroy(c);
	printf("  PASS: test_set_resource\n");
}

/* Test: double-click interval clamping */
static void
test_double_click_interval_clamp(void)
{
	/* Too small */
	write_file(TEST_INIT,
		"session.doubleClickInterval: 10\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->double_click_interval == 50);
	config_destroy(c);

	/* Too large */
	write_file(TEST_INIT,
		"session.doubleClickInterval: 5000\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->double_click_interval == 2000);
	config_destroy(c);

	printf("  PASS: test_double_click_interval_clamp\n");
}

/* Test: menu alpha clamping */
static void
test_menu_alpha_clamp(void)
{
	write_file(TEST_INIT,
		"session.screen0.menu.alpha: -5\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->menu_alpha == 0);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.menu.alpha: 300\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->menu_alpha == 255);
	config_destroy(c);

	printf("  PASS: test_menu_alpha_clamp\n");
}

/* Test: Phase 5C menu search, delay, and window menu file config */
static void
test_phase5c_config_options(void)
{
	/* Test menuSearch = itemstart */
	write_file(TEST_INIT,
		"session.menuSearch: itemstart\n"
		"session.screen0.menuDelay: 300\n"
		"session.screen0.windowMenu: /tmp/claude-test-fluxland/windowmenu\n"
	);
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->menu_search == WM_MENU_SEARCH_ITEMSTART);
	assert(c->menu_delay == 300);
	assert(c->window_menu_file &&
		strcmp(c->window_menu_file,
			"/tmp/claude-test-fluxland/windowmenu") == 0);
	config_destroy(c);

	/* Test menuSearch = somewhere */
	write_file(TEST_INIT,
		"session.menuSearch: somewhere\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->menu_search == WM_MENU_SEARCH_SOMEWHERE);
	config_destroy(c);

	/* Test menuSearch = nowhere (default) */
	write_file(TEST_INIT,
		"session.menuSearch: nowhere\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->menu_search == WM_MENU_SEARCH_NOWHERE);
	config_destroy(c);

	/* Test defaults (no config set): Fluxbox searches from item starts */
	write_file(TEST_INIT, "\n");
	c = config_create();
	/* Not the user's own config directory: a windowmenu file there is
	 * found, and would not be the default */
	free(c->config_dir);
	c->config_dir = strdup(TEST_DIR);
	config_load(c, TEST_INIT);
	assert(c->menu_search == WM_MENU_SEARCH_ITEMSTART);
	assert(c->menu_delay == 200);
	assert(c->window_menu_file == NULL);
	config_destroy(c);

	/* Test menu_delay clamping */
	write_file(TEST_INIT,
		"session.screen0.menuDelay: -10\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->menu_delay == 0);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.menuDelay: 9999\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->menu_delay == 5000);
	config_destroy(c);

	printf("  PASS: test_phase5c_config_options\n");
}

/* Test: malformed lines (missing colon) are silently skipped */
static void
test_malformed_lines(void)
{
	write_file(TEST_INIT,
		"session.screen0.workspaces: 6\n"
		"this line has no colon\n"
		"also no separator here\n"
		"session.screen0.toolbar.visible: false\n"
	);

	struct wm_config *c = config_create();
	int ret = config_load(c, TEST_INIT);
	assert(ret == 0);

	/* Valid lines should still be parsed */
	assert(c->workspace_count == 6);
	assert(c->toolbar_visible == false);

	config_destroy(c);
	printf("  PASS: test_malformed_lines\n");
}

/* Test: empty values use defaults */
static void
test_empty_values(void)
{
	write_file(TEST_INIT,
		"session.screen0.workspaces:\n"
		"session.screen0.focusModel:\n"
	);

	struct wm_config *c = config_create();
	int ret = config_load(c, TEST_INIT);
	assert(ret == 0);

	/* rcparser stores empty string; rc_get_int returns default for "" */
	assert(c->workspace_count == 4);
	/* parse_focus_model returns default for unknown string */
	assert(c->focus_policy == WM_FOCUS_CLICK);

	config_destroy(c);
	printf("  PASS: test_empty_values\n");
}

/* Test: duplicate keys - last value wins */
static void
test_duplicate_keys(void)
{
	write_file(TEST_INIT,
		"session.screen0.workspaces: 2\n"
		"session.screen0.workspaces: 8\n"
	);

	struct wm_config *c = config_create();
	int ret = config_load(c, TEST_INIT);
	assert(ret == 0);

	/* rc_set overwrites existing key, so last value wins */
	assert(c->workspace_count == 8);

	config_destroy(c);
	printf("  PASS: test_duplicate_keys\n");
}

/* Test: very long lines are skipped by rcparser */
static void
test_very_long_lines(void)
{
	/* Build a file with a line > 1024 chars, then a normal line */
	FILE *f = fopen(TEST_INIT, "w");
	assert(f);
	fprintf(f, "session.screen0.workspaces: ");
	for (int i = 0; i < 1100; i++)
		fputc('1', f);
	fprintf(f, "\n");
	fprintf(f, "session.screen0.toolbar.visible: false\n");
	fclose(f);

	struct wm_config *c = config_create();
	int ret = config_load(c, TEST_INIT);
	assert(ret == 0);

	/* The long line should have been skipped */
	assert(c->workspace_count == 4); /* default */
	/* The short line after should have been parsed */
	assert(c->toolbar_visible == false);

	config_destroy(c);
	printf("  PASS: test_very_long_lines\n");
}

/* Test: workspace names with empty middle entry */
static void
test_empty_workspace_names(void)
{
	/* strtok coalesces consecutive delimiters, so ",, " yields only
	 * one token. Use "A, , C" to get a trimmed-empty middle name. */
	write_file(TEST_INIT,
		"session.screen0.workspaces: 3\n"
		"session.screen0.workspaceNames: A, , C\n"
	);

	struct wm_config *c = config_create();
	int ret = config_load(c, TEST_INIT);
	assert(ret == 0);

	assert(c->workspace_name_count == 3);
	assert(strcmp(c->workspace_names[0], "A") == 0);
	/* Middle name is space-only, trims to empty string */
	assert(strcmp(c->workspace_names[1], "") == 0);
	assert(strcmp(c->workspace_names[2], "C") == 0);

	config_destroy(c);
	printf("  PASS: test_empty_workspace_names\n");
}

/* Test: all toolbar placement variants */
static void
test_all_toolbar_placements(void)
{
	const struct {
		const char *value;
		enum wm_toolbar_placement expected;
	} cases[] = {
		{"TopLeft", WM_TOOLBAR_TOP_LEFT},
		{"TopCenter", WM_TOOLBAR_TOP_CENTER},
		{"TopRight", WM_TOOLBAR_TOP_RIGHT},
		{"BottomLeft", WM_TOOLBAR_BOTTOM_LEFT},
		{"BottomCenter", WM_TOOLBAR_BOTTOM_CENTER},
		{"BottomRight", WM_TOOLBAR_BOTTOM_RIGHT},
	};

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		char buf[256];
		snprintf(buf, sizeof(buf),
			"session.screen0.toolbar.placement: %s\n",
			cases[i].value);
		write_file(TEST_INIT, buf);

		struct wm_config *c = config_create();
		config_load(c, TEST_INIT);
		assert(c->toolbar_placement == cases[i].expected);
		config_destroy(c);
	}

	/* Unknown value should default to BottomCenter */
	write_file(TEST_INIT,
		"session.screen0.toolbar.placement: InvalidPlace\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->toolbar_placement == WM_TOOLBAR_BOTTOM_CENTER);
	config_destroy(c);

	printf("  PASS: test_all_toolbar_placements\n");
}

/* Test: all slit placement variants */
static void
test_all_slit_placements(void)
{
	const struct {
		const char *value;
		int expected;
	} cases[] = {
		{"TopLeft", 0},
		{"TopCenter", 1},
		{"TopRight", 2},
		{"RightTop", 3},
		{"RightCenter", 4},
		{"RightBottom", 5},
		{"BottomLeft", 6},
		{"BottomCenter", 7},
		{"BottomRight", 8},
		{"LeftTop", 9},
		{"LeftCenter", 10},
		{"LeftBottom", 11},
	};

	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		char buf[256];
		snprintf(buf, sizeof(buf),
			"session.screen0.slit.placement: %s\n",
			cases[i].value);
		write_file(TEST_INIT, buf);

		struct wm_config *c = config_create();
		config_load(c, TEST_INIT);
		assert(c->slit_placement == cases[i].expected);
		config_destroy(c);
	}

	/* Unknown value defaults to 4 (RightCenter) */
	write_file(TEST_INIT,
		"session.screen0.slit.placement: Nonsense\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_placement == 4);
	config_destroy(c);

	printf("  PASS: test_all_slit_placements\n");
}

/* Test: incomplete struts (fewer than 4 values) */
static void
test_incomplete_struts(void)
{
	/* Only 2 values provided */
	write_file(TEST_INIT,
		"session.screen0.struts: 10 20\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->struts[0] == 10);
	assert(c->struts[1] == 20);
	/* sscanf only reads what it can; remaining should be 0 (calloc) */
	assert(c->struts[2] == 0);
	assert(c->struts[3] == 0);

	config_destroy(c);
	printf("  PASS: test_incomplete_struts\n");
}

/* Test: slit layer parsing (named and numeric) */
static void
test_slit_layer_parsing(void)
{
	/* AboveDock / Above = 6 */
	write_file(TEST_INIT,
		"session.screen0.slit.layer: AboveDock\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_layer == 6);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.slit.layer: Above\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_layer == 6);
	config_destroy(c);

	/* Bottom = 2 */
	write_file(TEST_INIT,
		"session.screen0.slit.layer: Bottom\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_layer == 2);
	config_destroy(c);

	/* Normal = 4, Dock = 4 */
	write_file(TEST_INIT,
		"session.screen0.slit.layer: Normal\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_layer == 4);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.slit.layer: Dock\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_layer == 4);
	config_destroy(c);

	printf("  PASS: test_slit_layer_parsing\n");
}

/* Test: slit direction parsing */
static void
test_slit_direction_parsing(void)
{
	write_file(TEST_INIT,
		"session.screen0.slit.direction: Horizontal\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_direction == 1);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.slit.direction: Vertical\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_direction == 0);
	config_destroy(c);

	/* Unknown defaults to Vertical (0) */
	write_file(TEST_INIT,
		"session.screen0.slit.direction: Sideways\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_direction == 0);
	config_destroy(c);

	printf("  PASS: test_slit_direction_parsing\n");
}

/* Test: slit alpha clamping */
static void
test_slit_alpha_clamp(void)
{
	write_file(TEST_INIT,
		"session.screen0.slit.alpha: -10\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_alpha == 0);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.slit.alpha: 999\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_alpha == 255);
	config_destroy(c);

	printf("  PASS: test_slit_alpha_clamp\n");
}

/* Test: toolbar width percent clamping */
static void
test_toolbar_width_percent_clamp(void)
{
	/* Below minimum (10) */
	write_file(TEST_INIT,
		"session.screen0.toolbar.widthPercent: 1\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->toolbar_width_percent == 10);
	config_destroy(c);

	/* Above maximum (100) */
	write_file(TEST_INIT,
		"session.screen0.toolbar.widthPercent: 200\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->toolbar_width_percent == 100);
	config_destroy(c);

	printf("  PASS: test_toolbar_width_percent_clamp\n");
}

/* Test: animation duration clamping */
static void
test_animation_duration_clamp(void)
{
	write_file(TEST_INIT,
		"session.screen0.animationDuration: -100\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->animation_duration_ms == 0);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.animationDuration: 99999\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->animation_duration_ms == 5000);
	config_destroy(c);

	printf("  PASS: test_animation_duration_clamp\n");
}

/* Test: all remaining placement policies */
static void
test_remaining_placement_policies(void)
{
	write_file(TEST_INIT,
		"session.screen0.windowPlacement: RowMinOverlapPlacement\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->placement_policy == WM_PLACEMENT_ROW_MIN_OVERLAP);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.windowPlacement: ColMinOverlapPlacement\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->placement_policy == WM_PLACEMENT_COL_MIN_OVERLAP);
	config_destroy(c);

	/* Unknown placement defaults to RowSmart */
	write_file(TEST_INIT,
		"session.screen0.windowPlacement: UnknownPlacement\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->placement_policy == WM_PLACEMENT_ROW_SMART);
	config_destroy(c);

	printf("  PASS: test_remaining_placement_policies\n");
}

/* Test: workspace mode (per-output vs global) */
static void
test_workspace_mode(void)
{
	write_file(TEST_INIT,
		"session.screen0.workspaceMode: per-output\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->workspace_mode == WM_WORKSPACE_PER_OUTPUT);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.workspaceMode: global\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->workspace_mode == WM_WORKSPACE_GLOBAL);
	config_destroy(c);

	printf("  PASS: test_workspace_mode\n");
}

/* Test: snap zone threshold clamping */
static void
test_snap_zone_threshold_clamp(void)
{
	write_file(TEST_INIT,
		"session.screen0.enableWindowSnapping: true\n"
		"session.screen0.snapZoneThreshold: 0\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->snap_zone_threshold == 1);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.snapZoneThreshold: 999\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->snap_zone_threshold == 100);
	config_destroy(c);

	printf("  PASS: test_snap_zone_threshold_clamp\n");
}

/* Test: config_load with NULL config_dir returns error */
static void
test_load_null_config_dir(void)
{
	struct wm_config *c = config_create();
	free(c->config_dir);
	c->config_dir = NULL;

	int ret = config_load(c, NULL);
	assert(ret == -1);

	config_destroy(c);
	printf("  PASS: test_load_null_config_dir\n");
}

/* Test: comments and blank lines are skipped */
static void
test_comments_and_blank_lines(void)
{
	write_file(TEST_INIT,
		"# This is a comment\n"
		"! This is also a comment\n"
		"\n"
		"   \n"
		"session.screen0.workspaces: 7\n"
	);

	struct wm_config *c = config_create();
	int ret = config_load(c, TEST_INIT);
	assert(ret == 0);
	assert(c->workspace_count == 7);

	config_destroy(c);
	printf("  PASS: test_comments_and_blank_lines\n");
}

/* Test: mouse button remapping */
static void
test_mouse_button_remapping(void)
{
	write_file(TEST_INIT,
		"session.mouse.button1.map: BTN_RIGHT\n"
		"session.mouse.button2.map: BTN_LEFT\n"
		"session.mouse.button3.map: BTN_MIDDLE\n"
		"session.mouse.button4.map: BTN_EXTRA\n"
		"session.mouse.button5.map: BTN_SIDE\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->mouse_button_map[1] == BTN_RIGHT);
	assert(c->mouse_button_map[2] == BTN_LEFT);
	assert(c->mouse_button_map[3] == BTN_MIDDLE);
	assert(c->mouse_button_map[4] == BTN_EXTRA);
	assert(c->mouse_button_map[5] == BTN_SIDE);

	config_destroy(c);

	/* Unknown button name falls back to default */
	write_file(TEST_INIT,
		"session.mouse.button1.map: BTN_UNKNOWN\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->mouse_button_map[1] == BTN_LEFT); /* default for button1 */
	config_destroy(c);

	printf("  PASS: test_mouse_button_remapping\n");
}

/* Test: file paths with absolute path */
static void
test_file_path_absolute(void)
{
	write_file(TEST_INIT,
		"session.keyFile: /tmp/fluxland-test/custom-keys\n"
		"session.appsFile: /tmp/fluxland-test/custom-apps\n"
		"session.menuFile: /tmp/fluxland-test/custom-menu\n"
		"session.styleFile: /tmp/fluxland-test/custom-style\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->keys_file != NULL);
	assert(strcmp(c->keys_file, "/tmp/fluxland-test/custom-keys") == 0);
	assert(strcmp(c->apps_file, "/tmp/fluxland-test/custom-apps") == 0);
	assert(strcmp(c->menu_file, "/tmp/fluxland-test/custom-menu") == 0);
	assert(strcmp(c->style_file, "/tmp/fluxland-test/custom-style") == 0);

	config_destroy(c);
	printf("  PASS: test_file_path_absolute\n");
}

/* Test: file paths with tilde expansion */
static void
test_file_path_tilde(void)
{
	write_file(TEST_INIT,
		"session.keyFile: ~/my-keys\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	const char *home = getenv("HOME");
	if (home) {
		char expected[4096];
		snprintf(expected, sizeof(expected), "%s/my-keys", home);
		assert(c->keys_file != NULL);
		assert(strcmp(c->keys_file, expected) == 0);
	}

	config_destroy(c);
	printf("  PASS: test_file_path_tilde\n");
}

/* Test: file paths with relative path (no / or ~ prefix) */
static void
test_file_path_relative(void)
{
	write_file(TEST_INIT,
		"session.keyFile: custom-keys\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	/* Relative paths are returned as-is via strdup */
	assert(c->keys_file != NULL);
	assert(strcmp(c->keys_file, "custom-keys") == 0);

	config_destroy(c);
	printf("  PASS: test_file_path_relative\n");
}

/* Test: slitlist file path */
static void
test_slitlist_file_path(void)
{
	write_file(TEST_INIT,
		"session.slitlistFile: /tmp/fluxland-test/myslitlist\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->slitlist_file != NULL);
	assert(strcmp(c->slitlist_file, "/tmp/fluxland-test/myslitlist") == 0);

	config_destroy(c);
	printf("  PASS: test_slitlist_file_path\n");
}

/* Test: placement direction settings */
static void
test_placement_directions(void)
{
	write_file(TEST_INIT,
		"session.screen0.rowPlacementDirection: RightToLeft\n"
		"session.screen0.colPlacementDirection: BottomToTop\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->row_right_to_left == true);
	assert(c->col_bottom_to_top == true);

	config_destroy(c);

	/* Default directions */
	write_file(TEST_INIT,
		"session.screen0.rowPlacementDirection: LeftToRight\n"
		"session.screen0.colPlacementDirection: TopToBottom\n"
	);
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->row_right_to_left == false);
	assert(c->col_bottom_to_top == false);
	config_destroy(c);

	printf("  PASS: test_placement_directions\n");
}

/* Test: tab-related settings */
static void
test_tab_settings(void)
{
	write_file(TEST_INIT,
		"session.screen0.tabFocusModel: MouseTabFocus\n"
		"session.screen0.tabs.intitlebar: false\n"
		"session.screen0.tab.placement: Bottom\n"
		"session.screen0.tab.width: 80\n"
		"session.screen0.tabPadding: 4\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->tab_focus_model == 1); /* MouseTabFocus */
	assert(c->tabs_intitlebar == false);
	assert(c->tab_placement == WM_TAB_BOTTOM); /* Fluxbox's Bottom */
	assert(c->tab_width == 80);
	assert(c->tab_padding == 4);

	config_destroy(c);

	/* Left tab placement */
	write_file(TEST_INIT,
		"session.screen0.tab.placement: Left\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->tab_placement == WM_TAB_LEFT);
	config_destroy(c);

	/* Right tab placement */
	write_file(TEST_INIT,
		"session.screen0.tab.placement: Right\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->tab_placement == WM_TAB_RIGHT);
	config_destroy(c);

	/* Fluxbox's other names; TopLeft and 64 when unset */
	write_file(TEST_INIT,
		"session.screen0.tab.placement: LeftTop\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->tab_placement == WM_TAB_LEFT_TOP);
	config_destroy(c);
	write_file(TEST_INIT, "session.screen0.tab.placement: Top\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->tab_placement == WM_TAB_TOP);
	assert(c->tab_width == 64);
	config_destroy(c);
	write_file(TEST_INIT, "session.screen0.tabs.intitlebar: true\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->tab_placement == WM_TAB_TOP_LEFT);
	config_destroy(c);

	/* ClickTabFocus (default) */
	write_file(TEST_INIT,
		"session.screen0.tabFocusModel: ClickTabFocus\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->tab_focus_model == 0);
	config_destroy(c);

	printf("  PASS: test_tab_settings\n");
}

/* Test: iconbar configuration options */
static void
test_iconbar_settings(void)
{
	write_file(TEST_INIT,
		"session.screen0.iconbar.alignment: Left\n"
		"session.screen0.iconbar.iconWidth: 128\n"
		"session.screen0.iconbar.usePixmap: false\n"
		"session.screen0.iconbar.wheelMode: Off\n"
		"session.screen0.iconbar.iconifiedPattern: (%s)\n"
	);

	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->iconbar_alignment == 0); /* Left */
	assert(c->iconbar_icon_width == 128);
	assert(c->iconbar_use_pixmap == false);
	assert(c->iconbar_wheel_mode == 1); /* Off */
	assert(c->iconbar_iconified_pattern != NULL);
	assert(strcmp(c->iconbar_iconified_pattern, "(%s)") == 0);

	config_destroy(c);

	/* Right alignment */
	write_file(TEST_INIT,
		"session.screen0.iconbar.alignment: Right\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->iconbar_alignment == 2);
	config_destroy(c);

	/* Unknown alignment defaults to Center */
	write_file(TEST_INIT,
		"session.screen0.iconbar.alignment: Unknown\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->iconbar_alignment == 1);
	config_destroy(c);

	/* Screen wheel mode (default/non-Off) */
	write_file(TEST_INIT,
		"session.screen0.iconbar.wheelMode: Screen\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->iconbar_wheel_mode == 0);
	config_destroy(c);

	printf("  PASS: test_iconbar_settings\n");
}

/* Test: slit layer with numeric value */
static void
test_slit_layer_numeric(void)
{
	/* Fluxbox's layer numbers: 0 Menu ... 6 Top, 8 Normal, 12 Desktop */
	static const struct { const char *value; int layer; } t[] = {
		{ "0", 6 }, { "2", 6 }, { "4", 4 }, { "7", 4 }, { "8", 4 },
		{ "10", 2 }, { "12", 2 }, { "Top", 4 }, { "Menu", 6 },
		{ "Desktop", 2 },
	};
	struct wm_config *c;
	for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
		char line[64];
		snprintf(line, sizeof(line), "session.screen0.slit.layer: %s\n",
			t[i].value);
		write_file(TEST_INIT, line);
		c = config_create();
		config_load(c, TEST_INIT);
		assert(c->slit_layer == t[i].layer);
		config_destroy(c);
	}

	printf("  PASS: test_slit_layer_numeric\n");
}

/* Test: slit layer with unknown non-numeric string */
static void
test_slit_layer_unknown_string(void)
{
	write_file(TEST_INIT,
		"session.screen0.slit.layer: SomeGarbage\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_layer == 4); /* default fallback */
	config_destroy(c);

	printf("  PASS: test_slit_layer_unknown_string\n");
}

/* Test: toolbar tools layout override */
static void
test_toolbar_tools_override(void)
{
	write_file(TEST_INIT,
		"session.screen0.toolbar.tools: clock iconbar\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->toolbar_tools != NULL);
	assert(strcmp(c->toolbar_tools, "clock iconbar") == 0);

	config_destroy(c);
	printf("  PASS: test_toolbar_tools_override\n");
}

/* Test: show window position option */
static void
test_show_window_position(void)
{
	write_file(TEST_INIT,
		"session.screen0.showWindowPosition: true\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->show_window_position == true);
	config_destroy(c);

	/* Default is false */
	write_file(TEST_INIT, "\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->show_window_position == false);
	config_destroy(c);

	printf("  PASS: test_show_window_position\n");
}

/* Test: auto tab placement */
static void
test_auto_tab_placement(void)
{
	write_file(TEST_INIT,
		"session.screen0.autoTabPlacement: true\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->auto_tab_placement == true);
	config_destroy(c);

	printf("  PASS: test_auto_tab_placement\n");
}

/* Test: edge resize snap threshold clamping */
static void
test_edge_resize_snap_threshold_clamp(void)
{
	/* Negative value clamps to 0 */
	write_file(TEST_INIT,
		"session.screen0.edgeResizeSnapThreshold: -5\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->edge_resize_snap_threshold == 0);
	config_destroy(c);

	printf("  PASS: test_edge_resize_snap_threshold_clamp\n");
}

/* Test: animation boolean options */
static void
test_animation_booleans(void)
{
	write_file(TEST_INIT,
		"session.screen0.animateWindowMap: true\n"
		"session.screen0.animateWindowUnmap: true\n"
		"session.screen0.animateMinimize: true\n"
	);
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);

	assert(c->animate_window_map == true);
	assert(c->animate_window_unmap == true);
	assert(c->animate_minimize == true);

	config_destroy(c);
	printf("  PASS: test_animation_booleans\n");
}

/* Test: slit max over option */
static void
test_slit_max_over(void)
{
	write_file(TEST_INIT,
		"session.screen0.slit.maxOver: true\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_max_over == true);
	config_destroy(c);

	printf("  PASS: test_slit_max_over\n");
}

/* Test: workspace warping */
static void
test_workspace_warping(void)
{
	write_file(TEST_INIT,
		"session.screen0.workspacewarping: false\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->workspace_warping == false);
	config_destroy(c);

	printf("  PASS: test_workspace_warping\n");
}

/* Test: session.input.* scopes and settings */
static void
test_input_rules(void)
{
	write_file(TEST_INIT,
		"session.input.naturalScroll: true\n"
		"session.input.touchpad.tap: true\n"
		"session.input.touchpad.tapButtonMap: lmr\n"
		"session.input.touchpad.tapFingers: 1, 3\n"
		"session.input.touchpad.scrollMethod: twoFinger\n"
		"session.input.touchpad.clickMethod: clickFinger\n"
		"session.input.touchpad.horizontalScroll: false\n"
		"session.input.pointer.accelProfile: flat\n"
		"session.input.pointer.accelSpeed: -0.5\n"
		"session.input.device.Logitech_USB_Trackball.scrollMethod: button\n"
		"session.input.device.Logitech_USB_Trackball.scrollButton: 276\n"
		"session.input.device.Logitech_USB_Trackball.leftHanded: yes\n"
		"session.input.sendEvents: disabledOnExternalMouse\n");
	struct wm_config *c = config_create();
	assert(c->input_rule_count == 0);
	config_load(c, TEST_INIT);
	assert(c->input_rule_count == 4);

	struct wm_input_rule *all = NULL, *tp = NULL, *ptr = NULL, *dev = NULL;
	for (int i = 0; i < c->input_rule_count; i++) {
		struct wm_input_rule *r = &c->input_rules[i];
		switch (r->scope) {
		case WM_INPUT_SCOPE_ALL: all = r; break;
		case WM_INPUT_SCOPE_TOUCHPAD: tp = r; break;
		case WM_INPUT_SCOPE_POINTER: ptr = r; break;
		case WM_INPUT_SCOPE_DEVICE: dev = r; break;
		}
	}
	assert(all && tp && ptr && dev);
	assert(all->natural_scroll == 1 && all->send_events == 2);
	assert(all->tap == -1 && isnan(all->accel_speed));
	assert(tp->tap == 1 && tp->tap_button_map == 1);
	assert(tp->tap_fingers == 5 && all->tap_fingers == -1);
	assert(tp->scroll_method == 1 && tp->click_method == 2);
	assert(tp->natural_scroll == -1);
	assert(tp->horizontal_scroll == 0 && all->horizontal_scroll == -1);
	assert(ptr->accel_profile == 0 && ptr->accel_speed == -0.5);
	assert(strcmp(dev->device, "Logitech_USB_Trackball") == 0);
	assert(dev->scroll_method == 3 && dev->scroll_button == 276);
	assert(dev->left_handed == 1);

	/* Reload replaces the rules instead of accumulating them */
	write_file(TEST_INIT, "session.input.tap: false\n"
		"session.input.accelSpeed: 3\n"
		"session.input.tapFingers: 4\n"
		"session.input.scrollMethod: sideways\n"
		"session.input.bogus: 1\n");
	config_load(c, TEST_INIT);
	assert(c->input_rule_count == 1);
	assert(c->input_rules[0].tap == 0);
	/* Out of range / unknown values leave libinput's default */
	assert(isnan(c->input_rules[0].accel_speed));
	assert(c->input_rules[0].scroll_method == -1);
	assert(c->input_rules[0].tap_fingers == -1);
	config_destroy(c);

	printf("  PASS: test_input_rules\n");
}

/* Test: session.output.<Connector>.* */
static void
test_output_rules(void)
{
	int w, h, mhz;
	assert(config_parse_output_mode("2560x1440@143.97", &w, &h, &mhz));
	assert(w == 2560 && h == 1440 && mhz == 143970);
	assert(config_parse_output_mode("800X600", &w, &h, &mhz) && mhz == 0);
	assert(config_parse_output_mode("1920x1080@60Hz", &w, &h, &mhz));
	assert(mhz == 60000);
	assert(!config_parse_output_mode("1920", &w, &h, &mhz));
	assert(!config_parse_output_mode("1920x", &w, &h, &mhz));
	assert(!config_parse_output_mode("0x0", &w, &h, &mhz));
	assert(!config_parse_output_mode("1920x1080@", &w, &h, &mhz));
	assert(config_parse_output_transform("flipped-90") == 5);
	assert(config_parse_output_transform("Normal") == 0);
	assert(config_parse_output_transform("45") == -1);

	write_file(TEST_INIT,
		"session.output.HDMI-A-1.mode: 2560x1440@59.95\n"
		"session.output.HDMI-A-1.position: -2560,120\n"
		"session.output.HDMI-A-1.transform: 270\n"
		"session.output.eDP-1.scale: 1.25\n"
		"session.output.eDP-1.adaptiveSync: yes\n"
		"session.output.DP-2.enabled: false\n"
		"session.output.DP-2.scale: 99\n"
		"session.output.DP-2.position: 10\n"
		"session.output.DP-2.wobble: 1\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->output_rule_count == 3);

	const struct wm_output_rule *hdmi =
		config_find_output_rule(c, "HDMI-A-1");
	assert(hdmi && hdmi->width == 2560 && hdmi->height == 1440);
	assert(hdmi->refresh_mhz == 59950);
	assert(hdmi->has_position && hdmi->x == -2560 && hdmi->y == 120);
	assert(hdmi->transform == 3 && hdmi->enabled == -1);
	assert(isnan(hdmi->scale));

	const struct wm_output_rule *edp = config_find_output_rule(c, "eDP-1");
	assert(edp && edp->scale == 1.25 && edp->adaptive_sync == 1);
	assert(edp->width == 0 && !edp->has_position);

	/* Bad values are ignored, the rest still applies */
	const struct wm_output_rule *dp = config_find_output_rule(c, "DP-2");
	assert(dp && dp->enabled == 0 && isnan(dp->scale));
	assert(!dp->has_position);
	assert(config_find_output_rule(c, "DP-3") == NULL);
	config_destroy(c);

	printf("  PASS: test_output_rules\n");
}

/* Test: session.switch.* commands */
static void
test_switch_commands(void)
{
	write_file(TEST_INIT,
		"session.switch.lidClose: Exec swaylock\n"
		"session.switch.tabletModeOn: MacroCmd {Exec a} {Exec b}\n"
		"session.updateActivationEnvironment: false\n");
	struct wm_config *c = config_create();
	assert(c->update_activation_env == -1);
	config_load(c, TEST_INIT);
	assert(strcmp(c->switch_commands[WM_SWITCH_LID_CLOSE],
		"Exec swaylock") == 0);
	assert(c->switch_commands[WM_SWITCH_LID_OPEN] == NULL);
	assert(strcmp(c->switch_commands[WM_SWITCH_TABLET_MODE_ON],
		"MacroCmd {Exec a} {Exec b}") == 0);
	assert(c->update_activation_env == 0);

	/* Removed from init: cleared on reload */
	write_file(TEST_INIT, "session.updateActivationEnvironment: auto\n");
	config_load(c, TEST_INIT);
	assert(c->switch_commands[WM_SWITCH_LID_CLOSE] == NULL);
	assert(c->update_activation_env == -1);
	config_destroy(c);
	printf("  PASS: test_switch_commands\n");
}

/* Test: iconbar icon width negative clamping */
static void
test_iconbar_icon_width_clamp(void)
{
	write_file(TEST_INIT,
		"session.screen0.iconbar.iconWidth: -10\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->iconbar_icon_width == 0);
	config_destroy(c);

	printf("  PASS: test_iconbar_icon_width_clamp\n");
}

/* Test: tab width and padding negative clamping */
static void
test_tab_width_and_padding_clamp(void)
{
	write_file(TEST_INIT,
		"session.screen0.tab.width: -5\n"
		"session.screen0.tabPadding: -3\n"
	);
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->tab_width == 64);	/* Fluxbox's, for a bad one */
	assert(c->tab_padding == 0);
	config_destroy(c);

	printf("  PASS: test_tab_width_and_padding_clamp\n");
}

/* Test: slit layer falls back to rc_get_int when no string value */
static void
test_slit_layer_fallback_to_int(void)
{
	/* When session.screen0.slit.layer has no string value,
	 * the code falls back to rc_get_int with default 4 */
	write_file(TEST_INIT, "\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->slit_layer == 4); /* default from rc_get_int fallback */
	config_destroy(c);

	printf("  PASS: test_slit_layer_fallback_to_int\n");
}

/* Test: session.screen0.pseudoTransparency (default off) */
static void
test_pseudo_transparency(void)
{
	write_file(TEST_INIT, "\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->pseudo_transparency == false);
	config_destroy(c);

	write_file(TEST_INIT, "session.screen0.pseudoTransparency: true\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->pseudo_transparency == true);
	config_destroy(c);
	printf("  PASS: test_pseudo_transparency\n");
}

/* Test: toolbar.onoutput and slit.onoutput (a connector name, or none) */
static void
test_on_output(void)
{
	write_file(TEST_INIT, "\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->toolbar_on_output == NULL);
	assert(c->slit_on_output == NULL);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.toolbar.onoutput: HDMI-A-1\n"
		"session.screen0.slit.onoutput: DP-2\n"
		"session.screen0.toolbar.onhead: 2\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->toolbar_on_output && !strcmp(c->toolbar_on_output, "HDMI-A-1"));
	assert(c->slit_on_output && !strcmp(c->slit_on_output, "DP-2"));
	assert(c->toolbar_on_head == 2);
	/* reloaded without it: none again, nothing left over */
	write_file(TEST_INIT, "\n");
	config_load(c, TEST_INIT);
	assert(c->toolbar_on_output == NULL);
	config_destroy(c);
	printf("  PASS: test_on_output\n");
}

/* Test: systray.activationGrace: off by default, in ms, kept in range */
static void
test_systray_activation_grace(void)
{
	write_file(TEST_INIT, "\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->systray_activation_grace_ms == 0);

	write_file(TEST_INIT, "session.screen0.systray.activationGrace: 500\n");
	config_load(c, TEST_INIT);
	assert(c->systray_activation_grace_ms == 500);

	write_file(TEST_INIT, "session.screen0.systray.activationGrace: -3\n");
	config_load(c, TEST_INIT);
	assert(c->systray_activation_grace_ms == 0);

	write_file(TEST_INIT, "session.screen0.systray.activationGrace: 99999\n");
	config_load(c, TEST_INIT);
	assert(c->systray_activation_grace_ms == 10000);

	/* reloaded without it: off again */
	write_file(TEST_INIT, "\n");
	config_load(c, TEST_INIT);
	assert(c->systray_activation_grace_ms == 0);
	config_destroy(c);
	printf("  PASS: test_systray_activation_grace\n");
}

/* Test: the snap layout picker's keys, layouts, and their defaults */
static void
test_snap_layouts(void)
{
	write_file(TEST_INIT, "\n");
	struct wm_config *c = config_create();
	config_load(c, TEST_INIT);
	assert(c->snap_layout_picker == false);
	assert(c->snap_layout_picker_size == 120);
	assert(c->snap_layout_picker_columns == 4);
	assert(c->snap_layout_count == 8);
	/* the splits in two: left heavy, even, right heavy, top and bottom */
	assert(c->snap_layouts[0].cell_count == 2);
	assert(c->snap_layouts[0].cells[1].x == 667);
	assert(c->snap_layouts[1].cell_count == 2);
	assert(c->snap_layouts[1].cells[1].x == 500);
	assert(c->snap_layouts[2].cells[1].x == 333);
	assert(c->snap_layouts[3].cell_count == 2);
	assert(c->snap_layouts[3].cells[1].y == 500 &&
		c->snap_layouts[3].cells[1].w == 1000);
	/* then three or more panes: the even thirds are under the even halves */
	assert(c->snap_layouts[4].cell_count == 3);
	assert(c->snap_layouts[5].cell_count == 3);
	assert(c->snap_layouts[7].cell_count == 4);
	/* thirds meet with no gap and no overlap */
	assert(c->snap_layouts[5].cells[0].x + c->snap_layouts[5].cells[0].w ==
		c->snap_layouts[5].cells[1].x);
	assert(c->snap_layouts[5].cells[2].x + c->snap_layouts[5].cells[2].w ==
		1000);
	config_destroy(c);

	write_file(TEST_INIT,
		"session.screen0.snapLayoutPicker: true\n"
		"session.screen0.snapLayoutPickerSize: 1000\n"
		"session.screen0.snapLayouts: 0,0,50,100 50,0,50,100;"
		" 0,0,33.5,100 bogus 10,10,0,5 90,0,20,100 33.5,0,66.5,100;"
		" nonsense\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->snap_layout_picker == true);
	assert(c->snap_layout_picker_size == 300); /* clamped */
	assert(c->snap_layout_count == 2);	/* "nonsense" has no cell */
	assert(c->snap_layouts[0].cell_count == 2);
	assert(c->snap_layouts[1].cell_count == 2); /* bad cells skipped */
	assert(c->snap_layouts[1].cells[0].w == 335);
	assert(c->snap_layouts[1].cells[1].x == 335);
	config_destroy(c);

	/* nothing usable: the defaults */
	write_file(TEST_INIT, "session.screen0.snapLayouts: junk\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->snap_layout_count == 8);
	config_destroy(c);

	/* the columns of the picker: set, clamped, and 0 for as many as fit */
	write_file(TEST_INIT, "session.screen0.snapLayoutPickerColumns: 3\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->snap_layout_picker_columns == 3);
	config_destroy(c);
	write_file(TEST_INIT, "session.screen0.snapLayoutPickerColumns: 99\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->snap_layout_picker_columns == 12);
	config_destroy(c);
	write_file(TEST_INIT, "session.screen0.snapLayoutPickerColumns: 0\n");
	c = config_create();
	config_load(c, TEST_INIT);
	assert(c->snap_layout_picker_columns == 0);
	config_destroy(c);

	printf("  PASS: test_snap_layouts\n");
}

/* Test: a new user gets the default files; nothing is overwritten, and a
 * ~/.fluxbox or FLUXLAND_CONFIG_DIR is left alone */
static void
test_setup_files(void)
{
	char root[] = "/tmp/fluxland-setup-XXXXXX";
	assert(mkdtemp(root));
	char data[256], home[256], path[512];
	snprintf(data, sizeof(data), "%s/data", root);
	snprintf(home, sizeof(home), "%s/home", root);
	mkdir(data, 0755);
	mkdir(home, 0755);
	snprintf(path, sizeof(path), "%s/examples", data);
	mkdir(path, 0755);
	const char *names[] = { "init", "keys", "apps", "menu",
		"windowmenu", "startup" };
	for (int i = 0; i < 6; i++) {
		snprintf(path, sizeof(path), "%s/examples/%s", data, names[i]);
		write_file(path, names[i]);
	}

	char *old_home = getenv("HOME") ? strdup(getenv("HOME")) : NULL;
	char *old_xdg = getenv("XDG_CONFIG_HOME") ?
		strdup(getenv("XDG_CONFIG_HOME")) : NULL;
	char *old_dir = getenv("FLUXLAND_CONFIG_DIR") ?
		strdup(getenv("FLUXLAND_CONFIG_DIR")) : NULL;
	setenv("HOME", home, 1);
	unsetenv("XDG_CONFIG_HOME");

	/* FLUXLAND_CONFIG_DIR: not ours to fill */
	setenv("FLUXLAND_CONFIG_DIR", root, 1);
	assert(wm_config_setup_files(data) == 0);
	unsetenv("FLUXLAND_CONFIG_DIR");

	/* A Fluxbox user without ~/.config/fluxland: ~/.fluxbox is used */
	snprintf(path, sizeof(path), "%s/.fluxbox", home);
	mkdir(path, 0755);
	assert(wm_config_setup_files(data) == 0);
	snprintf(path, sizeof(path), "%s/.config", home);
	assert(access(path, F_OK) != 0);
	snprintf(path, sizeof(path), "%s/.fluxbox", home);
	rmdir(path);

	/* A new user: ~/.config/fluxland made and filled */
	assert(wm_config_setup_files(data) == 6);
	snprintf(path, sizeof(path), "%s/.config/fluxland/menu", home);
	FILE *f = fopen(path, "r");
	assert(f);
	char buf[32] = "";
	assert(fgets(buf, sizeof(buf), f));
	fclose(f);
	assert(strcmp(buf, "menu") == 0);

	/* A file of the user's own stays; only a missing one comes back */
	snprintf(path, sizeof(path), "%s/.config/fluxland/keys", home);
	write_file(path, "mine");
	snprintf(path, sizeof(path), "%s/.config/fluxland/apps", home);
	unlink(path);
	assert(wm_config_setup_files(data) == 1);
	snprintf(path, sizeof(path), "%s/.config/fluxland/keys", home);
	f = fopen(path, "r");
	assert(f && fgets(buf, sizeof(buf), f));
	fclose(f);
	assert(strcmp(buf, "mine") == 0);

	/* XDG_CONFIG_HOME is where it goes when set */
	snprintf(path, sizeof(path), "%s/xdg", root);
	setenv("XDG_CONFIG_HOME", path, 1);
	assert(wm_config_setup_files(data) == 6);
	snprintf(path, sizeof(path), "%s/xdg/fluxland/init", root);
	assert(access(path, F_OK) == 0);

	if (old_home) setenv("HOME", old_home, 1);
	if (old_xdg) setenv("XDG_CONFIG_HOME", old_xdg, 1);
	else unsetenv("XDG_CONFIG_HOME");
	if (old_dir) setenv("FLUXLAND_CONFIG_DIR", old_dir, 1);
	free(old_home);
	free(old_xdg);
	free(old_dir);
	char cmd[300];
	snprintf(cmd, sizeof(cmd), "rm -rf %s", root);
	assert(system(cmd) == 0);
	printf("  PASS: test_setup_files\n");
}

int
main(void)
{
	printf("test_config:\n");
	setup();

	test_create_destroy();
	test_destroy_null();
	test_load_nonexistent();
	test_load_basic();
	test_focus_models();
	test_input_emulation();
	test_xwayland_keyboard_grab();
	test_snap_layouts();
	test_on_output();
	test_systray_activation_grace();
	test_pseudo_transparency();
	test_dpi();
	test_placement_policies();
	test_workspace_names();
	test_workspace_count_clamp();
	test_xkb_settings();
	test_new_config_options();
	test_alpha_clamping();
	test_iconbar_modes();
	test_reload();
	test_reload_removed_lines();
	test_phase5b_config_options();
	test_fluxbox_init_keys();
	test_set_resource();
	test_double_click_interval_clamp();
	test_menu_alpha_clamp();
	test_phase5c_config_options();

	/* New coverage tests */
	test_malformed_lines();
	test_empty_values();
	test_duplicate_keys();
	test_very_long_lines();
	test_empty_workspace_names();
	test_all_toolbar_placements();
	test_all_slit_placements();
	test_incomplete_struts();
	test_slit_layer_parsing();
	test_slit_direction_parsing();
	test_slit_alpha_clamp();
	test_toolbar_width_percent_clamp();
	test_animation_duration_clamp();
	test_remaining_placement_policies();
	test_workspace_mode();
	test_snap_zone_threshold_clamp();
	test_load_null_config_dir();
	test_comments_and_blank_lines();

	/* Phase 9 coverage expansion */
	test_mouse_button_remapping();
	test_file_path_absolute();
	test_file_path_tilde();
	test_file_path_relative();
	test_slitlist_file_path();
	test_placement_directions();
	test_tab_settings();
	test_iconbar_settings();
	test_slit_layer_numeric();
	test_slit_layer_unknown_string();
	test_toolbar_tools_override();
	test_show_window_position();
	test_auto_tab_placement();
	test_edge_resize_snap_threshold_clamp();
	test_animation_booleans();
	test_slit_max_over();
	test_workspace_warping();
	test_input_rules();
	test_output_rules();
	test_switch_commands();
	test_iconbar_icon_width_clamp();
	test_tab_width_and_padding_clamp();
	test_slit_layer_fallback_to_int();
	test_setup_files();

	cleanup();
	printf("All config tests passed.\n");
	return 0;
}
