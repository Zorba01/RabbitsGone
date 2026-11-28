"""Makes a texture pack from textures dumped out of the player's own game.

  1. Run the game once with WII_RECOMP_TEXTURE_DUMP=<dumped> to collect its textures.
  2. python recomp/tools/make_texture_pack.py <dumped> <pack> [--scale 2|4]
  3. Run the game with WII_RECOMP_TEXTURE_PACK=<pack>.

Uses realesrgan-ncnn-vulkan when it is on PATH (or given with --upscaler); otherwise a
plain Lanczos resize, which only makes things bigger, not sharper. Keep both folders
outside the repo: they hold the game's pictures.
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("dumped", type=Path)
    parser.add_argument("pack", type=Path)
    parser.add_argument("--scale", type=int, choices=(2, 3, 4), default=2)
    parser.add_argument("--upscaler", default=shutil.which("realesrgan-ncnn-vulkan"))
    args = parser.parse_args()
    args.pack.mkdir(parents=True, exist_ok=True)
    if args.upscaler:
        result = subprocess.run([args.upscaler, "-i", str(args.dumped), "-o", str(args.pack), "-s", str(args.scale), "-f", "png"])
        return result.returncode
    try:
        from PIL import Image
    except ImportError:
        sys.exit("make_texture_pack: needs realesrgan-ncnn-vulkan on PATH or Pillow (pip install pillow)")
    done = 0
    sources = sorted(args.dumped.glob("*.png"))
    for number, source in enumerate(sources):
        print(f"@@ {number * 100 // max(len(sources), 1)} Upscaling pictures: {number} of {len(sources)}", flush=True)
        target = args.pack / source.name
        if target.exists():
            continue
        picture = Image.open(source).convert("RGBA")
        picture.resize((picture.width * args.scale, picture.height * args.scale), Image.LANCZOS).save(target)
        done += 1
    print(f"{done} textures written to {args.pack}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
