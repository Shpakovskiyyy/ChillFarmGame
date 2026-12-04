"""Shared image checks for Codex verification commands. Exit 0 = every matched file passes.

python .claude/scripts/check_images.py "Art/Generated/T-008/cutouts/*.png" --count 6 --size 1024x1024 --mode RGBA --transparent
"""
import argparse
import glob
import sys

try:
    from PIL import Image
except ImportError:
    # The Codex sandbox cannot see the user's site-packages; it has its own copy.
    sys.path.append(r"W:\Dev\_codex_pylib")
    from PIL import Image


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("patterns", nargs="+")
    parser.add_argument("--count", type=int, help="exact number of files expected")
    parser.add_argument("--size", help="WxH, e.g. 1024x1024")
    parser.add_argument("--mode", help="PIL mode, e.g. RGBA")
    parser.add_argument("--transparent", action="store_true", help="corners transparent, content not empty")
    args = parser.parse_args()

    files = sorted({f for p in args.patterns for f in glob.glob(p, recursive=True)})
    errors = []
    if not files:
        errors.append("no files matched")
    if args.count is not None and len(files) != args.count:
        errors.append(f"expected {args.count} files, found {len(files)}")

    for path in files:
        with Image.open(path) as image:
            if args.size and f"{image.width}x{image.height}" != args.size:
                errors.append(f"{path}: size {image.width}x{image.height}, expected {args.size}")
            if args.mode and image.mode != args.mode:
                errors.append(f"{path}: mode {image.mode}, expected {args.mode}")
            if args.transparent:
                alpha = image.convert("RGBA").getchannel("A")
                corners = [(0, 0), (image.width - 1, 0), (0, image.height - 1), (image.width - 1, image.height - 1)]
                if any(alpha.getpixel(c) > 8 for c in corners):
                    errors.append(f"{path}: corners are not transparent")
                if alpha.getbbox() is None:
                    errors.append(f"{path}: image is empty")

    for error in errors[:15]:
        print(error)
    print(f"{len(files)} files, {len(errors)} errors")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
