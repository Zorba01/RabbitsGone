#!/usr/bin/env python3
"""Copies the number in the VERSION file into recomp/runtime/version.h.

Usage: python3 recomp/tools/set_version.py [--check]

--check changes nothing and fails if version.h doesn't match VERSION.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
version = (ROOT / "VERSION").read_text().strip()
if not re.fullmatch(r"\d+\.\d+\.\d+(-[0-9A-Za-z.]+)?", version):
    raise SystemExit(f"VERSION says {version!r}, which isn't a number such as 0.1.0")
header = ROOT / "recomp/runtime/version.h"
text = header.read_text()
updated = re.sub(r'(#define APP_VERSION ")[^"]*(")', lambda m: m.group(1) + version + m.group(2), text)
if "--check" in sys.argv:
    if updated != text:
        raise SystemExit(f"version.h is out of date: run python3 recomp/tools/set_version.py ({version})")
else:
    header.write_text(updated)
    print(f"version.h now says {version}")
