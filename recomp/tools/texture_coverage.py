#!/usr/bin/env python3
"""Says how much of what the game draws is already in the disc scan.

    python3 texture_coverage.py <disc dump> <runtime dump>

The disc dump comes from extract_textures.py; the runtime dump from a run with
WII_RECOMP_TEXTURE_DUMP=<folder>. Names are <width>x<height>_<format>_<hash>.png, so a
picture drawn in the game is replaceable from the first frame when its name is in the
disc dump. Sizes that keep changing (copies of the screen, video frames) are
drawn each frame and can't be known ahead; the runtime dump leaves those out.
"""
import os
import sys
from collections import Counter


def main():
    disc = set(os.listdir(sys.argv[1]))
    run = [n for n in os.listdir(sys.argv[2]) if n.endswith(".png")]
    hit = [n for n in run if n in disc]
    missed = Counter("_".join(n.split("_")[:2]) for n in run if n not in disc)
    print(f"disc scan: {len(disc)} pictures; drawn in the run: {len(run)}; found ahead: {len(hit)} ({100 * len(hit) // max(1, len(run))}%)")
    for kind, count in missed.most_common(10):
        print(f"  not on the disc scan: {count} x {kind}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
