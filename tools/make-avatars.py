#!/usr/bin/env python3
# The account pictures to pick from in Accounts > Your info: the drawings
# in tools/avatars, committed as pictures under data/icons-avatars. Change
# a drawing, then run this again. The logo (eye.png) is not made here.
#
#   tools/make-avatars.py [output folder]
import pathlib
import subprocess
import sys

SIZE = 256
TOOLS = pathlib.Path(__file__).resolve().parent


def main(argv):
    out = pathlib.Path(argv[1]) if len(argv) > 1 else TOOLS.parent / "data" / "icons-avatars"
    out.mkdir(parents=True, exist_ok=True)
    for drawing in sorted((TOOLS / "avatars").glob("*.svg")):
        subprocess.run(["rsvg-convert", "-w", str(SIZE), "-h", str(SIZE), str(drawing),
                        "-o", str(out / (drawing.stem + ".png"))], check=True)


if __name__ == "__main__":
    main(sys.argv)
