# Test infrastructure for fluxland
# Each test is a standalone executable that returns 0 on success.

test_inc = include_directories('../src')

# --- test_config: config parser tests ---
test_config = executable(
  'test_config',
  files('test_config.c', '../src/config.c', '../src/rcparser.c'),
  include_directories: test_inc,
  dependencies: [],
  install: false,
)
test('config', test_config)

# --- test_input_config: session.input.* applied to libinput devices ---
# libinput is faked by the test itself, so only its headers are used.
test_input_config = executable(
  'test_input_config',
  files('test_input_config.c', '../src/input_config.c'),
  include_directories: test_inc,
  dependencies: [input.partial_dependency(compile_args: true)],
  link_args: ['-lm'],
  install: false,
)
test('input_config', test_input_config)

# --- test_output_config: session.output.* -> wlr_output_state ---
test_output_config = executable(
  'test_output_config',
  files('test_output_config.c', '../src/output_config.c'),
  include_directories: test_inc,
  dependencies: [wlroots, wayland_server],
  install: false,
)
test('output_config', test_output_config)

# --- test_session_env: XDG_CURRENT_DESKTOP, activation environment ---
test_session_env = executable(
  'test_session_env',
  files('test_session_env.c', '../src/session_env.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('session_env', test_session_env)

# --- test_run_dialog: run dialog completion and history ---
test_run_dialog = executable(
  'test_run_dialog',
  files('test_run_dialog.c', '../src/run_dialog.c'),
  include_directories: test_inc,
  install: false,
)
test('run_dialog', test_run_dialog)

# --- test_tray_grant: windows that may take the focus after a tray click ---
test_tray_grant = executable(
  'test_tray_grant',
  files('test_tray_grant.c', '../src/tray_grant.c'),
  include_directories: test_inc,
  install: false,
)
test('tray_grant', test_tray_grant)

# --- test_icon: iconbar icons (theme / desktop file lookup, client pixels) ---
test_icon = executable(
  'test_icon',
  files('test_icon.c', '../src/icon.c'),
  include_directories: test_inc,
  dependencies: [wlroots, pangocairo, libdrm],
  install: false,
)
test('icon', test_icon)

# --- test_keybind: keybinding parser tests ---
test_keybind = executable(
  'test_keybind',
  files('test_keybind.c', '../src/keybind.c', '../src/command.c',
    '../src/client_pattern.c',
    '../src/regex_guard.c'),
  include_directories: test_inc,
  dependencies: [wayland_server, wlroots, xkbcommon, server_protos,
    pangocairo],
  install: false,
)
test('keybind', test_keybind)

# --- test_command: command language + client patterns ---
test_command = executable(
  'test_command',
  files('test_command.c', '../src/command.c', '../src/client_pattern.c',
    '../src/regex_guard.c',
    '../src/keybind.c'),
  include_directories: test_inc,
  dependencies: [wayland_server, wlroots, xkbcommon, server_protos,
    pangocairo],
  install: false,
)
test('command', test_command)

# --- test_style: style parser tests ---
test_style = executable(
  'test_style',
  files('test_style.c', '../src/style.c', '../src/rcparser.c'),
  include_directories: test_inc,
  dependencies: [],
  install: false,
)
test('style', test_style)

# --- test_rules: window rules parser tests ---
test_rules = executable(
  'test_rules',
  files('test_rules.c', '../src/rules.c', '../src/rules_parse.c',
    '../src/fbcompat.c',
    '../src/client_pattern.c', '../src/regex_guard.c'),
  include_directories: test_inc,
  dependencies: [server_protos, wayland_server, wlroots, xkbcommon, pangocairo, libdrm],
  install: false,
)
test('rules', test_rules)

# --- test_placement: placement logic and edge-snapping tests ---
# placement.c is #included directly in the test to allow stubbing wlroots deps.
test_placement = executable(
  'test_placement',
  files('test_placement.c'),
  include_directories: test_inc,
  dependencies: [wlroots, math],
  install: false,
)
test('placement', test_placement)

# --- test_menu: menu parser tests ---
test_menu = executable(
  'test_menu',
  files('test_menu.c', '../src/menu.c', '../src/menu_parse.c', '../src/menu_render.c', '../src/pixel_buffer.c', '../src/perf.c'),
  include_directories: test_inc,
  dependencies: [server_protos, wayland_server, wlroots, xkbcommon, pangocairo, libdrm],
  install: false,
)
test('menu', test_menu)

# --- test_animation: animation system tests ---
# animation.c is #included directly in the test to allow stubbing wlroots deps.
# Needs wlroots in include path so animation.c's #include <wlr/util/log.h> resolves
# (the header guard WLR_UTIL_LOG_H blocks it from being processed).
test_animation = executable(
  'test_animation',
  files('test_animation.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('animation', test_animation)

# --- test_tabgroup: tab group state machine tests ---
# tabgroup.c is #included directly in the test to allow stubbing wlroots deps.
test_tabgroup = executable(
  'test_tabgroup',
  files('test_tabgroup.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('tabgroup', test_tabgroup)

# --- test_workspace: workspace management logic tests ---
# workspace.c is #included directly in the test to allow stubbing wlroots deps.
test_workspace = executable(
  'test_workspace',
  files('test_workspace.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('workspace', test_workspace)

# --- test_view_logic: view pure logic function tests ---
# view.c is #included directly in the test to allow stubbing wlroots deps.
test_view_logic = executable(
  'test_view_logic',
  files('test_view_logic.c', '../src/tray_grant.c'),
  include_directories: test_inc,
  dependencies: [wlroots, math, pangocairo],
  install: false,
)
test('view_logic', test_view_logic)

# --- test_ipc: IPC command dispatch and subscription tests ---
test_ipc = executable(
  'test_ipc',
  files('test_ipc.c', '../src/ipc_commands.c', '../src/ipc_json.c', '../src/ipc.c',
    '../src/perf.c',
    '../src/command.c', '../src/client_pattern.c',
    '../src/regex_guard.c', '../src/keybind.c'),
  include_directories: test_inc,
  dependencies: [server_protos, wayland_server, wlroots, xkbcommon, pangocairo, libdrm],
  # The test stubs a few libwayland calls; with a static libwayland
  # (built from subprojects/) its definitions must win, as they do
  # against the shared library.
  link_args: cc.get_supported_link_arguments('-Wl,--allow-multiple-definition'),
  install: false,
)
test('ipc', test_ipc)

# --- test_focus_nav: focus navigation state machine tests ---
test_focus_nav = executable(
  'test_focus_nav',
  files('test_focus_nav.c', '../src/focus_nav.c'),
  include_directories: test_inc,
  dependencies: [server_protos, wayland_server, wlroots, xkbcommon, pangocairo, libdrm],
  install: false,
)
test('focus_nav', test_focus_nav)

# --- test_atspi_bridge: AT-SPI accessibility bridge tests ---
test_atspi_bridge = executable(
  'test_atspi_bridge',
  files('test_atspi_bridge.c', '../src/atspi_bridge.c'),
  # The test checks the no-op stubs, whatever the atspi option says
  c_args: ['-UWM_HAS_ATSPI'],
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('atspi_bridge', test_atspi_bridge)

# --- test_validate: config validation tests ---
test_validate = executable(
  'test_validate',
  files('test_validate.c', '../src/validate.c', '../src/rcparser.c',
    '../src/config.c', '../src/rules_parse.c', '../src/client_pattern.c',
    '../src/fbcompat.c', '../src/regex_guard.c', '../src/keybind.c',
    '../src/mousebind.c', '../src/command.c', '../src/menu_parse.c'),
  c_args: ['-DFLUXLAND_FIXTURES="' + meson.current_source_dir() / 'fixtures' + '"'],
  include_directories: test_inc,
  dependencies: [wayland_server, wlroots, server_protos, pangocairo,
    xkbcommon],
  install: false,
)
test('validate', test_validate)

# --- test_session_lock_logic: session lock unit tests ---
# session_lock.c is #included directly in the test to allow stubbing wlroots deps.
test_session_lock_logic = executable(
  'test_session_lock_logic',
  files('test_session_lock_logic.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('session_lock_logic', test_session_lock_logic)

# --- test_autostart: autostart module tests ---
test_autostart = executable(
  'test_autostart',
  files('test_autostart.c', '../src/autostart.c', '../src/import.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('autostart', test_autostart)

# --- test_mousebind: mouse binding parser tests ---
test_mousebind = executable(
  'test_mousebind',
  files('test_mousebind.c', '../src/mousebind.c', '../src/keybind.c',
    '../src/command.c', '../src/client_pattern.c',
    '../src/regex_guard.c'),
  include_directories: test_inc,
  dependencies: [wayland_server, wlroots, xkbcommon, server_protos,
    pangocairo],
  install: false,
)
test('mousebind', test_mousebind)

# --- test_toolbar_layout: toolbar layout and parsing tests ---
# toolbar.c is #included directly in the test to allow stubbing wlroots/cairo deps.
test_toolbar_layout = executable(
  'test_toolbar_layout',
  files('test_toolbar_layout.c'),
  include_directories: test_inc,
  dependencies: [wlroots, pangocairo, libdrm],
  install: false,
)
test('toolbar_layout', test_toolbar_layout)

# --- test_slit: slit dockapp container tests ---
# slit.c is #included directly in the test to allow stubbing wlroots/XWayland deps.
test_slit = executable(
  'test_slit',
  files('test_slit.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('slit', test_slit)

# --- test_keyboard: keyboard action dispatch and condition evaluation tests ---
# keyboard.c is #included directly in the test to allow stubbing wlroots/wayland deps.
test_keyboard = executable(
  'test_keyboard',
  files('test_keyboard.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('keyboard', test_keyboard)

# --- test_xwayland_logic: XWayland classification, slit docking, and geometry tests ---
# xwayland.c is #included directly in the test to allow stubbing wlroots/XWayland deps.
test_xwayland_logic = executable(
  'test_xwayland_logic',
  files('test_xwayland_logic.c'),
  include_directories: test_inc,
  dependencies: [wlroots, pangocairo],
  install: false,
)
test('xwayland_logic', test_xwayland_logic)

# --- test_snap_picker: layout picker geometry and hit-testing ---
test_snap_picker = executable(
  'test_snap_picker',
  files('test_snap_picker.c', '../src/snap_picker.c'),
  include_directories: test_inc,
  dependencies: [wayland_server, wlroots, server_protos, pangocairo, math],
  install: false,
)
test('snap_picker', test_snap_picker)

# --- test_pseudo_transparency: what of the desktop is under a window ---
test_pseudo_transparency = executable(
  'test_pseudo_transparency',
  files('test_pseudo_transparency.c', '../src/pseudo_transparency.c'),
  include_directories: test_inc,
  dependencies: [wayland_server, wlroots, server_protos, pangocairo, math],
  install: false,
)
test('pseudo_transparency', test_pseudo_transparency)

# --- test_wallpaper: which wallpapers are drawn, and how often ---
test_wallpaper = executable(
  'test_wallpaper',
  files('test_wallpaper.c', '../src/wallpaper.c'),
  include_directories: test_inc,
  dependencies: [wayland_server, wlroots, server_protos, pangocairo, math],
  install: false,
)
test('wallpaper', test_wallpaper)

# --- test_xwayland_shape: what an X Shape leaves of a window ---
if have_xwayland
  test_xwayland_shape = executable(
    'test_xwayland_shape',
    files('test_xwayland_shape.c', '../src/xwayland_shape.c'),
    include_directories: test_inc,
    dependencies: [wayland_server, wlroots, server_protos, pangocairo, math,
      xcb, xcb_shape],
    install: false,
  )
  test('xwayland_shape', test_xwayland_shape)
endif

# --- test_cursor_snap: cursor snap zone detection and geometry tests ---
# cursor.c is #included directly in the test to allow stubbing wlroots/cairo deps.
test_cursor_snap = executable(
  'test_cursor_snap',
  files('test_cursor_snap.c'),
  include_directories: test_inc,
  dependencies: [wlroots, pangocairo, libdrm, math],
  install: false,
)
test('cursor_snap', test_cursor_snap)

# --- test_menu_interaction: menu interaction logic tests ---
# menu.c is #included directly in the test to allow stubbing wlroots/cairo/pango deps.
test_menu_interaction = executable(
  'test_menu_interaction',
  files('test_menu_interaction.c'),
  include_directories: test_inc,
  dependencies: [wlroots, xkbcommon, pangocairo, libdrm],
  install: false,
)
test('menu_interaction', test_menu_interaction)

# --- test_decoration_logic: decoration hit-testing and layout tests ---
# decoration.c is #included directly in the test to allow stubbing wlroots/cairo deps.
test_decoration_logic = executable(
  'test_decoration_logic',
  files('test_decoration_logic.c'),
  include_directories: test_inc,
  dependencies: [wlroots, pangocairo, libdrm, math],
  install: false,
)
test('decoration_logic', test_decoration_logic)

# --- test_foreign_toplevel: foreign toplevel management unit tests ---
# foreign_toplevel.c is #included directly in the test to allow stubbing wlroots deps.
test_foreign_toplevel = executable(
  'test_foreign_toplevel',
  files('test_foreign_toplevel.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('foreign_toplevel', test_foreign_toplevel)

# --- test_ipc_server: IPC server transport layer tests ---
# ipc.c is #included directly in the test to allow stubbing wlroots/wayland deps.
test_ipc_server = executable(
  'test_ipc_server',
  files('test_ipc_server.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('ipc_server', test_ipc_server)

# --- test_server: server init, reconfigure, and lifecycle tests ---
# server.c is #included directly in the test to allow stubbing wlroots/wayland deps.
test_server = executable(
  'test_server',
  files('test_server.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('server', test_server)

# --- test_systray: system tray layout, hit-testing, and icon management tests ---
# systray.c is #included directly in the test to allow stubbing wlroots/cairo deps.
# Requires libsystemd (or libelogind) for sd-bus type definitions and vtable macros.
if have_systray
  test_systray = executable(
    'test_systray',
    files('test_systray.c', '../src/tray_grant.c'),
    include_directories: test_inc,
    dependencies: [wlroots, pangocairo, libdrm, sdbus_dep],
    c_args: ['-Wno-unused-parameter'],
    install: false,
  )
  test('systray', test_systray)

  # systray_menu.c is #included, with the menu and server stood in for.
  test_systray_menu = executable(
    'test_systray_menu',
    files('test_systray_menu.c'),
    include_directories: test_inc,
    dependencies: [wlroots, wayland_server, sdbus_dep],
    c_args: ['-Wno-unused-parameter'],
    install: false,
  )
  test('systray_menu', test_systray_menu)
endif

# --- test_main: main.c entry point integration tests ---
# Invokes the fluxland binary with various CLI flags and checks output/exit codes.
test_main_env = environment()
test_main_env.set('FLUXLAND_BIN', fluxland_exe.full_path())
# Not the desktop's session bus: a compositor started by a test would take
# the StatusNotifierWatcher name from the running one, and lose it for good
test_main_env.set('DBUS_SESSION_BUS_ADDRESS', 'unix:path=/nonexistent/fluxland-test-bus')
test_main = executable(
  'test_main',
  files('test_main.c'),
  install: false,
)
test('main', test_main, env: test_main_env, depends: fluxland_exe, timeout: 30)

# --- compat: Fluxbox parity, every name Fluxbox knows through --check-config
# (tests/compat.py; --markdown makes docs/COMPATIBILITY.md) ---
python3 = find_program('python3', required: false)
if python3.found()
  test('compat', python3,
    args: [files('compat.py'), fluxland_exe],
    depends: fluxland_exe, timeout: 60)
endif

# --- test_output: output utility function tests ---
# output.c is #included directly in the test to allow stubbing wlroots deps.
test_output_exe = executable(
  'test_output',
  files('test_output.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('output', test_output_exe)

# --- test_output_mgmt: output management tests ---
# output_management.c is #included directly in the test to allow stubbing wlroots deps.
test_output_mgmt = executable(
  'test_output_mgmt',
  files('test_output_mgmt.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('output_mgmt', test_output_mgmt)

# --- test_protocols: protocol handler unit tests ---
# protocols.c is #included directly in the test to allow stubbing wlroots deps.
test_protocols = executable(
  'test_protocols',
  files('test_protocols.c'),
  include_directories: test_inc,
  dependencies: [wlroots, pangocairo],
  install: false,
)
test('protocols', test_protocols)

# --- test_integration: headless compositor startup test ---
wayland_client = dependency('wayland-client', required: false)
if wayland_client.found()
  test_integration = executable(
    'test_integration',
    files('test_integration.c'),
    include_directories: test_inc,
    dependencies: [wayland_client],
    install: false,
  )
  test('integration', test_integration, env: test_main_env, depends: fluxland_exe, timeout: 30, suite: 'integration')

  # --- XDG shell client protocol (client-side header for tests) ---
  wl_protocol_dir = wayland_protos.get_variable('pkgdatadir')
  wayland_scanner = find_program('wayland-scanner')

  xdg_shell_xml = wl_protocol_dir / 'stable/xdg-shell/xdg-shell.xml'
  xdg_shell_client_h = custom_target(
    'xdg-shell-client-protocol.h',
    input: xdg_shell_xml,
    output: 'xdg-shell-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  xdg_shell_code = custom_target(
    'xdg-shell-protocol.c',
    input: xdg_shell_xml,
    output: 'xdg-shell-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )

  # --- Layer shell client protocol (wlroots, local XML) ---
  layer_shell_xml = meson.project_source_root() / 'protocols/wlr-layer-shell-unstable-v1.xml'
  layer_shell_client_h = custom_target(
    'wlr-layer-shell-unstable-v1-client-protocol.h',
    input: layer_shell_xml,
    output: 'wlr-layer-shell-unstable-v1-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  layer_shell_code = custom_target(
    'wlr-layer-shell-unstable-v1-protocol.c',
    input: layer_shell_xml,
    output: 'wlr-layer-shell-unstable-v1-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )

  # --- Session lock client protocol ---
  session_lock_xml = wl_protocol_dir / 'staging/ext-session-lock/ext-session-lock-v1.xml'
  session_lock_client_h = custom_target(
    'ext-session-lock-v1-client-protocol.h',
    input: session_lock_xml,
    output: 'ext-session-lock-v1-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  session_lock_code = custom_target(
    'ext-session-lock-v1-protocol.c',
    input: session_lock_xml,
    output: 'ext-session-lock-v1-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )

  # --- Idle inhibit client protocol ---
  idle_inhibit_xml = wl_protocol_dir / 'unstable/idle-inhibit/idle-inhibit-unstable-v1.xml'
  idle_inhibit_client_h = custom_target(
    'idle-inhibit-unstable-v1-client-protocol.h',
    input: idle_inhibit_xml,
    output: 'idle-inhibit-unstable-v1-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  idle_inhibit_code = custom_target(
    'idle-inhibit-unstable-v1-protocol.c',
    input: idle_inhibit_xml,
    output: 'idle-inhibit-unstable-v1-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )

  # --- Idle notify client protocol ---
  idle_notify_xml = wl_protocol_dir / 'staging/ext-idle-notify/ext-idle-notify-v1.xml'
  idle_notify_client_h = custom_target(
    'ext-idle-notify-v1-client-protocol.h',
    input: idle_notify_xml,
    output: 'ext-idle-notify-v1-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  idle_notify_code = custom_target(
    'ext-idle-notify-v1-protocol.c',
    input: idle_notify_xml,
    output: 'ext-idle-notify-v1-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )

  # --- Foreign toplevel list client protocol ---
  foreign_toplevel_list_xml = wl_protocol_dir / 'staging/ext-foreign-toplevel-list/ext-foreign-toplevel-list-v1.xml'
  foreign_toplevel_list_client_h = custom_target(
    'ext-foreign-toplevel-list-v1-client-protocol.h',
    input: foreign_toplevel_list_xml,
    output: 'ext-foreign-toplevel-list-v1-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  foreign_toplevel_list_code = custom_target(
    'ext-foreign-toplevel-list-v1-protocol.c',
    input: foreign_toplevel_list_xml,
    output: 'ext-foreign-toplevel-list-v1-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )

  # ext-image-copy-capture, ext-image-capture-source, ext-workspace client
  # protocols
  image_capture_client = []
  foreach name : ['ext-image-capture-source', 'ext-image-copy-capture',
      'ext-workspace']
    xml = wl_protocol_dir / 'staging' / name / (name + '-v1.xml')
    image_capture_client += custom_target(name + '-v1-client-protocol.h',
      input: xml, output: name + '-v1-client-protocol.h',
      command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
    image_capture_client += custom_target(name + '-v1-protocol.c',
      input: xml, output: name + '-v1-protocol.c',
      command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])
  endforeach

  # --- Integration test harness library ---
  integration_inc = include_directories('integration')
  harness_lib = static_library(
    'test_harness',
    files('integration/harness.c'),
    xdg_shell_client_h,
    xdg_shell_code,
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client],
    install: false,
  )

  harness_dep = declare_dependency(
    link_with: harness_lib,
    sources: [xdg_shell_client_h],
    include_directories: [integration_inc],
  )

  # --- test_xdg_shell: XDG shell protocol tests ---
  test_xdg_shell = executable(
    'test_xdg_shell',
    files('test_xdg_shell.c'),
    xdg_shell_client_h,
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client, harness_dep],
    install: false,
  )
  test('xdg_shell', test_xdg_shell, env: test_main_env, depends: fluxland_exe, timeout: 30, suite: 'integration')

  # --- test_keymap_startup: session.xkb.* from the start ---
  test_keymap_startup = executable(
    'test_keymap_startup',
    files('test_keymap_startup.c'),
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client, harness_dep],
    install: false,
  )
  test('keymap_startup', test_keymap_startup, env: test_main_env, depends: fluxland_exe, timeout: 30, suite: 'integration')

  # --- fifo-v1 and commit-timing-v1 client protocols (for test_frame_pacing) ---
  fifo_xml = wl_protocol_dir / 'staging/fifo/fifo-v1.xml'
  commit_timing_xml = wl_protocol_dir / 'staging/commit-timing/commit-timing-v1.xml'
  fifo_client_h = custom_target(
    'fifo-v1-client-protocol.h',
    input: fifo_xml,
    output: 'fifo-v1-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  fifo_code = custom_target(
    'fifo-v1-client-protocol.c',
    input: fifo_xml,
    output: 'fifo-v1-client-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )
  commit_timing_client_h = custom_target(
    'commit-timing-v1-client-protocol.h',
    input: commit_timing_xml,
    output: 'commit-timing-v1-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  commit_timing_code = custom_target(
    'commit-timing-v1-client-protocol.c',
    input: commit_timing_xml,
    output: 'commit-timing-v1-client-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )

  # --- test_frame_pacing: fifo and commit timing against the compositor ---
  test_frame_pacing = executable(
    'test_frame_pacing',
    files('test_frame_pacing.c'),
    xdg_shell_client_h,
    fifo_client_h,
    fifo_code,
    commit_timing_client_h,
    commit_timing_code,
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client, harness_dep],
    install: false,
  )
  test('frame_pacing', test_frame_pacing, env: test_main_env, depends: fluxland_exe, timeout: 60, suite: 'integration')

  # --- test_multi_client: multi-client integration tests ---
  test_multi_client = executable(
    'test_multi_client',
    files('test_multi_client.c'),
    xdg_shell_client_h,
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client, harness_dep],
    install: false,
  )
  test('multi_client', test_multi_client, env: test_main_env, depends: fluxland_exe, timeout: 30, suite: 'integration')

  # --- test_layer_shell: layer shell protocol tests ---
  test_layer_shell = executable(
    'test_layer_shell',
    files('test_layer_shell.c'),
    layer_shell_client_h,
    layer_shell_code,
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client, harness_dep],
    c_args: ['-Wno-unused-parameter'],
    install: false,
  )
  test('layer_shell', test_layer_shell, env: test_main_env, depends: fluxland_exe, timeout: 10, suite: 'integration')

  # --- test_session_lock: session lock protocol tests ---
  test_session_lock = executable('test_session_lock',
    files('test_session_lock.c'),
    session_lock_client_h, session_lock_code,
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client, harness_dep],
    c_args: ['-Wno-unused-parameter'],
    install: false,
  )
  test('session_lock', test_session_lock, env: test_main_env, depends: fluxland_exe, timeout: 10, suite: 'integration')

  # --- test_idle: idle inhibit protocol tests ---
  test_idle = executable('test_idle',
    files('test_idle.c'),
    idle_inhibit_client_h, idle_inhibit_code,
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client, harness_dep],
    c_args: ['-Wno-unused-parameter'],
    install: false,
  )
  test('idle', test_idle, env: test_main_env, depends: fluxland_exe, timeout: 10, suite: 'integration')

  # --- test_image_capture: ext-image-copy-capture of an output ---
  test_image_capture = executable('test_image_capture',
    files('test_image_capture.c'),
    image_capture_client, foreign_toplevel_list_code,
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client, harness_dep],
    install: false,
  )
  test('image_capture', test_image_capture, env: test_main_env, depends: fluxland_exe, timeout: 20, suite: 'integration')

  # --- test_ext_workspace: workspaces for panels (ext-workspace-v1) ---
  test_ext_workspace = executable('test_ext_workspace',
    files('test_ext_workspace.c'),
    image_capture_client, foreign_toplevel_list_code,
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client, harness_dep],
    install: false,
  )
  test('ext_workspace', test_ext_workspace, env: test_main_env, depends: fluxland_exe, timeout: 20, suite: 'integration')

  # --- test_wheel_bindings: the wheel as Fluxbox's buttons 4 and 5 ---
  virtual_pointer_xml = meson.project_source_root() / 'protocols/wlr-virtual-pointer-unstable-v1.xml'
  virtual_pointer_client = [
    custom_target('wlr-virtual-pointer-unstable-v1-client-protocol.h',
      input: virtual_pointer_xml,
      output: 'wlr-virtual-pointer-unstable-v1-client-protocol.h',
      command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@']),
    custom_target('wlr-virtual-pointer-unstable-v1-protocol.c',
      input: virtual_pointer_xml,
      output: 'wlr-virtual-pointer-unstable-v1-protocol.c',
      command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@']),
  ]
  test_wheel_bindings = executable('test_wheel_bindings',
    files('test_wheel_bindings.c'),
    image_capture_client, foreign_toplevel_list_code, virtual_pointer_client,
    include_directories: [test_inc, integration_inc],
    dependencies: [wayland_client, harness_dep],
    install: false,
  )
  test('wheel_bindings', test_wheel_bindings, env: test_main_env, depends: fluxland_exe, timeout: 20, suite: 'integration')

  # --- fluxland-test-pointer: a virtual pointer holding buttons across
  # moves, for the UI tests (wlrctl only clicks) ---
  executable('fluxland-test-pointer',
    files('ui/tools/test_pointer.c'),
    virtual_pointer_client,
    dependencies: [wayland_client],
    install: false,
  )

  # --- fluxland-test-xshape: an X11 window with a Shape (Wine's focus
  # overlays are rings), for the UI tests of XWayland shapes and stacking ---
  if have_xwayland
    executable('fluxland-test-xshape',
      files('ui/tools/xshape_client.c'),
      dependencies: [xcb, xcb_shape],
      install: false,
    )
  endif
endif

# --- Visual regression tests (decoration rendering) ---
visual_inc = include_directories('visual')
image_compare_lib = static_library(
  'image_compare',
  files('visual/image_compare.c'),
  include_directories: [test_inc, visual_inc],
  dependencies: [pangocairo, math],
  install: false,
)

image_compare_dep = declare_dependency(
  link_with: image_compare_lib,
  include_directories: [visual_inc],
)

test_deco_deps = [wlroots, pangocairo, math, image_compare_dep]
if have_pixbuf
  test_deco_deps += [pixbuf_dep]
endif
test_decorations = executable(
  'test_decorations',
  files('visual/test_decorations.c', '../src/render.c', '../src/style.c',
        '../src/rcparser.c', '../src/perf.c'),
  include_directories: [test_inc, visual_inc],
  dependencies: test_deco_deps,
  install: false,
)
test('decorations', test_decorations, timeout: 30)

# --- test_input: input device management tests ---
# input.c is #included directly in the test to allow stubbing wlroots deps.
test_input = executable(
  'test_input',
  files('test_input.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('input', test_input)

# --- test_text_input: text input v3 protocol tests ---
# text_input.c is #included directly in the test to allow stubbing wlroots deps.
test_text_input = executable(
  'test_text_input',
  files('test_text_input.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('text_input', test_text_input)

# --- test_tablet: tablet device support tests ---
# tablet.c is #included directly in the test to allow stubbing wlroots deps.
test_tablet = executable(
  'test_tablet',
  files('test_tablet.c'),
  include_directories: test_inc,
  dependencies: [wlroots, math],
  install: false,
)
test('tablet', test_tablet)

# --- test_render: text rendering and Pango/Cairo tests ---
test_render_deps = [wlroots, pangocairo, libdrm, math]
if have_pixbuf
  test_render_deps += [pixbuf_dep]
endif
test_render = executable(
  'test_render',
  files('test_render.c'),
  include_directories: test_inc,
  dependencies: test_render_deps,
  install: false,
)
test('render', test_render)

# --- test_import: fluxland --import-fluxbox ---
test_import = executable(
  'test_import',
  files('test_import.c', '../src/import.c'),
  include_directories: test_inc,
  install: false,
)
test('import', test_import)

# --- test_rcparser: RC config file parser tests ---
test_rcparser = executable(
  'test_rcparser',
  files('test_rcparser.c'),
  include_directories: test_inc,
  dependencies: [],
  install: false,
)
test('rcparser', test_rcparser)

# --- test_util: utility function tests ---
# util.c includes <wlr/util/log.h> — needs wlroots in include path even though guarded.
test_util = executable(
  'test_util',
  files('test_util.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('util', test_util)

# --- test_screencopy: screen capture protocol tests ---
# screencopy.c is #included directly in the test to allow stubbing wlroots deps.
test_screencopy = executable(
  'test_screencopy',
  files('test_screencopy.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('screencopy', test_screencopy)

# --- test_drm_lease: DRM lease protocol tests ---
# drm_lease.c is #included directly in the test to allow stubbing wlroots deps.
test_drm_lease = executable(
  'test_drm_lease',
  files('test_drm_lease.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('drm_lease', test_drm_lease)

# --- test_gamma_control: gamma control protocol tests ---
# gamma_control.c is #included directly in the test to allow stubbing wlroots deps.
test_gamma_control = executable(
  'test_gamma_control',
  files('test_gamma_control.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('gamma_control', test_gamma_control)

# --- test_transient_seat: transient seat protocol tests ---
# transient_seat.c is #included directly in the test to allow stubbing wlroots deps.
test_transient_seat = executable(
  'test_transient_seat',
  files('test_transient_seat.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('transient_seat', test_transient_seat)

# --- test_small_protocols: fractional_scale, presentation, viewporter, drm_syncobj tests ---
test_small_protocols = executable(
  'test_small_protocols',
  files('test_small_protocols.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('small_protocols', test_small_protocols)

# --- test_perf: performance profiling infrastructure tests ---
# perf.c is #included directly in the test with WM_PERF_ENABLE defined.
test_perf = executable(
  'test_perf',
  files('test_perf.c'),
  include_directories: test_inc,
  dependencies: [wlroots],
  install: false,
)
test('perf', test_perf)

# --- test_gesture: touchpad gesture state machine tests ---
test_gesture = executable(
  'test_gesture',
  files('test_gesture.c'),
  include_directories: test_inc,
  dependencies: [server_protos, wayland_server, wlroots, xkbcommon, pangocairo, libdrm],
  install: false,
)
test('gesture', test_gesture)

# --- Fuzz targets (requires -fsanitize=fuzzer support) ---
subdir('fuzz')

# --- test_eis: input emulation of X11 programs (an EIS server for XWayland) ---
# eis.c is #included, with the server, config and menus stood in for.
if have_eis
  test_eis = executable(
    'test_eis',
    files('test_eis.c'),
    include_directories: test_inc,
    dependencies: [wlroots, wayland_server, libeis_dep, xcb],
    c_args: ['-Wno-unused-parameter'],
    install: false,
  )
  test('eis', test_eis)
endif
