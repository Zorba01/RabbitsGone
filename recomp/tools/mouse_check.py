#!/usr/bin/env python3
"""Mouse regression check for Windows: run before every release.

Starts the console with WII_RECOMP_MOUSE_LOG=1 and WII_RECOMP_ASPECT=Fill, moves the real
mouse over the window at several sizes (and after a fullscreen toggle), clicks both buttons,
and checks that the pointer the window hands to the game matches where the mouse is and that
A and B register. It needs a desktop session and the game window in front.

    python recomp\\tools\\mouse_check.py [path\\to\\RabbitsGone.exe] [game.wrd]
"""
import ctypes
import os
import re
import subprocess
import sys
import tempfile
import time
from ctypes import wintypes

user32 = ctypes.windll.user32
user32.SetProcessDPIAware()
SIZES = [(640, 480), (960, 540), (1280, 720), (1600, 700), (800, 900)]
TOLERANCE = 0.03


def find_window(pid):
    found = []
    callback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

    def each(hwnd, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            text = ctypes.create_unicode_buffer(64)
            user32.GetWindowTextW(hwnd, text, 64)
            if text.value.startswith("Rabbits Gone"):
                found.append(hwnd)
        return True

    user32.EnumWindows(callback(each), 0)
    return found[0] if found else None


def client_rect(hwnd):
    rect = wintypes.RECT()
    user32.GetClientRect(hwnd, ctypes.byref(rect))
    origin = wintypes.POINT(0, 0)
    user32.ClientToScreen(hwnd, ctypes.byref(origin))
    return origin.x, origin.y, rect.right, rect.bottom


def click(flag_down, flag_up):
    user32.mouse_event(flag_down, 0, 0, 0, 0)
    time.sleep(0.15)
    user32.mouse_event(flag_up, 0, 0, 0, 0)
    time.sleep(0.15)


def main():
    exe = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "dist/RabbitsGone/RabbitsGone.exe")
    wrd = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(exe), "RGWX41.wrd"))
    log_path = os.path.join(tempfile.gettempdir(), "mouse_check.log")
    env = dict(os.environ, WII_RECOMP_MOUSE_LOG="1")
    env.pop("WII_RECOMP_CONTROL", None)
    with open(log_path, "w") as log:
        process = subprocess.Popen([exe, wrd], cwd=os.path.dirname(exe), env=env, stderr=log)
    failures = []
    try:
        hwnd = None
        for _ in range(60):
            hwnd = find_window(process.pid)
            if hwnd:
                break
            time.sleep(0.5)
        if not hwnd:
            print("FAIL: no game window appeared")
            return 1
        user32.SetForegroundWindow(hwnd)
        time.sleep(30)  # Mouse events are ignored while the game is still booting.

        def read_log():
            with open(log_path, errors="replace") as f:
                return f.read()

        def check_here(label):
            x0, y0, w, h = client_rect(hwnd)
            for fx, fy in [(0.5, 0.5), (0.25, 0.75), (0.9, 0.1)]:
                before = len(read_log())
                user32.SetCursorPos(int(x0 + fx * w), int(y0 + fy * h))
                time.sleep(0.4)
                moves = re.findall(r"mouse: pointer (-?[\d.]+) (-?[\d.]+) player (-?\d+) window (\d+)x(\d+) picture ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+) at ([\d.]+) ([\d.]+)", read_log()[before:])
                moves = [m for m in moves if abs(float(m[9]) - fx * w) < 3 and abs(float(m[10]) - fy * h) < 3]
                if not moves:
                    failures.append(f"{label}: no pointer event at {fx},{fy}")
                    continue
                px, py, player = float(moves[-1][0]), float(moves[-1][1]), int(moves[-1][2])
                win_w, win_h, left, top, pic_w, pic_h = (float(v) for v in moves[-1][3:9])
                if abs(win_w - w) > 2 or abs(win_h - h) > 2:
                    failures.append(f"{label}: game sees window {win_w:.0f}x{win_h:.0f}, real {w}x{h}")
                    continue
                # The picture must sit centred in the window; the pointer is then measured within it.
                if abs(left * 2 + pic_w - win_w) > 2 or abs(top * 2 + pic_h - win_h) > 2:
                    failures.append(f"{label}: picture {left},{top},{pic_w},{pic_h} not centred in {win_w}x{win_h}")
                wx, wy = (fx * w - left) / pic_w * 2 - 1, (fy * h - top) / pic_h * 2 - 1
                wx, wy = max(-1, min(1, wx)), max(-1, min(1, wy))
                if player < 0 or abs(px - wx) > TOLERANCE or abs(py - wy) > TOLERANCE:
                    failures.append(f"{label}: at {fx},{fy} pointer {px},{py} player {player}, wanted {wx:.2f},{wy:.2f}")
            before = len(read_log())
            click(2, 4)
            click(8, 16)
            text = read_log()[before:]
            for name, number in (("A", 0), ("B", 1)):
                if not re.search(rf"mouse: button {number} down player 0", text):
                    failures.append(f"{label}: button {name} did not register")

        for width, height in SIZES:
            user32.SetWindowPos(hwnd, 0, 100, 100, width, height, 0x0004)
            time.sleep(2)
            check_here(f"{width}x{height}")
        user32.SetForegroundWindow(hwnd)
        user32.keybd_event(0x7A, 0, 0, 0)  # F11: full screen on, then off.
        user32.keybd_event(0x7A, 0, 2, 0)
        time.sleep(2)
        check_here("fullscreen")
        user32.keybd_event(0x7A, 0, 0, 0)
        user32.keybd_event(0x7A, 0, 2, 0)
        time.sleep(2)
        check_here("windowed again")
    finally:
        process.kill()
    for line in failures:
        print("FAIL:", line)
    print("mouse check:", "FAILED" if failures else "passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
