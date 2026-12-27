"""Exercise the isolated panel with Windows UI Automation active. No game host."""

import ctypes
from ctypes import wintypes
import queue
import subprocess
import sys
import threading
import time


user = ctypes.windll.user32
user.SetProcessDPIAware()


def find_panel(pid):
    owner = wintypes.DWORD()
    rect = wintypes.RECT()
    user.FindWindowExW.restype = wintypes.HWND
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        hwnd = None
        while True:
            hwnd = user.FindWindowExW(None, wintypes.HWND(hwnd), None, None)
            if not hwnd:
                break
            window = wintypes.HWND(hwnd)
            user.GetWindowThreadProcessId(window, ctypes.byref(owner))
            if owner.value == pid and user.IsWindowVisible(window):
                if user.GetClientRect(window, ctypes.byref(rect)) and rect.right > 300:
                    return window, rect.right / 600
        time.sleep(0.05)
    raise RuntimeError("Panel did not open")


def exercise(panel):
    commands = queue.Queue()

    def read_commands():
        for line in panel.stdout:
            if line.strip() in ("launch", "cancel"):
                commands.put(line.strip())
        commands.put("disconnected")

    threading.Thread(target=read_commands, daemon=True).start()
    window, scale = find_panel(panel.pid)

    def post(message, wp=0, lp=0):
        assert panel.poll() is None, "Panel exited unexpectedly"
        user.PostMessageW(window, message, wp, lp)
        time.sleep(0.035)

    def click(x, y):
        point = round(x * scale) | (round(y * scale) << 16)
        post(0x200, 0, point)
        post(0x201, 1, point)
        post(0x202, 0, point)

    def progress(label):
        panel.stdin.write("LAUNCH\t" + label.encode("utf-16be").hex() + "\n")
        panel.stdin.flush()
        time.sleep(0.2)

    # WM_GETOBJECT / UiaRootObjectId activates AccessKit even without a screen reader.
    time.sleep(0.5)
    user.SendMessageW(window, 0x003D, 0, -25)
    time.sleep(0.3)
    for i in range(10):
        post(0x0007)  # WM_SETFOCUS
        click(520, 141)
        assert commands.get(timeout=2) == "launch"
        progress("1/2")
        click(520, 141)
        assert commands.empty(), "Repeated click while busy"
        post(0x0008)  # WM_KILLFOCUS as a game takes focus
        post(0x02A3)  # WM_MOUSELEAVE
        progress("2/2")
        if i % 2:
            post(0x0007)
            click(440, 319)
            assert commands.get(timeout=2) == "cancel"
        progress("")
        post(0x0007)
        user.SendMessageW(window, 0x003D, 0, -25)
    panel.stdin.write("QUIT\n")
    panel.stdin.flush()
    assert panel.wait(timeout=5) == 0


if __name__ == "__main__":
    with subprocess.Popen([sys.argv[1], "--slint-panel"], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True, encoding="ascii") as process:
        try:
            exercise(process)
        finally:
            if process.poll() is None:
                process.terminate()
    print("PASS 10 panel launches with UI Automation, repeated clicks and cancellation")
