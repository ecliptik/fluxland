project(
  'fluxland',
  'c',
  version: '2.2.1',
  license: 'MIT',
  meson_version: '>=1.3.0',
  default_options: [
    'c_std=c17',
    'warning_level=3',
    # Libraries built from subprojects/ (wlroots, and on older
    # distributions its newer dependencies) are linked in statically,
    # so nothing next to the system copies gets installed.
    'wayland:default_library=static',
    'wayland:documentation=false',
    'wayland:tests=false',
    'pixman:default_library=static',
    'pixman:tests=disabled',
    'libdrm:default_library=static',
    'libdisplay-info:default_library=static',
    'libliftoff:default_library=static',
    'libxkbcommon:default_library=static',
    'libxkbcommon:enable-tools=false',
    'libxkbcommon:enable-docs=false',
    'libxkbcommon:enable-wayland=false',
    'libxkbcommon:enable-bash-completion=false',
    # Compose tables are the system's, whatever the prefix
    'libxkbcommon:x-locale-root=/usr/share/X11/locale',
    'libdrm:tests=false',
    'libdrm:man-pages=disabled',
    'libdrm:valgrind=disabled',
    'libdrm:cairo-tests=disabled',
    'wayland-protocols:tests=false',
  ],
)

add_project_arguments(
  ['-DWLR_USE_UNSTABLE'],
  language: 'c',
)

cc = meson.get_compiler('c')

add_project_arguments(cc.get_supported_arguments([
  '-Wundef',
  '-Wmissing-include-dirs',
  '-Wold-style-definition',
  '-Wpointer-arith',
  '-Winit-self',
  '-Wstrict-prototypes',
  '-Wimplicit-fallthrough=2',
  '-Wendif-labels',
  '-Wstrict-aliasing=2',
  '-Woverflow',
  '-Wshadow',
  '-Wno-unused-parameter',
  # Security hardening
  '-fstack-protector-strong',
  '-fstack-clash-protection',
  '-Wformat',
  '-Wformat-security',
]), language: 'c')

# For the programs only: the tests #include sources, and stand in for the
# functions of others without their headers
program_args = cc.get_supported_arguments(['-Wmissing-prototypes'])

# Security hardening: FORTIFY_SOURCE requires optimization
if get_option('buildtype') != 'debug'
  add_project_arguments(cc.get_supported_arguments([
    '-D_FORTIFY_SOURCE=2',
  ]), language: 'c')
endif

add_project_link_arguments(cc.get_supported_link_arguments([
  '-Wl,-z,relro',
  '-Wl,-z,now',
]), language: 'c')

version = '"@0@"'.format(meson.project_version())
git = find_program('git', native: true, required: false)
if git.found()
  git_commit = run_command([git, 'describe', '--dirty'], check: false)
  if git_commit.returncode() == 0
    version = '"@0@"'.format(git_commit.stdout().strip())
  endif
endif
add_project_arguments('-DFLUXLAND_VERSION=@0@'.format(version), language: 'c')
add_project_arguments('-DFLUXLAND_DATADIR="@0@"'.format(
  get_option('prefix') / get_option('datadir') / 'fluxland'), language: 'c')

# --- Gettext / i18n ---

intl_dep = dependency('intl', required: false)
have_gettext = intl_dep.found() or cc.has_function('gettext', prefix: '#include <libintl.h>')
if have_gettext
  add_project_arguments('-DHAVE_GETTEXT', language: 'c')
  localedir = get_option('prefix') / get_option('localedir')
  add_project_arguments('-DLOCALEDIR="@0@"'.format(localedir), language: 'c')
endif

# --- Gettext catalog generation ---

if have_gettext
  subdir('po')
endif

# --- Core dependencies ---

# wlroots changes its API every release, so fluxland targets one series.
# A system wlroots 0.20 is used when present; otherwise the pinned
# subproject (subprojects/wlroots.wrap) is built and linked statically.
# wlroots' pixman renderer needs a newer pixman than its top-level check
# (and than Debian 13 has); resolve it first so the fallback is used.
# The same libwayland as wlroots (built from subprojects/ where the
# system's is older than wlroots 0.20 needs)
wayland_server = dependency('wayland-server', version: '>=1.24.0',
  fallback: 'wayland', default_options: ['tests=false', 'documentation=false'])
pixman = dependency('pixman-1', version: '>=0.46.0',
  fallback: ['pixman', 'idep_pixman'])
# Protocol XML for fluxland's own protocol code and tests: the same
# wayland-protocols wlroots builds against (a direct subproject when the
# system one is too old, so its files may be used here)
wayland_protos = dependency('wayland-protocols', version: '>=1.47',
  fallback: 'wayland-protocols')
wlroots = dependency(
  'wlroots-0.20',
  version: ['>=0.20.0', '<0.21.0'],
  fallback: ['wlroots', 'wlroots'],
  default_options: [
    'default_library=static',
    'examples=false',
    'renderers=gles2',
    'xwayland=enabled',
    # Required, not left to what's found: without the DRM backend (it
    # needs hwdata, libdisplay-info...) fluxland can't run on hardware
    'backends=drm,libinput',
  ],
)

xkbcommon = dependency('xkbcommon')
input = dependency('libinput', version: '>=1.14')
pangocairo = dependency('pangocairo')
libdrm = dependency('libdrm')
math = cc.find_library('m')

# --- Optional dependencies ---

xwayland_opt = get_option('xwayland')
have_xwayland = false
if not xwayland_opt.disabled()
  # Check that wlroots was built with xwayland support
  have_xwayland = wlroots.get_variable(
    pkgconfig: 'have_xwayland', internal: 'have_xwayland',
    default_value: 'false') == 'true'
  if not have_xwayland and xwayland_opt.enabled()
    error('XWayland support requested but wlroots was not built with xwayland')
  endif
endif

if have_xwayland
  xcb = dependency('xcb')
  xcb_ewmh = dependency('xcb-ewmh')
  xcb_icccm = dependency('xcb-icccm')
  xcb_shape = dependency('xcb-shape')
  add_project_arguments('-DWM_HAS_XWAYLAND', language: 'c')
endif

# Input emulation for X11 programs: an EIS server for XWayland (libei)
libeis_dep = dependency('libeis-1.0', required: get_option('libei'))
have_eis = have_xwayland and libeis_dep.found() and cc.has_function(
  'eis_backend_socket_get_client_pid', dependencies: libeis_dep)
if get_option('libei').enabled() and not have_eis
  error('libei support requested but XWayland or libeis (1.0+) is missing')
endif
if have_eis
  add_project_arguments('-DWM_HAS_EIS', language: 'c')
endif

# System tray (StatusNotifierItem via sd-bus)
sdbus_dep = dependency('libsystemd', required: false)
if not sdbus_dep.found()
  sdbus_dep = dependency('libelogind', required: false)
endif
have_systray = sdbus_dep.found()
if have_systray
  add_project_arguments('-DWM_HAS_SYSTRAY', language: 'c')
endif

# AT-SPI accessibility bridge (optional, uses sd-bus)
have_atspi = false
if get_option('atspi')
  if sdbus_dep.found()
    have_atspi = true
    add_project_arguments('-DWM_HAS_ATSPI', language: 'c')
  else
    error('AT-SPI bridge requested but no sd-bus library found')
  endif
endif

# PipeWire screen recording

# GdkPixbuf for XPM/JPEG/BMP style pixmap support
pixbuf_opt = get_option('pixbuf')
pixbuf_dep = dependency('gdk-pixbuf-2.0', version: '>=2.36.0', required: pixbuf_opt)
have_pixbuf = pixbuf_dep.found()
if have_pixbuf
  add_project_arguments('-DWM_HAS_PIXBUF', language: 'c')
endif

conf_data = configuration_data()
conf_data.set10('HAVE_XWAYLAND', have_xwayland)
conf_data.set10('WM_HAS_SYSTRAY', have_systray)
conf_data.set10('WM_HAS_ATSPI', have_atspi)
conf_data.set10('WM_HAS_PIXBUF', have_pixbuf)

configure_file(
  output: 'config.h',
  configuration: conf_data,
)

# --- Sanitizer options ---

if get_option('asan')
  add_project_arguments(['-fsanitize=address', '-fno-omit-frame-pointer'], language: 'c')
  add_project_link_arguments(['-fsanitize=address'], language: 'c')
endif

if get_option('ubsan')
  add_project_arguments(['-fsanitize=undefined'], language: 'c')
  add_project_link_arguments(['-fsanitize=undefined'], language: 'c')
endif

if get_option('perf')
  add_project_arguments('-DWM_PERF_ENABLE', language: 'c')
endif

# --- Protocol generation ---

subdir('protocols')

# --- Include directories ---

wm_inc = include_directories('src')

# --- Collect sources ---

wm_deps = [
  server_protos,
  wayland_server,
  wlroots,
  xkbcommon,
  input,
  pixman,
  pangocairo,
  libdrm,
  math,
]

if have_gettext and intl_dep.found()
  wm_deps += [intl_dep]
endif

# Everything but main.c: the compositor and the WLCS module share it
wm_sources = files(
  'src/import.c',
  'src/dialog.c',
  'src/run_dialog.c',
  'src/tray_grant.c',
  'src/tooltip.c',
  'src/animation.c',
  'src/atspi_bridge.c',
  'src/autostart.c',
  'src/client_pattern.c',
  'src/regex_guard.c',
  'src/command.c',
  'src/server.c',
  'src/session_env.c',
  'src/icon.c',
  'src/ext_workspace.c',
  'src/output.c',
  'src/output_config.c',
  'src/output_memory.c',
  'src/pixel_buffer.c',
  'src/input.c',
  'src/input_config.c',
  'src/keyboard.c',
  'src/keyboard_actions.c',
  'src/cursor.c',
  'src/cursor_actions.c',
  'src/cursor_snap.c',
  'src/snap_picker.c',
  'src/pseudo_transparency.c',
  'src/view.c',
  'src/view_xdg.c',
  'src/view_internal.c',
  'src/view_focus.c',
  'src/view_geometry.c',
  'src/workspace.c',
  'src/config.c',
  'src/rcparser.c',
  'src/keybind.c',
  'src/mousebind.c',
  'src/style.c',
  'src/render.c',
  'src/decoration.c',
  'src/focus_nav.c',
  'src/fractional_scale.c',
  'src/gamma_control.c',
  'src/foreign_toplevel.c',
  'src/tabgroup.c',
  'src/ipc.c',
  'src/ipc_commands.c',
  'src/ipc_json.c',
  'src/rules.c',
  'src/rules_parse.c',
  'src/fbcompat.c',
  'src/placement.c',
  'src/idle.c',
  'src/layer_shell.c',
  'src/output_buffer.c',
  'src/output_management.c',
  'src/protocols.c',
  'src/frame_pacing.c',
  'src/presentation.c',
  'src/screencopy.c',
  'src/session_lock.c',
  'src/text_input.c',
  'src/transient_seat.c',
  'src/drm_lease.c',
  'src/drm_syncobj.c',
  'src/viewporter.c',
  'src/menu.c',
  'src/menu_parse.c',
  'src/menu_render.c',
  'src/slit.c',
  'src/tablet.c',
  'src/toolbar.c',
  'src/util.c',
  'src/perf.c',
  'src/validate.c',
  'src/wallpaper.c',
  'src/xwayland.c',
  'src/xwayland_shape.c',
  'src/xwayland_grab.c',
  'src/eis.c',
)

if have_xwayland
  wm_deps += [xcb, xcb_ewmh, xcb_icccm, xcb_shape]
endif

if have_eis
  wm_deps += [libeis_dep]
endif

if have_systray
  wm_sources += files('src/systray.c', 'src/systray_menu.c')
  wm_deps += [sdbus_dep]
elif have_atspi
  # AT-SPI uses sd-bus but systray already added it if both are enabled
  wm_deps += [sdbus_dep]
endif


if have_pixbuf
  wm_deps += [pixbuf_dep]
endif

# --- Build executable ---

fluxland_exe = executable(
  meson.project_name(),
  files('src/main.c') + wm_sources,
  include_directories: [wm_inc],
  dependencies: wm_deps,
  c_args: program_args,
  install: true,
)

# --- WLCS integration module (optional) ---

if get_option('wlcs')
  threads = dependency('threads')
  wayland_client_dep = dependency('wayland-client')

  shared_library(
    'fluxland-wlcs',
    wm_sources + files('src/wlcs_shim.c'),
    include_directories: [wm_inc],
    dependencies: wm_deps + [threads, wayland_client_dep],
    c_args: program_args,
    gnu_symbol_visibility: 'hidden',
    install: false,
  )
endif

# --- IPC client tool ---

executable(
  'fluxland-ctl',
  files('tools/fluxland-ctl.c'),
  c_args: program_args,
  install: true,
)

# --- fluxland-run: a window to type a program in (fbrun's place) ---

fs = import('fs')
fl_scanner = find_program('wayland-scanner')
fl_proto_dir = wayland_protos.get_variable('pkgdatadir')
fl_run_protocols = []
foreach xml : [
  fl_proto_dir / 'stable/xdg-shell/xdg-shell.xml',
  fl_proto_dir / 'unstable/xdg-decoration/xdg-decoration-unstable-v1.xml',
  fl_proto_dir / 'staging/cursor-shape/cursor-shape-v1.xml',
  fl_proto_dir / 'stable/tablet/tablet-v2.xml',	# cursor-shape names it
]
  base = fs.stem(xml)
  fl_run_protocols += custom_target(base + '-client-protocol.h',
    input: xml,
    output: base + '-client-protocol.h',
    command: [fl_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
  fl_run_protocols += custom_target(base + '-protocol.c',
    input: xml,
    output: base + '-protocol.c',
    command: [fl_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])
endforeach
executable(
  'fluxland-run',
  files('tools/fluxland-run.c', 'src/run_dialog.c'),
  fl_run_protocols,
  include_directories: include_directories('src'),
  c_args: program_args,
  # sd-bus: its Browse button asks the desktop portal for a file
  dependencies: [dependency('wayland-client'), xkbcommon, pangocairo,
    sdbus_dep],
  install: true,
)

# --- Install data files ---

# Session entry for display managers (not an application launcher)
install_data(
  'data/fluxland.desktop',
  install_dir: get_option('datadir') / 'wayland-sessions',
)

# Portal backends for XDG_CURRENT_DESKTOP=fluxland
install_data(
  'data/fluxland-portals.conf',
  install_dir: get_option('datadir') / 'xdg-desktop-portal',
)

example_configs = [
  'data/apps',
  'data/init',
  'data/keys',
  'data/menu',
  'data/windowmenu',
  'data/startup',
  'data/style',
  'data/fluxland-hc-dark.style',
  'data/fluxland-hc-light.style',
]

install_data(
  example_configs,
  install_dir: get_option('datadir') / 'fluxland' / 'examples',
)

# --- Bundled styles (standalone + community + upstream Fluxbox) ---

install_data(
  'examples/styles/default.style',
  'examples/styles/hc-dark.style',
  'examples/styles/hc-light.style',
  'examples/styles/wave.style',
  install_dir: get_option('datadir') / 'fluxland' / 'styles',
)

install_subdir(
  'examples/styles/community',
  install_dir: get_option('datadir') / 'fluxland' / 'styles',
)

install_subdir(
  'examples/styles/upstream',
  install_dir: get_option('datadir') / 'fluxland' / 'styles',
)

# --- Man pages ---

install_man(
  'man/fluxland.1',
  'man/fluxland-ctl.1',
  'man/fluxland-run.1',
  'man/fluxland-keys.5',
  'man/fluxland-apps.5',
  'man/fluxland-init.5',
  'man/fluxland-menu.5',
  'man/fluxland-startup.5',
  'man/fluxland-style.5',
)

# --- Tests ---

subdir('tests')

# --- Linting targets ---

clang_format = find_program('clang-format', required: false, disabler: true)
clang_tidy_prog = find_program('clang-tidy', required: false, disabler: true)

lint_src_dirs = [
  meson.project_source_root() / 'src',
  meson.project_source_root() / 'tools',
  meson.project_source_root() / 'tests',
]

lint_c = run_command('find', lint_src_dirs, '-name', '*.c', check: true,
).stdout().strip().split('\n')

lint_h = run_command('find', lint_src_dirs, '-name', '*.h', check: true,
).stdout().strip().split('\n')

run_target('clang-format',
  command: [clang_format, '-i'] + lint_c + lint_h,
)

run_target('clang-format-check',
  command: [clang_format, '--dry-run', '--Werror'] + lint_c + lint_h,
)

# Exclude files not in compile_commands.json (fuzz targets, wlcs shim)
tidy_c = run_command('find', lint_src_dirs,
  '-name', '*.c',
  '-not', '-path', '*/fuzz/*',
  '-not', '-name', 'wlcs_shim.c',
  check: true,
).stdout().strip().split('\n')

run_target('clang-tidy',
  command: [clang_tidy_prog, '-p', meson.project_build_root()] + tidy_c,
)
