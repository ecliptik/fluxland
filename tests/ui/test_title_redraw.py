"""A new title draws only the text of the frame and the window's entry in the
iconbar: what is on the screen is what drawing all of it gives."""

import io
import os
import subprocess
import time

import pytest
from PIL import Image, ImageChops

from lib.compositor import CompositorManager
from lib.ipc_client import FluxlandIPC

STYLES = {
    "flat": "window.title.focus: Flat Solid\n"
            "window.title.focus.color: #303050\n",
    # The texture behind the text goes on under it, and the entries' borders
    # differ
    "gradient": "window.title.focus: Raised Gradient Diagonal\n"
                "window.title.focus.color: #304060\n"
                "window.title.focus.colorTo: #a0b0c0\n"
                "window.label.focus: ParentRelative\n"
                "window.roundCorners: TopLeft TopRight\n"
                "toolbar: Raised Gradient Vertical\n"
                "toolbar.color: #204020\n"
                "toolbar.colorTo: #80c080\n"
                "toolbar.iconbar.empty: ParentRelative\n"
                "toolbar.iconbar.focused: ParentRelative\n"
                "toolbar.iconbar.focused.borderWidth: 3\n"
                "toolbar.iconbar.focused.borderColor: #ff0000\n"
                "toolbar.iconbar.unfocused: ParentRelative\n"
                "toolbar.iconbar.unfocused.borderWidth: 1\n",
}
BLANK = "printf '\\033[?25l'; "


@pytest.fixture
def session():
    mgr = CompositorManager()
    mgr.start(config_set="default", headless=True,
              init_extra=["session.screen0.toolbar.tools: "
                          "iconbar, workspacename"])
    ipc = FluxlandIPC(socket_path=mgr.socket_path)
    yield mgr, ipc
    ipc.close()
    mgr.stop()


def wait_for(check, what, timeout=5):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if check():
            return
        time.sleep(0.05)
    raise AssertionError(what)


def shot(mgr):
    time.sleep(0.3)
    png = subprocess.run(["grim", "-"], env=mgr.client_env, check=True,
                         capture_output=True).stdout
    return Image.open(io.BytesIO(png)).convert("RGB")


def open_titled(mgr, ipc, name):
    """A window whose title is what is written in a file"""
    source = os.path.join(mgr.config_dir, name)
    set_title(mgr, name, name)
    script = os.path.join(mgr.config_dir, name + ".sh")
    with open(script, "w") as f:
        f.write(f"{BLANK}while :; do t=$(cat {source}); "
                "[ \"$t\" = \"$o\" ] || printf '\\033]0;%s\\007' \"$t\"; "
                "o=$t; sleep 0.05; done\n")
    ipc.command(f"Exec foot --app-id {name} sh {script}")
    wait_for(lambda: titled(ipc, name, name), f"{name} opens")


def set_title(mgr, name, title):
    path = os.path.join(mgr.config_dir, name)
    with open(path + ".new", "w") as f:
        f.write(title)
    os.rename(path + ".new", path)


def titled(ipc, name, title):
    win = ipc.get_window_by_app_id(name)
    return win is not None and win["title"] == title


def assert_same(a, b, what):
    box = ImageChops.difference(a, b).getbbox()
    assert box is None, f"{what}: differs in {box}"


@pytest.mark.parametrize("style, placement", [
    ("flat", "BottomCenter"), ("gradient", "TopCenter"),
    ("gradient", "LeftCenter")])
def test_a_title_is_drawn_as_a_whole_redraw_would(session, style, placement):
    mgr, ipc = session
    with open(os.path.join(mgr.config_dir, "init"), "a") as f:
        f.write(f"session.screen0.toolbar.placement: {placement}\n")
    ipc.command("Reconfigure")
    path = os.path.join(mgr.config_dir, "teststyle")
    with open(path, "w") as f:
        f.write(STYLES[style])
    ipc.command(f"SetStyle {path}")
    for name in ("one", "two", "three"):
        open_titled(mgr, ipc, name)
    before = shot(mgr)
    # The focused one, one that isn't, and one after the other
    for name, title in (("three", "a longer title than it was"),
                        ("two", "a very long title, " * 12), ("two", "x"),
                        ("one", "the first"), ("three", "3")):
        set_title(mgr, name, title)
        wait_for(lambda: titled(ipc, name, title.strip()) or
                 titled(ipc, name, title), f"{name} is {title}")
        after = shot(mgr)
        assert ImageChops.difference(before, after).getbbox(), "it is drawn"
        ipc.command("ReloadStyle")
        assert_same(after, shot(mgr), f"{name}: {title[:20]}")
        before = after


def test_the_title_of_a_tab_behind_is_drawn(session):
    mgr, ipc = session
    with open(os.path.join(mgr.config_dir, "apps"), "w") as f:
        f.write("[group]\n  [app] (name=tab.*)\n[end]\n")
    ipc.command("Reconfigure")
    open_titled(mgr, ipc, "taba")
    open_titled(mgr, ipc, "tabb")
    assert ipc.get_window_by_app_id("taba")["tab_group"]
    before = shot(mgr)
    behind = next(n for n in ("taba", "tabb")
                  if not ipc.get_window_by_app_id(n)["focused"])
    set_title(mgr, behind, "renamed behind")
    wait_for(lambda: titled(ipc, behind, "renamed behind"), "renamed")
    after = shot(mgr)
    assert ImageChops.difference(before, after).getbbox(), "it is drawn"
    ipc.command("ReloadStyle")
    assert_same(after, shot(mgr), "the tab behind")
