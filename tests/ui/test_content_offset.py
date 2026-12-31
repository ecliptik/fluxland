"""The client's surface stays where its frame, as it is now, has it: when
SetDecor or a [Deco] rule takes the frame off, and with a style of another
titlebar height."""

import io
import subprocess
import time

import pytest
from PIL import Image, ImageChops

from lib.compositor import CompositorManager
from lib.ipc_client import FluxlandIPC

COLOR = (0x12, 0xe0, 0x56)
FOOT = "foot -o colors-dark.background=12e056 -o colors.background=12e056 " \
    "-o csd.preferred=server --app-id {}"


@pytest.fixture
def session():
    mgr = CompositorManager()
    mgr.start(config_set="default", headless=True)
    ipc = FluxlandIPC(socket_path=mgr.socket_path)
    yield mgr, ipc
    ipc.close()
    mgr.stop()


def wait_for(check, what, timeout=6):
    deadline = time.monotonic() + timeout
    value = check()
    while not value and time.monotonic() < deadline:
        time.sleep(0.1)
        value = check()
    assert value, what
    return value


def drawn_at(mgr):
    """The top left corner of what has the client's color"""
    png = subprocess.run(["grim", "-"], env=mgr.client_env, check=True,
                         capture_output=True).stdout
    im = Image.open(io.BytesIO(png)).convert("RGB")
    r, g, b = (band.point([255 if v == c else 0 for v in range(256)])
               for band, c in zip(im.split(), COLOR))
    box = ImageChops.darker(ImageChops.darker(r, g), b).getbbox()
    return box and box[:2]


def open_colored(ipc, command, app_id):
    ipc.command(f"Exec {command}")

    def ready():
        win = ipc.get_window_by_app_id(app_id)
        return win if win and win["width"] > 0 else None
    return wait_for(ready, f"{app_id} opens")


def expect_drawn(mgr, at, what):
    wait_for(lambda: drawn_at(mgr) == at,
             f"{what}: at {at}, drawn at {drawn_at(mgr)}", 3)


def style_with_font(path, size):
    with open(path, "w") as f:
        f.write("window.title.focus: Flat Solid\n"
                "window.title.unfocus: Flat Solid\n"
                f"window.font: Sans-{size}\n"
                "window.borderWidth: 1\n")
    return path


def test_set_decor_puts_the_content_at_the_corner(session):
    mgr, ipc = session
    win = open_colored(ipc, FOOT.format("decorOff"), "decorOff")
    ipc.command("MoveTo 200 100", window=win["id"])
    wait_for(lambda: (drawn_at(mgr) or (0, 0))[1] > 100, "under a titlebar")
    framed = drawn_at(mgr)

    ipc.command("SetDecor NONE", window=win["id"])
    expect_drawn(mgr, (200, 100), "no frame")
    ipc.command("MoveTo 220 130", window=win["id"])
    expect_drawn(mgr, (220, 130), "no frame, moved")

    ipc.command("MoveTo 200 100", window=win["id"])
    ipc.command("SetDecor NORMAL", window=win["id"])
    expect_drawn(mgr, framed, "the frame back")

    # fullscreen, the frame changes unseen and is right after it
    ipc.command("Fullscreen", window=win["id"])
    expect_drawn(mgr, (0, 0), "fullscreen")
    ipc.command("SetDecor NONE", window=win["id"])
    time.sleep(0.3)
    expect_drawn(mgr, (0, 0), "fullscreen, SetDecor")
    ipc.command("Fullscreen", window=win["id"])
    expect_drawn(mgr, (200, 100), "back from fullscreen")


def test_deco_rule_puts_the_content_at_the_corner(session):
    mgr, ipc = session
    with open(f"{mgr.config_dir}/apps", "w") as f:
        f.write("[app] (class=ruleOff)\n  [Deco] {NONE}\n"
                "  [Position] (UPPERLEFT) {150 90}\n[end]\n")
    win = open_colored(ipc, FOOT.format("ruleOff"), "ruleOff")
    expect_drawn(mgr, (win["x"], win["y"]), "[Deco] {NONE}")


def test_style_of_another_titlebar_height(session, tmp_path):
    mgr, ipc = session
    small = style_with_font(tmp_path / "small", 8)
    large = style_with_font(tmp_path / "large", 30)
    ipc.command(f"SetStyle {small}")
    win = open_colored(ipc, FOOT.format("styled"), "styled")
    ipc.command("MoveTo 200 100", window=win["id"])

    def frame_top():
        w = ipc.get_window_by_app_id("styled")
        return w["frame"]["height"] - w["height"]
    wait_for(lambda: (drawn_at(mgr) or (0, 0))[1] > 100, "drawn")
    small_at, small_frame = drawn_at(mgr), frame_top()
    ipc.command(f"SetStyle {large}")
    grown = wait_for(lambda: frame_top() - small_frame, "a larger titlebar")
    expect_drawn(mgr, (small_at[0], small_at[1] + grown), "larger titlebar")
