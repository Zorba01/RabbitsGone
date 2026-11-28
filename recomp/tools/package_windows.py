#!/usr/bin/env python3
"""Packs the Windows app into dist/RabbitsGone/, a folder that runs by itself.

Usage: recomp/tools/package_windows.py [--game games/<ID>.wrd]

The folder holds RabbitsGone.exe, the DLLs it loads, the translator and runtime sources
that "Add Game.cmd" needs to turn a player's own disc into a game, and a README. It holds
no game data. --game also copies a game image you made yourself into games/, for testing
on your own computer; dist/ is ignored by git.
"""
import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RECOMP = ROOT / "recomp"
DIST = ROOT / "dist" / "RabbitsGone"
MSYS2_BIN = Path("C:/msys64/clang64/bin")
SYSTEM_DLLS = re.compile(r"^(KERNEL32|WINMM|vulkan-1|api-ms-win-.*|ntdll|USER32|GDI32|SHELL32|ADVAPI32|msvcrt|WS2_32|IPHLPAPI|ole32|OLEAUT32|SETUPAPI|IMM32|VERSION|combase|bcrypt|CFGMGR32|Secur32|WINMM|dxgi|d3d11)\.dll$", re.I)


def dll_names(path):
    objdump = MSYS2_BIN / "llvm-objdump.exe"
    out = subprocess.run([str(objdump), "-p", str(path)], capture_output=True, text=True).stdout
    return re.findall(r"DLL Name: (\S+)", out)


def needed_dlls(binary):
    found, queue = {}, [binary]
    while queue:
        for name in dll_names(queue.pop()):
            if name in found or SYSTEM_DLLS.match(name) or not (MSYS2_BIN / name).is_file():
                continue
            found[name] = MSYS2_BIN / name
            queue.append(found[name])
    return found


def main():
    parser = argparse.ArgumentParser(description="Pack the Windows app.")
    parser.add_argument("--game", type=Path, help="also copy this game image you made, for testing here")
    options = parser.parse_args()
    exe = RECOMP / "build" / "RabbitsGone.exe"
    if not exe.is_file():
        sys.exit(f"{exe} isn't built; run recomp/tools/add_game.py first")
    shutil.rmtree(DIST, ignore_errors=True)
    DIST.mkdir(parents=True)
    shutil.copy2(exe, DIST)
    for name, path in needed_dlls(exe).items():
        shutil.copy2(path, DIST / name)
    for source in (RECOMP / "tools" / "windows_dist").iterdir():
        shutil.copy2(source, DIST / source.name)
    ignore = shutil.ignore_patterns("__pycache__", "*.pyc")
    for folder in ("translate", "runtime"):
        shutil.copytree(RECOMP / folder, DIST / "recomp" / folder, ignore=ignore)
    (DIST / "recomp" / "tools").mkdir()
    for source in (RECOMP / "tools").glob("*.py"):
        if source.name != "package_windows.py":
            shutil.copy2(source, DIST / "recomp" / "tools" / source.name)
    shutil.copy2(RECOMP / "README.md", DIST / "recomp" / "README.md")
    shutil.copytree(ROOT / "assets" / "steam", DIST / "steam-art")
    for name in ("LICENSE", "CREDITS.md"):
        shutil.copy2(ROOT / name, DIST / name)
    (DIST / "games").mkdir()
    if options.game:
        shutil.copy2(options.game, DIST / "games" / options.game.name)
    print(f"packed {DIST}")


if __name__ == "__main__":
    main()
