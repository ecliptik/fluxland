"""Where X11 programs find their frame, and where the position they ask for
puts it: a program that remembers its window's position opens it there."""

import os
import re
import shutil
import subprocess
import time

import pytest

from lib.compositor import CompositorManager
from lib.ipc_client import FluxlandIPC

pytestmark = pytest.mark.skipif(
    not all(shutil.which(p) for p in ("Xwayland", "xterm", "xprop")),
    reason="needs Xwayland, xterm and xprop")


def wait_for(check, what, timeout=10):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        found = check()
        if found:
            return found
        time.sleep(0.1)
    raise AssertionError(what)


@pytest.fixture(scope="module")
def session():
    mgr = CompositorManager()
    mgr.start(config_set="default", headless=True, outputs=1,
              init_extra=["session.screen0.toolbar.visible: false"])
    ipc = FluxlandIPC(socket_path=mgr.socket_path)
    # Its own DISPLAY, not the one the tests are run in
    path = os.path.join(mgr.config_dir, "display")
    ipc.command(f"Exec sh -c 'echo $DISPLAY > {path}'")
    display = wait_for(lambda: os.path.exists(path) and
                       open(path).read().strip(), "DISPLAY")
    yield mgr, ipc, {**mgr.client_env, "DISPLAY": display}
    ipc.close()
    mgr.stop()


@pytest.fixture
def xterm(session):
    mgr, ipc, env = session
    procs = []

    def start(geometry):
        name = f"pos{len(procs)}"
        procs.append(subprocess.Popen(
            ["xterm", "-title", name, "-geometry", geometry, "-e",
             "sleep", "60"], env=env,
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        win = lambda: next((w for w in ipc.get_windows()
                            if w["title"] == name), None)
        wait_for(win, f"{name} opens")
        time.sleep(0.3)
        return name, win

    yield start
    for p in procs:
        p.terminate()
        p.wait(timeout=5)


def extents(env, name):
    out = subprocess.run(["xprop", "-name", name, "_NET_FRAME_EXTENTS"],
                         env=env, capture_output=True, text=True).stdout
    return [int(n) for n in re.findall(r"\d+", out.partition("=")[2])]


def frame_of(win):
    """left, right, top, bottom"""
    f = win["frame"]
    return f["width"] - win["width"], f["height"] - win["height"]


def test_the_frame_size_is_told(session, xterm):
    _, ipc, env = session

    def supported():
        return subprocess.run(["xprop", "-root", "_NET_SUPPORTED"], env=env,
                              capture_output=True, text=True).stdout

    # (xprop may be what XWayland is started for, and be early)
    wait_for(lambda: "_NET_FRAME_EXTENTS" in supported(), "it is listed")
    assert "_NET_WM_STATE" in supported(), "and what wlroots does"

    name, win = xterm("40x10+300+200")
    left, right, top, bottom = extents(env, name)
    assert (left + right, top + bottom) == frame_of(win())
    assert top > left, "the titlebar"

    ipc.command("SetDecor NONE")
    wait_for(lambda: extents(env, name) == [0, 0, 0, 0], "no frame")


@pytest.mark.parametrize("geometry, gravity", [
    ("40x10+300+200", "NorthWest"), ("40x10-50+70", "NorthEast"),
    ("40x10+60-80", "SouthWest"), ("40x10-0-0", "SouthEast")])
def test_a_position_is_the_frames(session, xterm, geometry, gravity):
    _, _, env = session
    name, win = xterm(geometry)
    hints = subprocess.run(["xprop", "-name", name, "WM_NORMAL_HINTS"],
                           env=env, capture_output=True, text=True).stdout
    assert f"window gravity: {gravity}" in hints
    x, y = map(int, re.search(r"specified location: (\d+), (\d+)",
                              hints).groups())
    left, right, top, bottom = extents(env, name)
    if "East" in gravity:
        x -= left + right
    if "South" in gravity:
        y -= top + bottom
    f = win()["frame"]
    assert (f["x"], f["y"]) == (x, y)
