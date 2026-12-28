"""The cursor's image: a corner over a window's grips, the arrow over the rest
of its frame, the client's own over its surface -- also once a move or a
resize is over."""

import os
import subprocess
import time

import pytest
from PIL import Image

from lib.compositor import CompositorManager
from lib.input_driver import _find_test_pointer
from lib.ipc_client import FluxlandIPC

SETTLE = 0.4
HALF = 16  # of the square around the pointer that is compared

pytestmark = pytest.mark.skipif(
    not _find_test_pointer(), reason="fluxland-test-pointer is not built")


@pytest.fixture(scope="module")
def comp():
    mgr = CompositorManager()
    mgr.start(config_set="default", headless=True, init_extra=[
        "session.screen0.toolbar.visible: false",
        "session.screen0.opaqueResize: true",
    ])
    with open(os.path.join(mgr.config_dir, "keys"), "w") as f:
        f.write("OnRightGrip Move1 :StartResizing bottomright\n"
                "OnTitlebar Move1 :StartMoving\n")
    client = FluxlandIPC(socket_path=mgr.socket_path)
    client.command("Reconfigure")
    client.close()
    time.sleep(SETTLE)
    yield mgr
    mgr.stop()


def pointer(comp, *args):
    subprocess.run([_find_test_pointer(), *map(str, args)],
                   env=comp.client_env, check=True)
    time.sleep(0.2)


def shot(comp, tmp_path):
    path = str(tmp_path / "shot.png")
    subprocess.run(["grim", "-c", path], env=comp.client_env, check=True)
    return Image.open(path).convert("RGB")


def cursor_at(comp, tmp_path, x, y, without):
    """The pixels the cursor covers at (x, y), as offsets from it: where the
    screen differs from without, the screen with the pointer elsewhere."""
    now = shot(comp, tmp_path).load()
    before = without.load()
    return frozenset((i, j) for i in range(-HALF, HALF)
                     for j in range(-HALF, HALF)
                     if now[x + i, y + j] != before[x + i, y + j])


def same(a, b):
    """A black outline doesn't show over a black desktop: what shows of the
    one that shows less is in the other."""
    return len(a & b) > 0.8 * min(len(a), len(b))


def test_cursor_over_a_window(comp, tmp_path):
    ipc = FluxlandIPC(socket_path=comp.socket_path)
    try:
        ipc.command("Exec foot --app-id cursorImage -W 60x15")
        deadline = time.monotonic() + 5
        win = None
        while time.monotonic() < deadline:
            win = ipc.get_window_by_app_id("cursorImage")
            if win and win["width"] > 0:
                break
            time.sleep(0.1)
        assert win, "the window did not open"
        ipc.command("MoveTo 200 150")
        time.sleep(SETTLE)
        f = ipc.get_window_by_app_id("cursorImage")["frame"]
        right, bottom = f["x"] + f["width"], f["y"] + f["height"]

        pointer(comp, "move", 20, 20)
        without = shot(comp, tmp_path)

        def at(x, y):
            pointer(comp, "move", x, y)
            return cursor_at(comp, tmp_path, x, y, without)

        desktop = at(right + 100, bottom + 100)
        assert desktop, "the screenshots don't have the cursor"
        text = at(f["x"] + 100, f["y"] + 100)
        grip = at(right - 6, bottom - 3)
        assert not same(desktop, text)
        assert not same(desktop, grip)
        assert not same(text, grip)
        # From the text's cursor to the frame
        x, y = f["x"] + f["width"] // 2, f["y"] + 8
        pointer(comp, "move", x, y + 80, "sleep", "100", "to", x, y)
        assert same(cursor_at(comp, tmp_path, x, y, without), desktop)

        # Resizing, past the grip, and once it is over
        x, y = right + 30, bottom + 30
        drag = subprocess.Popen(
            [_find_test_pointer(), "move", str(right - 6), str(bottom - 3),
             "press", "1", "sleep", "50", "to", str(right + 20),
             str(bottom + 20), "sleep", "50", "to", str(x), str(y),
             "sleep", "900", "release", "1"], env=comp.client_env)
        time.sleep(0.6)
        assert same(cursor_at(comp, tmp_path, x, y, without), grip)
        drag.wait()
        time.sleep(0.2)
        assert same(cursor_at(comp, tmp_path, x, y, without), desktop)
    finally:
        ipc.command("CloseAllWindows")
        ipc.close()
