"""Exercise the live host protocol using only a named synthetic client."""

import ctypes
import os
import queue
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path


def encode(value):
    data = value.encode("utf-16le")
    return "".join(f"{int.from_bytes(data[i:i + 2], 'little'):04x}" for i in range(0, len(data), 2))


def decode(value):
    return b"".join(int(value[i:i + 4], 16).to_bytes(2, "little")
                    for i in range(0, len(value), 4)).decode("utf-16le")


def cancel_close_prompt(pid):
    # Never interact with another instance or the real game.
    user = ctypes.windll.user32
    owner = ctypes.c_ulong()
    user.FindWindowExW.restype = ctypes.c_void_p
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        previous = None
        while True:
            handle = user.FindWindowExW(None, ctypes.c_void_p(previous), "#32770", "鼠卫兵 · 关闭游戏")
            if not handle:
                break
            previous = handle
            window = ctypes.c_void_p(handle)
            user.GetWindowThreadProcessId(window, ctypes.byref(owner))
            if owner.value == pid and user.IsWindowVisible(window):
                default = user.SendMessageW(window, 0x0400, 0, 0) & 0xffff  # DM_GETDEFID
                user.PostMessageW(window, 0x0010, 0, 0)  # WM_CLOSE
                assert default == 7, f"Expected IDNO, got {default}"
                return
        time.sleep(0.05)
    raise RuntimeError("Missing close confirmation")


def run(host, probe, scratch):
    with tempfile.TemporaryDirectory(dir=scratch) as folder:
        folder = Path(folder)
        image = folder / "swb-slint-fixture-01.exe"
        shutil.copyfile(probe, image)
        # Match the same DPI compatibility mode used by normal one-click launch.
        environment = {key: value for key, value in os.environ.items() if key.lower() != "__compat_layer"}
        environment["__COMPAT_LAYER"] = "HIGHDPIAWARE"
        fixture = subprocess.Popen([str(image), "--startup-fixture", str(folder / "window.txt")], env=environment)
        backend = subprocess.Popen(
            [str(host), "--slint-host", "--slint-test-dir", str(folder)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="ascii",
        )
        messages = queue.Queue()

        def read_messages():
            for line in backend.stdout:
                messages.put(line.rstrip("\r\n").split("\t"))
            messages.put(None)

        threading.Thread(target=read_messages, daemon=True).start()

        def send(*fields):
            backend.stdin.write("\t".join(fields) + "\n")
            backend.stdin.flush()

        def expect(predicate, label):
            deadline = time.monotonic() + 5
            observed = []
            while time.monotonic() < deadline:
                try:
                    msg = messages.get(timeout=max(0.01, deadline - time.monotonic()))
                except queue.Empty:
                    break
                if msg is None:
                    raise RuntimeError("Host exited while waiting for " + label)
                if predicate(msg):
                    return msg
                if msg[0] == "STATUS":
                    observed.append(decode(msg[1]))
                if msg[0] == "ROW":
                    observed.append((decode(msg[3]), decode(msg[4]), msg[6]))
            raise RuntimeError(f"Timed out waiting for {label}: {observed!a}")

        try:
            config = expect(lambda m: m[0] == "SETTINGS", "settings")
            expect(lambda m: m == ["LAUNCH", ""], "idle launch state")
            send("fill")
            expect(lambda m: m[0:2] == ["MODE", "1"], "persistent fill mode")
            send("append")
            expect(lambda m: m[0:2] == ["MODE", "0"], "append mode")
            send("path-check", encode(str(image)))
            expect(lambda m: m == ["PATH", encode(str(image)), "1"], "valid launch path")
            launcher = folder / "Launch.exe"
            shutil.copyfile(probe, launcher)
            send("path-check", encode(str(launcher)))
            expect(lambda m: m == ["PATH", encode(str(launcher)), "0"], "launcher missing its direct entry")
            time.sleep(1)  # Let the test fixture finish its scheduled initial resize.
            send("refresh")
            row = expect(lambda m: m[0] == "ROW", "synthetic client")
            key = row[1]
            assert "多开测试窗口" in decode(row[2])
            assert decode(row[2]).startswith("1 · ")
            another = subprocess.Popen([str(image), "--startup-fixture", str(folder / "second.txt")], env=environment)
            try:
                second = expect(lambda m: m[0] == "ROW" and m[1] != key, "automatic client detection")
                send("move", second[1], "-1")
                expect(lambda m: m[0] == "ROW" and m[1] == second[1] and decode(m[2]).startswith("1 · "), "reorder clients")
                expect(lambda m: m[0] == "END", "end reordered snapshot")
                send("profiles")
                expect(lambda m: m[0] == "SLOTS" and len(m) == 6, "profile manager")
                send("tools")
                expect(lambda m: m[0] == "OPTIONS" and "智能静音" in decode(m[1]), "preferences")
                send("tool:13")
                expect(lambda m: m == ["THEME", "3"], "blue theme")
            finally:
                if another.poll() is None:
                    another.terminate()
                another.wait(timeout=5)
            expect(lambda m: m[0] == "ROWS", "automatic client removal")
            expect(lambda m: m[0] == "END", "automatic list update complete")
            send("select", key, "0")
            send("refresh")
            expect(lambda m: m[0] == "ROW" and m[1] == key and m[6] == "0", "selection")
            send("select", key, "1")
            fields = config[1:8]
            fields[3], fields[4] = encode("960"), encode("540")
            send("settings", *fields, "1", "0")
            send("resize")
            expect(lambda m: m[0] == "ROW" and m[1] == key and decode(m[4]) == "960 × 540", "real window resize")
            send("arrange")
            expect(lambda m: m[0] == "STATUS" and "排列完成" in decode(m[1]), "arrangement")
            send("tool:33")
            expect(lambda m: m[0] == "STATUS" and "请求恢复 1" in decode(m[1]), "undo arrangement")
            send("tool:12")
            expect(lambda m: m == ["THEME", "1"], "dark theme")
            send("batch:0")
            cancel_close_prompt(backend.pid)
            send("refresh")
            expect(lambda m: m[0] == "ROW" and m[1] == key, "client preserved after cancel")
            send("volume", key + "-stale", "35")
            expect(lambda m: m[0] == "STATUS" and "身份已改变" in decode(m[1]), "stale identity rejection")
            send("volume", key, "101")
            expect(lambda m: m[0] == "STATUS" and "0–100" in decode(m[1]), "volume bounds")
            send("hide")
            expect(lambda m: m[0] == "ROW" and m[1] == key and decode(m[3]) == "已隐藏", "hide")
            send("show")
            expect(lambda m: m[0] == "ROW" and m[1] == key and decode(m[3]) == "显示中", "restore")
            # The probe exits without a window when invoked without arguments.
            # Exclude the existing fixture so a Wednesday run stays single-client.
            fields[0], fields[1], fields[6] = encode(str(image)), encode("1"), encode("__swb_empty_test__")
            send("settings", *fields, "1", "0")
            send("launch")
            expect(lambda m: m == ["LAUNCH", encode("等待窗口就绪")], "waiting for the launched probe")
            send("cancel")
            expect(lambda m: m == ["LAUNCH", ""], "launch button restored")
            expect(lambda m: m[0] == "STATUS" and "已取消剩余启动" in decode(m[1]), "cancel confirmation")
            backend.stdin.close()
            assert backend.wait(timeout=5) == 0
            assert fixture.poll() is None
            print("PASS settings, launch readiness, selection, real resize, stale identity, bounds, hide, restore, launch cancellation and graceful shutdown")
        finally:
            if not backend.stdin.closed:
                backend.stdin.close()
            try:
                backend.wait(timeout=5)
            except subprocess.TimeoutExpired:
                backend.kill()  # Test process only.
                backend.wait()
            if fixture.poll() is None:
                fixture.terminate()  # The explicitly spawned synthetic fixture only.
                fixture.wait(timeout=5)


if __name__ == "__main__":
    if os.name != "nt":
        raise SystemExit("Windows only")
    run(*(Path(arg).resolve() for arg in sys.argv[1:]))
