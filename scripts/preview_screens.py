"""Convert the screen previews written by `pio test -e native -f test_ui` to PNG.

Usage: python scripts/preview_screens.py [scale] [folder]

Needs the package pillow. Reads *.pbm from .pio/previews by default and writes a PNG next to each.
"""
import sys
from pathlib import Path

from PIL import Image


def main():
    scale = int(sys.argv[1]) if len(sys.argv) > 1 else 1
    folder = (Path(sys.argv[2]) if len(sys.argv) > 2
              else Path(__file__).resolve().parent.parent / ".pio" / "previews")
    sources = sorted(folder.glob("*.pbm"))
    if not sources:
        sys.exit(f"No previews in {folder}, run the UI tests first")
    for source in sources:
        with Image.open(source) as image:
            target = source.with_suffix(".png")
            image.resize((image.width * scale, image.height * scale), Image.NEAREST).save(target)
            print(target)


if __name__ == "__main__":
    main()
