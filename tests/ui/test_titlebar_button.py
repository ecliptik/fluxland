"""A titlebar button acts when it is let go over it, however far the pointer
went meanwhile (FbTk::Button), and does nothing when let go elsewhere."""

import subprocess
import time

import pytest

from lib.compositor import CompositorManager
from lib.input_driver import _find_test_pointer
from lib.ipc_client import FluxlandIPC

pytestmark = pytest.mark.skipif(
    not _find_test_pointer(), reason="fluxland-test-pointer is not built")


@pytest.fixture(scope="module")
def comp():
    mgr = CompositorManager()
    mgr.start(config_set="default", headless=True, init_extra=[
        "session.screen0.titlebar.right: Close"])
    yield mgr
    mgr.stop()


@pytest.mark.parametrize("start, end, closes", [
    ((8, 8), (8, 8), True),
    ((12, 11), (8, 8), True),    # over the button all the way: 5 pixels
    ((8, 8), (60, 60), False),   # let go in the window
    ((40, 8), (8, 8), False),    # pressed on the title
])
def test_close_button(comp, start, end, closes):
    ipc = FluxlandIPC(socket_path=comp.socket_path)
    try:
        ipc.command("Exec foot --app-id closeButton -W 60x15")
        deadline = time.monotonic() + 5
        win = None
        while time.monotonic() < deadline:
            win = ipc.get_window_by_app_id("closeButton")
            if win and win["width"] > 0:
                break
            time.sleep(0.1)
        assert win, "the window did not open"
        ipc.command("MoveTo 200 150")
        time.sleep(0.4)
        f = ipc.get_window_by_app_id("closeButton")["frame"]
        right, top = f["x"] + f["width"], f["y"]
        subprocess.run(
            [_find_test_pointer(), "move", str(right - start[0]),
             str(top + start[1]), "press", "1", "sleep", "60", "to",
             str(right - end[0]), str(top + end[1]), "sleep", "60",
             "release", "1"], env=comp.client_env, check=True)
        time.sleep(0.6)
        assert (ipc.get_window_by_app_id("closeButton") is None) == closes
    finally:
        ipc.command("CloseAllWindows")
        time.sleep(0.4)
        ipc.close()
