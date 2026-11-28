"""Start-up smoke test: the built program must open the game and keep drawing.

    python recomp/tools/smoke_start.py [folder holding RabbitsGone.exe and the .wrd] [seconds]

Starts the game, waits, and fails if it exits, never shows a picture, or stops showing
them. Run it before every release, on the packed folder (copy a .wrd in first).
"""
import glob
import os
import re
import subprocess
import sys
import tempfile
import time


def main():
    folder = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "dist/RabbitsGone")
    seconds = int(sys.argv[2]) if len(sys.argv) > 2 else 90
    wrds = glob.glob(os.path.join(folder, "*.wrd")) + glob.glob(os.path.join(folder, "games", "*.wrd"))
    exe = os.path.join(folder, "RabbitsGone.exe")
    if not os.path.exists(exe) or not wrds:
        print("smoke: needs RabbitsGone.exe and a .wrd in", folder)
        return 2
    env = dict(os.environ, WII_RECOMP_HANG_SECONDS="15")
    log = os.path.join(tempfile.gettempdir(), "smoke-start.log")
    with open(log, "w") as out:
        game = subprocess.Popen([exe, wrds[0]], cwd=folder, env=env, stderr=out)
        end = time.time() + seconds
        while time.time() < end and game.poll() is None:
            time.sleep(2)
        code = game.poll()
        if code is None:
            game.terminate()
    text = open(log, errors="replace").read()
    frames = [int(m) for m in re.findall(r"^frame (\d+):", text, re.M)]
    reports = glob.glob(os.path.join(folder, "diagnostics", "report-*"))
    problems = []
    if code is not None:
        problems.append("the game exited early with code %s" % code)
    if not frames:
        problems.append("no frame was ever reported")
    if reports:
        problems.append("the hang watchdog wrote %d report(s)" % len(reports))
    if problems:
        print("smoke: FAILED -", "; ".join(problems), "(log:", log + ")")
        return 1
    print("smoke: passed, %d frames in %d seconds" % (frames[-1], seconds))
    return 0


if __name__ == "__main__":
    sys.exit(main())
