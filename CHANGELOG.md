# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [2.2.2] - 2026-12-31

### Fixed
- An X11 program that remembers where its window was opens it there: it moved
  by the size of the frame each time. Programs are told that size
  (`_NET_FRAME_EXTENTS`), and the position they ask for is the frame's, by the
  window's gravity, as in Fluxbox

## [2.2.1] - 2026-12-30

### Changed
- Round corners and the focus border no longer take an image as large as the
  window, drawn again with each change of focus or title: only the corners are
  images. That was 8 MB for each window maximized at 1920x1080
- A window's new title draws only the text of its titlebar and its entry in the
  iconbar, not the whole frame and iconbar

### Fixed
- The new title of a tab that is not the current one shows in the tabs at once
- A window pattern such as `a{\,24622}` is refused as `a{,24622}` is, instead of
  taking gigabytes of memory

## [2.2.0] - 2026-12-29

### Added
- `fluxland-run`, the window of `RunDialog`, does what gRun does:
  - it opens with the last line run, and finishes what is typed from the
    lines run before, the programs and the files; the part added is selected
  - programs that need a terminal get one (`--terminal` chooses it, and
    `~/.config/fluxland/consfile` adds to the list of them), and files and
    directories open with the program for them
  - the mouse works in it, and an arrow or Alt+Down lists the lines run before
  - `--buttons` (OK, Cancel, Browse), `--persist`, `--preload`, and running a
    command without the window
- `RunDialog` takes the options of `fluxland-run`, which has a manual page now

### Changed
- `--ipc-no-exec` refuses `RunDialog` too, as it can run a command now
- `fluxland-run` no longer keeps lines whose program doesn't exist

### Fixed
- A window whose frame is taken off (`SetDecor NONE`, `[Deco] {NONE}`) is
  drawn where it is, not displaced by the titlebar's height, and so is one
  whose frame gets another size with a new style; X11 windows are told
- `fluxland-run` hears a keyboard that is plugged in again while it is open

## [2.1.1] - 2026-12-28

### Fixed
- Changes of the screen's colours (redshift, gammastep, wlsunset) no longer
  fail when they come while a frame is being shown: the program lost its
  control of the colours, and when it ended just then they stayed as it had
  left them. They also come back after the screen has been off

## [2.1.0] - 2026-12-28

### Added
- `session.screen0.gripMargin` makes the grips of a window easier to take:
  a bottom corner resizes from that many pixels outside the window too, and by
  its border, whatever the style's `window.handleWidth`

### Fixed
- The cursor shows where a window can be resized (over its grips) and that it
  is being moved or resized, as in Fluxbox, and is the arrow over the frame:
  it stayed as the last program had set it. Panels keep the cursor they set
- The colours of the screen go back to normal when the program that changed
  them (redshift, gammastep, wlsunset) ends or crashes; they stayed as it had
  left them
- A titlebar button works when the pointer moves while it is pressed, as long
  as it is let go over the button: more than 3 pixels and the click was lost,
  which on a clickpad made the close button fail at times
- `session.tabPadding` works: it was read and did nothing
- Programs are told that there is a pointer when the only one is virtual (a
  remote desktop's, on a machine without a mouse): they ignored it

## [2.0.4] - 2026-12-27

### Fixed
- X11 windows that ask to stay above or below the others
  (`_NET_WM_STATE_ABOVE`, `_NET_WM_STATE_BELOW`) or to be left out of the
  iconbar (`_NET_WM_STATE_SKIP_TASKBAR`) get it, as in Fluxbox: the requests
  were ignored. Settings of the apps file still win when the window opens

## [2.0.3] - 2026-12-27

### Added
- `session.input.*.tapFingers` chooses which taps click on a clickpad: with
  `tap: true` and `tapFingers: 3`, a tap with three fingers pastes the
  selection (the synaptics driver's `TapButton3`) and one or two do nothing

### Fixed
- The keyboard layout of the init (`session.xkb.*`) is used from the start;
  it was the default (`us`) until a `Reconfigure`

## [2.0.2] - 2026-12-27

### Added
- `session.input.*.horizontalScroll: false` ignores a device's sideways
  scrolling, for all devices, touchpads, other pointers or one device

### Changed
- Workspaces with the same wallpaper share its image, rather than each having
  a copy (8 MB each at 1920x1080), and the memory used to load it is given
  back to the system
- `Reconfigure`, a style change or a monitor plugged in draw again only the
  wallpapers that changed, and starting up draws them once, not three times

### Fixed
- Alt+Tab from a Fluxbox configuration did nothing: `NextWindow` and the
  other window list commands refused the `!! FBCV13 !!` that
  fluxbox-update_configs leaves after them
- `--check-config` reports a window list a key binding can't use
- `--import-fluxbox` copies the `scripts` directory, if there is one: the
  keys that run its programs were pointed at a copy that wasn't made.
  Programs in the directories it copies stay executable
- Unlocking the screen with one of fluxland's own dialogs open (Set Workspace
  Name, Run Command) crashed; so could closing an X11 menu
- With the screen locked, a window that opened (or the next one, when the
  focused window closed) got the keyboard, and with it what was typed into the
  lock screen. Now it gets it when the screen is unlocked
- With a window fullscreen, every focus change read the wrong memory while
  looking for panels that want the keyboard
- A launcher or panel that asks for the keyboard no longer takes it from the
  lock screen, nor gives it to a window when it closes
- Nor does an X11 menu that asks for the keyboard
- The mouse wheel over the toolbar (or on the desktop, before the lock screen
  drew itself) switched workspaces with the screen locked
- So did the touchpad's workspace gesture
- The lock screen was asked to resize at every frame; now when its monitor
  changes, and it follows a monitor that is moved
- A stylus tap on a panel crashed, taking the panel for a window
- An X11 dockapp that hides its window crashed the compositor; it goes back
  to its place in the slit when it shows it again
- Closing a Wayland window docked in the slit (`[Dock] {yes}`) crashed
- A key or mouse binding that reads the keys file again (`Reconfigure`,
  `BindKey`...) no longer uses the freed binding, which could crash,
  mostly in a macro or on the wheel.
- Removing the last workspace while the screen still slides to or from it
  no longer crashes.
- An IPC client that subscribes to events and stops reading while its own
  commands run no longer crashes the compositor.
- IPC commands from a client that sends them and closes at once are now
  run; they used to be lost.
- An IPC client that does not read its answers or events no longer freezes
  the desktop for seconds: they wait for it, up to 1 MiB, after which it is
  disconnected.
- Of IPC events that come in quick succession (focus, titles, workspace),
  the last one is now always sent, slightly later. It was the one lost, so
  a bar could go on showing the wrong window or workspace.
- `\u` escapes in IPC requests are decoded: with JSON libraries that write
  accented letters that way, `ação` became `au00e7u00e3o`.
- Programs started by fluxland no longer inherit an ignored `SIGPIPE`,
  with which pipelines such as `yes | head` never ended.
- `MoveTabRight` on the last tab makes it the first, and `MoveTabLeft` on
  the first one the last; with two tabs they did nothing, with more the tab
  landed one place off.
- `SetEnv VAR value` works when the value has a `=` in it (`SetEnv
  GTK_OPTS a=b` set a variable called `GTK_OPTS a`).
- With `workspaceMode: per-output`, switching workspaces no longer brings
  minimized windows back, nor the windows behind another tab.
- A new window is placed over the room of minimized windows and of those
  docked in the slit, which counted as if they were on the screen.
- `FocusToolbar` shows which tool has the keyboard at once, and follows the
  arrow keys; the frame only appeared when the toolbar was redrawn for
  another reason.
- With more than one monitor the wallpaper is drawn on each of them, at its
  own size; only the first one had it.
- Removing a workspace keeps its sticky windows sticky, its windows in the
  same stacking order, and an X11 program's menus that were on it. Moving
  a fullscreen or sticky window to another workspace no longer takes it
  out of its layer, nor does leaving fullscreen or `Stick`.
- Fullscreen windows, and those in the Above, Below and Desktop layers,
  stay on their workspace: they were shown on all of them.
- With `workspaceMode: per-output`, windows on a workspace added with
  `AddWorkspace` are shown.
- A window that was maximized, tiled or half the screen before going
  fullscreen goes back to that, and from there to its original place and
  size; it lost one or the other.
- The choices in the menus (toolbar and slit placement, layer, focus
  model...) mark the one in use, and only that one.
- Ctrl+click on a menu item that reads the configuration again no longer
  uses the menu it destroyed, which could crash.
- The IPC event for the selected menu item is valid JSON when its label
  has quotes or backslashes.
- A key chain goes on when a modifier is pressed for its next key
  (`Control x Shift d`); it was aborted.
- `Mod4+Shift+E` exits, as the manual says, while a program inhibits the
  shortcuts.
- When the session D-Bus ends, the system tray no longer keeps a CPU busy
  and fills the log.
- The system tray shows all the icons of a program that has several, updates
  those of KDE and Qt programs, and hides, moves and is raised with the
  toolbar.
- `Reconfigure` applies the toolbar, slit and titlebar settings of the init
  without the style having to change too, takes back what a line removed
  from it had set, keeps the mode of the wallpaper (centered, tiled) that
  `SetWallpaper` chose, and changes `workspaceMode` without losing windows.
- The toolbar's clock runs when `Reconfigure` or the menu shows the toolbar.
- `Remember` keeps the lines of the window's `apps` entry it has nothing to
  say about (`[FocusHidden]`, `[Jump]`, comments...), and the full height of
  a shaded window.
- The slitlist file keeps the names, and the order, of the dockapps that
  aren't running; the first one to start erased the others.
- `slit.autoHide` hides the slit, and the pointer at its edge of the screen
  brings it back; it did nothing before.
- `FocusNext`, `FocusPrev`, the iconbar and taskbars no longer give the
  keyboard to a window that can't be seen: the first two pass over it, the
  others show it.
- `Deiconify`, `DeiconifyAll` and `ShowDesktop` leave alone the windows
  behind another tab or on another workspace, which they also showed.
- A window that gets the focus while the animation minimizes it comes back,
  instead of disappearing with the keyboard.
- A window that is hidden by its program leaves its tab group, and the next
  tab takes its place and the focus.
- The tabs of a group share all the state of its frame (maximized,
  fullscreen, shaded, sticky, workspace, layer), not only its place and size.
- `MaximizeVertical`, `MaximizeHorizontal`, `Maximize`, `LHalf`, `RHalf` and
  `TileTo` after one another go back to the window's original geometry, and
  the first two turn their way off on a maximized window, as in Fluxbox.
  They don't change a fullscreen window, and the client is told when a half
  ends its maximize.
- A shaded window that goes fullscreen is shown; it was only a black
  screen or the desktop.
- A window that is hidden and shown again by its program no longer comes
  back half fullscreen or maximized, and is placed like a new one.
- Sticky windows are stacked with the others; they were always on top.
- A window pattern with a large repetition that has no lower bound
  (`a{,24622}`) is refused as the others are; it took gigabytes of memory.

## [2.0.1] - 2026-12-26

### Added
- Input emulation for X11 programs: Steam Input's desktop controls, xdotool
  and remote desktop servers can move the pointer and send keys (XTest,
  through libei). `session.xwayland.inputEmulation` is `ask` (the default),
  `allow` or `deny`
- Tiling: `TileTo cols rows col row` puts a window in a cell of a grid,
  `SnapStep left|right|up|down` steps it as the Windows key with an arrow
  does, and `session.screen0.snapLayoutPicker` offers layouts at the top edge
- `RunDialog` opens `fluxland-run`, a window to type a program in (fbrun's
  place), with completion and history
- System tray: applications' own menus (dbusmenu), tooltips that styles can
  set (`systray.tooltip.*`), and the focus for the window a click opens;
  `session.screen0.systray.activationGrace` for programs that can't ask
- Pseudo-transparency: a translucent window shows the wallpaper instead of the
  windows below it (`session.screen0.pseudoTransparency`,
  `[PseudoTransparent]`, `PseudoTransparent`; off by default)
- `session.screen0.toolbar.onoutput`, `session.screen0.slit.onoutput`,
  `SetToolbarHead` and `SetToolbarOutput`: the toolbar and slit on a chosen
  monitor
- `Repeat {command}`: a key binding that runs it repeats while its key is
  held, at the keyboard's repeat rate, so a volume key can be held down.
  Bindings are not repeated otherwise (a Wayland compositor is sent a key
  once, where X repeated every key). `session.keyRepeatRate` sets how fast
  (default 10 a second), and `Repeat {command} N` gives one binding its own.
- `session.dpi` for the text fluxland draws, and `session.xwayland.resources`
  to load an `~/.Xresources`
- `session.xwayland.keyboardGrab`: X11 programs may grab the keyboard (on by
  default)
- `session.screen0.maxPullThreshold`: how far to pull a maximized window down
  to drag it off its maximize
- fifo-v1 and commit-timing-v1 hold frames back as asked, for games and
  vsynced programs
- IPC: `get_views`, which includes unmapped and docked windows

### Changed
- Dragging a window to the top edge (with `enableWindowSnapping`) maximizes
  it; it was the top half
- Resizing a maximized window makes it no longer maximized; moving one keeps
  it maximized, on the head it is dropped on
- Windows that never use xdg-decoration, or ask to draw their own, get no
  frame from fluxland. A `[Deco]` rule or `ToggleDecor` can force one
- Heads are numbered by position (left to right, then top to bottom), not by
  the order they were connected in
- The text dialogs (CommandDialog, SetTitleDialog...) are ordinary windows,
  with the style's frame, in the iconbar
- The IPC socket is named after fluxland's own Wayland display, also when it
  is nested in another compositor

### Fixed
- The compositor no longer crashes when a client sets a tearing hint
  (`wp_tearing_control_v1`, which Wine's Wayland driver does for games). The
  handler read the hint through the signal's data, which wlroots leaves
  NULL.
- A crash when Steam exited
- The system tray kept a whole CPU core busy while idle
- System tray: a left click opens the menu of icons that have no Activate;
  icons in an application's own theme path are found; clicks land on the
  right icon when the tray is not the last tool
- Drawing tablets: a horizontal or vertical stroke no longer jumps to the edge
  of the screen, tilt keeps both axes, and a stroke stays with the window it
  began on
- Clicks, scrolls and tooltips over a fullscreen window no longer reach the
  toolbar or tray under it
- XWayland: Tk dialogs froze; clicks in Steam's menus did nothing; windows are
  clipped to their X Shape; override-redirect windows stack as on X; the
  default cursor and `_NET_WM_ICON` icons are used; `_MOTIF_WM_HINTS` was read
  through a misaligned pointer
- Monitors turned on with wlr-randr get a picture, those turned off stay off
  after a resume, and windows go back to a monitor that returns
- Windows that ask for server-side decoration through KDE's protocol (GTK 3)
  get a frame
- The default cursor theme is loaded (some links showed a wrong cursor)
- Maximized, tiled and fullscreen windows are fitted again when a style
  changes the size of their frame
- Windows can be dragged by the topmost pixel of their border
- `--check-config` no longer warns about empty text values

### Building
- New optional dependency: libei (libeis 1.0 or later), for the input
  emulation (`-Dlibei`)
- XWayland support also needs xcb-shape

## [2.0.0] - 2026-10-26

fluxland 2.0 is for Fluxbox users: an existing `~/.fluxbox` works
unchanged, read and drawn the way Fluxbox reads and draws it, and the
session is a complete Wayland desktop. See
[docs/MIGRATING.md](docs/MIGRATING.md) and
[docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).

### Added
- Every Fluxbox command (132), init resource (90), apps attribute (25)
  and menu tag (36), checked by a parity test (`tests/compat.py`) that
  generates docs/COMPATIBILITY.md
- One Fluxbox command language for keys, mouse, menus and IPC:
  nestable MacroCmd, ToggleCmd, If/Cond, ForEach/Map, Delay; Fluxbox
  client patterns (`(name=...) (title!=...) (workspace=[current]) {N}`)
- `fluxland --import-fluxbox`: makes `~/.config/fluxland` from
  `~/.fluxbox`, startup script and wallpaper included
- Fluxbox's text dialogs (CommandDialog, SetTitleDialog...), the
  Remember... menu, menu columns and round corners, the toolbar up a
  side, tooltips, attention flashing, tab dragging, workspace warping,
  snapping, size hints
- X11 programs as ordinary windows (decorations, tabs, rules, commands)
- libinput (`session.input.*`), output (`session.output.*`) and
  lid/tablet switch (`session.switch.*`) settings in init; output
  hotplug
- Portals and the session environment (screen sharing through
  xdg-desktop-portal-wlr), activation, IME candidate popups
- Protocols of wlroots 0.19/0.20: ext-image-copy-capture and window
  capture, ext-data-control, xdg-system-bell, xdg-dialog,
  xdg-toplevel-icon, ext-workspace, xdg-toplevel-tag, KDE
  server-decoration, ext-foreign-toplevel-list
- WLCS (the Wayland Conformance Test Suite) in CI, and build, sanitizer,
  fuzz and UI jobs (`tools/ci.sh`)
- Packages for Debian, Ubuntu (and Linux Mint), Arch and Fedora with
  wlroots bundled (`tools/dist.sh`, `packaging/build.sh`)

### Changed
- wlroots 0.20, bundled as a pinned subproject and linked statically,
  as are the libraries newer than distributions ship
- Styles, decorations, menus, fonts and the toolbar are drawn as Fluxbox
  draws them (FbWinFrame, FbTk::Menu, FbTk::Font, its textures)

### Changed, needing fluxland 1.x configuration updates
- apps: Fluxbox's anchored patterns instead of substrings; `[app]` no
  longer matches dialogs (`[transient]` does); `[Layer]` numbers are
  Fluxbox's (see COMPATIBILITY in fluxland-apps(5))
- keys: a mouse binding without `On*` is for the desktop only;
  `OnWindow` no longer covers the decorations; buttons 4 and 5 are the
  wheel; ResizeTo sizes the whole window
- init: `iconbar.alignment` defaults to Relative; numeric
  `toolbar.layer` values are Fluxbox's layers; `doubleClickInterval`
  defaults to 250; `autoRaise` is on (with MouseFocus); dragging a
  window to the top or bottom edge warps workspaces
- menus: `[wallpapers]` and `[stylesmenu]` list their entries in place;
  type-ahead search is on
- styles: textures without a level are Flat, gradients without a type
  Diagonal, missing colours darkgray and white; frames are two border
  lines taller; no Shade button by default; `tab.placement` takes
  Fluxbox's twelve names; no submenu bullet unless the style has one
- `SetWallpaper -a` fits the image inside the output; ArrangeWindows and
  Unclutter work as in Fluxbox

### Fixed
- X11 windows found by the pointer as views (type confusion), toggled
  maximize/fullscreen requests, focus after minimizing, session lock
  showing the desktop, a duplicate data-control global
- Bugs WLCS found: pointer enter/leave when the scene changes under a
  still pointer, pointer constraints, implicit grabs, touch drags,
  layer-shell layout and keyboard focus, the first configure of windows
  that start maximized, the text-input relay
- Run from `~/.fluxbox`, its startup script's `exec fluxbox` no longer
  starts Fluxbox on Xwayland
- Bugs found by recreating Fluxbox desktops from 2002–2005: `menu.alpha`
  and `toolbar.alpha` applied twice (translucent menus and toolbar
  labels came out nearly opaque); stretched style pixmaps were partly
  transparent; the iconbar kept a window's old title; a window an apps
  `[group]` tabs as it maps was placed beside the group, and hidden tabs
  didn't follow their frame's moves and resizes; the wallpaper wasn't
  refitted when an output's mode changed
- Resizing by dragging a window's grip or border: the window jumped by
  its own position (hundreds of pixels) on the first move, and from a
  client-side-decorated window's shadow offset
- A new user installed from a package started with no menu or default
  configuration: the first start copies the defaults to
  `~/.config/fluxland`, as Fluxbox fills `~/.fluxbox`

### Removed
- The PipeWire screen cast module that sent no frames (screen sharing
  goes through xdg-desktop-portal-wlr)

## [1.1.0] - 2026-03-03

### Added
- Fluxbox style compatibility with 37 bundled styles (10 community from box-look.org, 27 upstream from Fluxbox)
- GdkPixbuf support for XPM, JPEG, and BMP pixmaps in styles
- Style gallery documentation with screenshots for all bundled styles
- PipeWire screen cast module with IPC control
- Touchpad gesture interception for workspace switching
- AT-SPI accessibility bridge and IPC enrichment
- Native dockapp protocol for slit
- Conditional keybindings
- Per-workspace wallpaper support
- Workspace slide transitions
- Mouse drag-to-tab and tab click activation
- Fluxbox-style toolbar layout with workspace name tool
- Checked state indicators for menu items
- XWayland views in IPC get_windows response
- Default keybindings for LHalf/RHalf half-tiling
- Shaded field in IPC get_windows response
- Great Wave as default style for new installs
- Config validation entries for workspace, animation, and snap zone settings
- SECURITY.md with vulnerability reporting and audit history
- Man pages for fluxland-init(5), fluxland-startup(5), and fluxland-ctl(1)
- 11 new C unit test files and 3 new fuzz targets
- App launch tests for all default menu entries

### Changed
- Deduplicated example configs to overlay format
- Renamed "theme" terminology to "style" throughout codebase for Fluxbox consistency
- Decomposed mega-functions in ipc_commands.c, keyboard_actions.c, decoration.c, and config.c
- Decomposed view.c and cursor.c into focused modules
- Extracted menu_render.c/h and menu_parse.c/h from menu.c
- Extracted shared pixel_buffer module
- Consolidated double-fork into wm_spawn_command() with environment sanitization
- Cleaned up screenshot history and renamed screenshots to descriptive names

### Fixed
- Critical UAF in menu config toggle and type confusion crash in view_at()
- Style rendering: XPM support, greyNN colors, rgb: color scaling, pixmap subdirectory resolution
- Style rendering: per-button pixmaps, shade button ParentRelative fallback, implicit pixmap fill
- Style rendering: wildcard keys in parser, per-component toolbar styles
- Toolbar text contrast and workspace white wash in wave style
- ShowDesktop focus restore and xdg_surface configure timing guards
- Double-centering of text in titlebars and toolbar
- Toolbar workspace button sizing and toggle visibility
- Theme switch propagation, remember save/restore, and layer parsing
- XDG toplevel request handler guards against pre-initialization
- Config parser hardening against long lines and symlink attacks
- NULL checks after malloc and wlr_scene_*_create() calls
- Buffer overflow: replaced sprintf with snprintf in json_escape
- Standalone style installation (wave, default, hc-dark, hc-light)

### Performance
- Iconbar per-entry dirty tracking to skip redundant re-renders
- Position-change guards on decoration scene node updates
- Config reload mtime diffing to skip unchanged subsystems
- Text rendering pipeline and toolbar allocation churn optimization
- WLCS source fix and compile-time performance profiling

## [1.0.0] - 2026-02-27

### Added

**Core compositor:**
- Wayland compositor built on wlroots 0.18, written in C17
- Server-side window decorations with full Fluxbox theme/style compatibility (gradients, textures, fonts)
- Window tabbing with drag-to-tab from titlebars
- Window shading, sticky windows, and per-window opacity/alpha
- Smart window placement (row-smart, column-smart, cascade, under-mouse)
- Window arrangement actions (grid, vertical columns, horizontal rows, cascade)
- Edge snapping with visual preview overlay
- Multiple focus policies (click-to-focus, sloppy mouse focus, strict mouse focus)
- Up to 32 named virtual desktops with edge warping
- Per-output workspaces

**Keybindings and input:**
- Key chains (multi-key sequences, e.g. `Mod4+x Mod4+t`)
- Keymodes (modal keybinding sets with named modes)
- MacroCmd and ToggleCmd compound actions
- Mouse bindings with per-context dispatch (titlebar, desktop, border, grip)
- Touch input support
- Tablet/stylus input via tablet-v2 protocol
- Full XKB keyboard configuration with multi-layout support and runtime switching

**UI:**
- Configurable toolbar with workspace switcher, icon bar, and clock
- Toolbar auto-hide and configurable placement (top/bottom)
- Root menu and window menu with Fluxbox-compatible format
- Window list menu

**Configuration:**
- Fluxbox-compatible config files (init, keys, apps, menu, style, startup)
- Per-window rules with regex matching on app_id, title, and class
- Auto-grouping rules for window tabbing
- Live reconfiguration via `Mod4+r` or `SIGHUP`
- Config validation with `--check-config` flag

**IPC:**
- JSON-over-Unix-socket IPC protocol
- `fluxland-ctl` command-line client
- Event subscriptions (window, workspace, output events)
- Accessibility meta-subscription

**Protocols (30+):**
- xdg-shell, xdg-decoration, layer-shell, session-lock
- fractional-scale, tearing-control, content-type, presentation-time
- pointer-constraints, relative-pointer, pointer-gestures
- virtual-keyboard, virtual-pointer, text-input, input-method
- gamma-control, output-management, output-power, screencopy
- data-control, xdg-activation, xdg-foreign, tablet-v2
- cursor-shape, viewporter, single-pixel-buffer, alpha-modifier
- security-context, linux-dmabuf, idle-notify, idle-inhibit
- DRM lease, DRM syncobj, transient-seat

**Accessibility:**
- High-contrast dark and light themes (WCAG AAA compliant)
- Configurable focus border width and color for focused windows
- Keyboard-only toolbar navigation (FocusToolbar, FocusNextElement, FocusPrevElement, FocusActivate)
- RTL text support with automatic detection via Pango

**Other:**
- XWayland support for X11 applications
- Slit (dockapp container) implemented via layer-shell
- Animation system with fade-in/fade-out for window transitions
- i18n infrastructure with gettext (`_()` / `N_()` macros, `.pot` template)
- Man pages: `fluxland(1)`, `fluxland-keys(5)`, `fluxland-apps(5)`, `fluxland-menu(5)`, `fluxland-style(5)`
- Example configurations and themes (default, Great Wave, high-contrast dark/light)
- Packaging support for Debian, Arch Linux (PKGBUILD), and Fedora (RPM spec)
- Comprehensive test suite: 81% line coverage, 35 unit test files, 4 fuzz targets, automated UI tests

### Security
- Hardened build flags: `FORTIFY_SOURCE=2`, stack protector, stack-clash-protection
- Full RELRO and `-z now` link flags
- IPC rate limiting to prevent abuse
- Double-fork pattern for child process execution to avoid SIGCHLD races
