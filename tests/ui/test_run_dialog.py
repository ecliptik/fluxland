"""RunDialog (fbrun's place): Return runs the line as a program, Tab
completes program and file names, Up and Down go through the history, and
what is typed is finished from it, as in gRun."""

import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

import pytest

from lib.compositor import CompositorManager
from lib.input_driver import InputDriver, _find_test_pointer
from lib.ipc_client import FluxlandIPC

SETTLE = 0.4

pytestmark = pytest.mark.skipif(not shutil.which("wtype"),
                                reason="wtype is not installed")


@pytest.fixture(scope="module")
def comp(tmp_path_factory):
    state = tmp_path_factory.mktemp("state")
    work = tmp_path_factory.mktemp("work")
    mgr = CompositorManager()
    mgr.start(config_set="default", headless=True,
              init_extra=["session.screen0.defaultDeco: NONE"],
              extra_env={"XDG_STATE_HOME": str(state)})
    mgr.state_dir = state
    mgr.work_dir = work
    mgr.config_path = Path(mgr.config_dir)
    mgr.keyboard = hold_keyboard(mgr)
    yield mgr
    release_keyboard(mgr)
    mgr.stop()


def hold_keyboard(mgr):
    """A keyboard that stays: each wtype makes its own and types at once, and
    with no other the first key would come before anyone could ask for it."""
    held = subprocess.Popen(["wtype", "-s", "900000"], env=mgr.client_env)
    time.sleep(SETTLE)
    return held


def release_keyboard(mgr):
    mgr.keyboard.kill()
    mgr.keyboard.wait()


@pytest.fixture
def ipc(comp):
    client = FluxlandIPC(socket_path=comp.socket_path)
    yield client
    client.close()


@pytest.fixture
def keys(comp):
    return InputDriver(env=comp.client_env)


def wait_for(path, timeout=5.0):
    end = time.time() + timeout
    while time.time() < end:
        if os.path.exists(path):
            return True
        time.sleep(0.05)
    return False


def test_return_runs_the_line(comp, ipc, keys):
    out = comp.work_dir / "ran"
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    keys.type_text(f"touch {out}")
    keys.key("Return")
    assert wait_for(out)


def test_escape_runs_nothing(comp, ipc, keys):
    out = comp.work_dir / "not-run"
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    keys.type_text(f"touch {out}")
    keys.key("Escape")
    time.sleep(SETTLE)
    assert not out.exists()


def test_tab_completes_a_file_name(comp, ipc, keys):
    (comp.work_dir / "uniquely-named-file").write_text("")
    out = comp.work_dir / "copied"
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    keys.type_text(f"cp {comp.work_dir}/uniq")
    keys.key("Tab")
    keys.type_text(f" {out}")
    keys.key("Return")
    assert wait_for(out)


def test_history_is_kept_and_recalled(comp, ipc, keys):
    first = comp.work_dir / "hist-first"
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    keys.type_text(f"touch {first}")
    keys.key("Return")
    assert wait_for(first)
    first.unlink()
    history = comp.state_dir / "fluxland" / "run_history"
    assert history.read_text().splitlines()[-1] == f"touch {first}"

    # The next one opens with it
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    keys.key("Return")
    assert wait_for(first)
    first.unlink()

    # Up brings back the one before
    second = comp.work_dir / "hist-second"
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    keys.type_text(f"touch {second}")
    keys.key("Return")
    assert wait_for(second)
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    keys.key("Up")
    keys.key("Return")
    assert wait_for(first)


def run(ipc, keys, *steps):
    """RunDialog, then text to type and (key,) to press."""
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    for step in steps:
        if isinstance(step, tuple):
            keys.key(*step)
        else:
            keys.type_text(step)


def test_typing_finishes_from_the_history(comp, ipc, keys):
    out = comp.work_dir / "suggested"
    run(ipc, keys, f": x > {out}", ("Return",))
    assert wait_for(out)
    out.unlink()
    run(ipc, keys, ": x", ("Return",))
    assert wait_for(out)
    out.unlink()
    # BackSpace drops what was added, and typing on replaces it
    run(ipc, keys, ": x", ("BackSpace",), f"; echo a > {out}2", ("Return",))
    assert wait_for(f"{out}2")
    run(ipc, keys, f": x > {out}3", ("Return",))
    assert wait_for(f"{out}3")
    assert not out.exists()


def test_what_is_not_there_is_not_kept(comp, ipc, keys):
    history = comp.state_dir / "fluxland" / "run_history"
    run(ipc, keys, "no-such-program-at-all", ("Return",))
    time.sleep(SETTLE)
    assert "no-such-program" not in history.read_text()


def test_shift_selects(comp, ipc, keys):
    out = comp.work_dir / "sel"
    run(ipc, keys, f"touch {out}-abc", ("Left", ["shift"]),
        ("Left", ["shift"]), "X", ("Return",))
    assert wait_for(f"{out}-aX")


def dialog_windows(ipc):
    return [w for w in ipc.get_windows()
            if w.get("app_id") == "fluxland-run"]


def test_it_is_a_window_with_the_title(ipc, keys):
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    wins = dialog_windows(ipc)
    assert len(wins) == 1
    assert wins[0]["title"] == "Run program"
    keys.key("Escape")
    time.sleep(SETTLE)
    assert dialog_windows(ipc) == []


def test_closing_the_window_closes_the_dialog(ipc, keys):
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    assert len(dialog_windows(ipc)) == 1
    ipc.command("Close")
    time.sleep(SETTLE)
    assert dialog_windows(ipc) == []
    # and a new one opens
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    assert len(dialog_windows(ipc)) == 1
    keys.key("Escape")
    time.sleep(SETTLE)


def test_a_held_key_repeats(comp, ipc, keys):
    # Repeating is the client's: the compositor tells it how fast
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    keys.type_text(f"touch {comp.work_dir}/held-")
    subprocess.run(["wtype", "-P", "x", "-s", "1500", "-p", "x"],
                   env=comp.client_env, check=True)
    keys.key("Return")
    time.sleep(SETTLE)
    names = [p.name for p in comp.work_dir.glob("held-x*")]
    assert names and len(names[0]) - len("held-") >= 5, names


def test_a_program_for_a_terminal_gets_one(comp, ipc, keys):
    (comp.config_path / "consfile").write_text("tee\n")
    term = comp.work_dir / "term"
    term.write_text(f'#!/bin/sh\necho "args: $@" > {comp.work_dir}/term-args\n')
    term.chmod(0o755)
    ipc.command(f"RunDialog --terminal {term}")
    time.sleep(SETTLE)
    keys.type_text("tee /dev/null")
    keys.key("Return")
    assert wait_for(comp.work_dir / "term-args")
    time.sleep(0.1)
    assert (comp.work_dir / "term-args").read_text() == \
        "args: -e sh -c tee /dev/null\n"


def test_persist_stays_for_another(comp, ipc, keys):
    ipc.command("RunDialog --persist")
    time.sleep(SETTLE)
    for name in ("p1", "p2"):
        keys.type_text(f"touch {comp.work_dir}/{name}")
        keys.key("Return")
        assert wait_for(comp.work_dir / name)
    assert len(dialog_windows(ipc)) == 1
    keys.key("Escape")
    time.sleep(SETTLE)
    assert dialog_windows(ipc) == []


def test_preload_is_there_to_run(comp, ipc, keys):
    out = comp.work_dir / "preloaded"
    ipc.command(f"RunDialog --preload touch '{out} x'")
    time.sleep(SETTLE)
    assert not os.path.exists(f"{out} x")
    keys.key("Return")
    assert wait_for(f"{out} x")


def test_a_command_is_run_without_the_window(comp, ipc):
    out = comp.work_dir / "direct"
    ipc.command(f"RunDialog 'sleep 1; touch {out}'")
    time.sleep(SETTLE)
    assert dialog_windows(ipc) == []
    assert wait_for(out)
    history = comp.state_dir / "fluxland" / "run_history"
    assert history.read_text().splitlines()[-1] == f"sleep 1; touch {out}"


needs_pointer = pytest.mark.skipif(
    not _find_test_pointer(), reason="fluxland-test-pointer is not built")


def pointer(comp, *args):
    subprocess.run([_find_test_pointer(), *map(str, args)],
                   env=comp.client_env, check=True)
    time.sleep(0.2)


def surface_box(ipc):
    """Where the window's surface is: it has no frame (see comp)."""
    win = dialog_windows(ipc)[0]
    return win["x"], win["y"], win["width"], win["height"]


def open_at(ipc, options=""):
    ipc.command(f"RunDialog {options}")
    time.sleep(SETTLE)
    return surface_box(ipc)


def click(comp, x, y):
    pointer(comp, "move", x, y, "press", 1, "sleep", 50, "release", 1)


@needs_pointer
def test_a_keyboard_that_comes_back(comp, ipc):
    """The last keyboard is unplugged and plugged in with the dialog open."""
    out = comp.work_dir / "came-back"
    ipc.command("RunDialog")
    time.sleep(SETTLE)
    release_keyboard(comp)
    try:
        time.sleep(SETTLE)
        # The seat tells that there is no keyboard when a device comes
        pointer(comp, "move", 600, 600)
        # it is there for a while before it types
        subprocess.run(["wtype", "-s", "400", f"touch {out}", "-k", "Return"],
                       env=comp.client_env, check=True)
        assert wait_for(out)
    finally:
        comp.keyboard = hold_keyboard(comp)


@needs_pointer
def test_the_list_of_lines_run_before(comp, ipc, keys):
    for name in ("l1", "l2", "l3"):
        run(ipc, keys, f"touch {comp.work_dir}/{name}", ("Return",))
        assert wait_for(comp.work_dir / name)
        (comp.work_dir / name).unlink()
    x, y, w, h = open_at(ipc)
    click(comp, x + w - 8, y + h // 2)
    # The newest is on top: the second row
    pointer(comp, "move", x + 20, y + h + 1 + h + h // 2, "sleep", 50,
            "press", 1, "sleep", 50, "release", 1)
    keys.key("Return")
    assert wait_for(comp.work_dir / "l2")
    # With the keys too; Escape closes only the list
    open_at(ipc)
    keys.key("Down", ["alt"])
    keys.key("Escape")
    keys.key("Down", ["alt"])
    for _ in range(3):
        keys.key("Down")
    keys.key("Return")
    keys.key("Return")
    assert wait_for(comp.work_dir / "l1")


@needs_pointer
def test_dragging_selects(comp, ipc, keys):
    out = comp.work_dir / "drag"
    x, y, w, h = open_at(ipc)
    keys.type_text("nothing-of-use")
    pointer(comp, "move", x + 3, y + h // 2, "press", 1, "sleep", 50,
            "to", x + w - 20, y + h // 2, "sleep", 50, "release", 1)
    keys.type_text(f"touch {out}")
    keys.key("Return")
    assert wait_for(out)


@needs_pointer
def test_buttons(comp, ipc, keys):
    out = comp.work_dir / "button"
    x, y, w, h = open_at(ipc, "--buttons")
    keys.type_text(f"touch {out}")
    click(comp, x + 20, y + h - 12)
    assert wait_for(out)
    time.sleep(SETTLE)
    assert dialog_windows(ipc) == []

    out.unlink()
    x, y, w, h = open_at(ipc, "--buttons")
    # Let go elsewhere, it isn't pressed
    pointer(comp, "move", x + 20, y + h - 12, "press", 1, "sleep", 50,
            "to", x + 20, y + 5, "sleep", 50, "release", 1)
    time.sleep(SETTLE)
    assert len(dialog_windows(ipc)) == 1
    assert not out.exists()
    keys.key("Escape")
    time.sleep(SETTLE)


PORTAL = """
import sys
from gi.repository import Gio, GLib
XML = '''<node><interface name="org.freedesktop.portal.FileChooser">
<method name="OpenFile"><arg type="s" direction="in"/>
<arg type="s" direction="in"/><arg type="a{sv}" direction="in"/>
<arg type="o" direction="out"/></method></interface></node>'''
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
def call(conn, sender, path, iface, method, args, invocation):
    token = args.unpack()[2]["handle_token"]
    request = ("/org/freedesktop/portal/desktop/request/"
               + sender[1:].replace(".", "_") + "/" + token)
    invocation.return_value(GLib.Variant("(o)", (request,)))
    conn.emit_signal(sender, request, "org.freedesktop.portal.Request",
                     "Response", GLib.Variant("(ua{sv})", (0, {
                         "choices": GLib.Variant("a(ss)", []),
                         "uris": GLib.Variant("as", [sys.argv[1]])})))
bus.register_object("/org/freedesktop/portal/desktop",
                    Gio.DBusNodeInfo.new_for_xml(XML).interfaces[0], call)
Gio.bus_own_name_on_connection(bus, "org.freedesktop.portal.Desktop", 0,
                               lambda *a: print("ready", flush=True), None)
GLib.MainLoop().run()
"""


@needs_pointer
@pytest.mark.skipif(not shutil.which("dbus-daemon"),
                    reason="dbus-daemon is not installed")
def test_browse_asks_the_portal(comp, ipc, keys):
    pytest.importorskip("gi")
    out = comp.work_dir / "browsed"
    program = comp.work_dir / "chosen one"
    program.write_text(f"#!/bin/sh\ntouch {out}\n")
    program.chmod(0o755)
    daemon = subprocess.Popen(
        ["dbus-daemon", "--session", "--nofork", "--print-address"],
        stdout=subprocess.PIPE, text=True)
    portal = None
    try:
        address = daemon.stdout.readline().strip()
        env = dict(os.environ, DBUS_SESSION_BUS_ADDRESS=address)
        portal = subprocess.Popen(
            [sys.executable, "-c", PORTAL, program.as_uri()], env=env,
            stdout=subprocess.PIPE, text=True)
        assert portal.stdout.readline() == "ready\n"
        binary = Path(comp._binary_path).parent / "fluxland-run"
        ipc.command(f"Exec DBUS_SESSION_BUS_ADDRESS='{address}' "
                    f"{binary} --buttons")
        time.sleep(SETTLE)
        x, y, w, h = surface_box(ipc)
        click(comp, x + w - 20, y + h - 12)
        time.sleep(SETTLE)
        keys.key("Return")
        assert wait_for(out)
    finally:
        for p in (portal, daemon):
            if p:
                p.kill()
                p.wait()
