"""Resizing a window by dragging its grip (OnRightGrip Move1
:StartResizing NearestCorner, as in the default keys): the dragged corner
follows the pointer, nothing jumps."""

import os
import time

import pytest

from lib.compositor import CompositorManager
from lib.input_driver import InputDriver, _find_test_pointer
from lib.ipc_client import FluxlandIPC

SETTLE = 0.4

pytestmark = pytest.mark.skipif(
    not _find_test_pointer(), reason="fluxland-test-pointer is not built")


@pytest.fixture(scope="module")
def comp():
    mgr = CompositorManager()
    mgr.start(config_set="default", headless=True, init_extra=[
        "session.screen0.opaqueResize: true",
        "session.screen0.edgeResizeSnapThreshold: 0",
    ])
    with open(os.path.join(mgr.config_dir, "keys"), "w") as f:
        f.write("OnRightGrip Move1 :StartResizing NearestCorner\n")
    client = FluxlandIPC(socket_path=mgr.socket_path)
    client.command("Reconfigure")
    client.close()
    time.sleep(SETTLE)
    yield mgr
    mgr.stop()


def test_grip_drag_follows_the_pointer(comp):
    ipc = FluxlandIPC(socket_path=comp.socket_path)
    try:
        ipc.command("Exec foot --app-id gripResize -W 50x10")
        deadline = time.monotonic() + 4
        win = None
        while time.monotonic() < deadline:
            win = ipc.get_window_by_app_id("gripResize")
            if win and win["width"] > 0:
                break
            time.sleep(0.1)
        assert win, "the window did not open"
        ipc.command("MoveTo 40 40")
        time.sleep(SETTLE)
        before = ipc.get_window_by_app_id("gripResize")["frame"]

        # The bottom-right grip; the drag's first move starts the resize
        # (Move1), its second (80, 50) resizes
        gx = before["x"] + before["width"] - 3
        gy = before["y"] + before["height"] - 2
        InputDriver(env=comp.client_env).drag(gx, gy, gx + 160, gy + 100)
        time.sleep(SETTLE)
        after = ipc.get_window_by_app_id("gripResize")["frame"]

        # Within foot's character cell steps; the bug added the window's
        # own position, hundreds of pixels
        assert (after["x"], after["y"]) == (before["x"], before["y"])
        assert 70 <= after["width"] - before["width"] <= 90, (before, after)
        assert 30 <= after["height"] - before["height"] <= 70, (before, after)
    finally:
        ipc.command("CloseAllWindows")
        ipc.close()


def test_grip_margin(comp):
    """gripMargin: the corner is taken from outside the window too, and from
    there the window under it isn't."""
    ipc = FluxlandIPC(socket_path=comp.socket_path)
    init = os.path.join(comp.config_dir, "init")
    with open(init) as f:
        before_init = f.read()
    try:
        def open_window(app_id, size):
            ipc.command(f"Exec foot --app-id {app_id} -W {size}")
            deadline = time.monotonic() + 4
            while time.monotonic() < deadline:
                win = ipc.get_window_by_app_id(app_id)
                if win and win["width"] > 0:
                    return
                time.sleep(0.1)
            pytest.fail("the window did not open")

        def frame(app_id):
            return ipc.get_window_by_app_id(app_id)["frame"]

        open_window("under", "90x24")
        ipc.command("MoveTo 40 40")
        open_window("over", "40x8")
        ipc.command("MoveTo 80 80")
        time.sleep(SETTLE)

        def drag():
            f = frame("over")
            x, y = f["x"] + f["width"] + 5, f["y"] + f["height"] + 5
            InputDriver(env=comp.client_env).drag(x, y, x + 160, y + 100)
            time.sleep(SETTLE)

        over, under = frame("over"), frame("under")
        drag()
        assert frame("over") == over
        ipc.command("Raise")

        with open(init, "a") as f:
            f.write("\nsession.screen0.gripMargin: 8\n")
        ipc.command("Reconfigure")
        time.sleep(SETTLE)
        # Over again, if the drag before raised the one under it
        if ipc.get_focused_window()["app_id"] != "over":
            ipc.command("NextWindow")
            time.sleep(SETTLE)
        assert ipc.get_focused_window()["app_id"] == "over"
        drag()
        after = frame("over")
        assert (after["x"], after["y"]) == (over["x"], over["y"])
        assert 70 <= after["width"] - over["width"] <= 90, (over, after)
        assert 30 <= after["height"] - over["height"] <= 70, (over, after)
        assert frame("under") == under
    finally:
        with open(init, "w") as f:
            f.write(before_init)
        ipc.command("Reconfigure")
        ipc.command("CloseAllWindows")
        ipc.close()
