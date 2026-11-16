#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The manual as one file: web/manual/manual.html with Blair's font, the logo and every screen (web/manual/shots) put in.

  python3 web/manual/build.py [OUT_DIR]      (default build/manual)

Writes OUT_DIR/index.html (a whole page, for the site and for members) and OUT_DIR/fragment.html (the same without
the html/head wrapper, for a claude.ai preview). New screens: tools/manual_shots (shoot.py + the scenario files)."""
import base64
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent


def build():
    src = (HERE / "manual.html").read_text(encoding="utf-8")
    b64 = lambda p: base64.b64encode(p.read_bytes()).decode()
    shots = {p.stem: "data:image/png;base64," + b64(p) for p in sorted((HERE / "shots").glob("*.png"))}
    for mark, val in (("/*FONT*/", "data:font/ttf;base64," + b64(ROOT / "assets/fonts/BLBPixel7-Chunky.ttf")),
                      ("/*LOGO*/", "data:image/jpeg;base64," + b64(ROOT / "assets/logo/MEE.jpg")),
                      ("/*SHOTS*/{}", json.dumps(shots))):
        if src.count(mark) != 1:
            raise SystemExit(f"manual.html must contain {mark} once")
        src = src.replace(mark, val)
    return src


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build/manual"
    out.mkdir(parents=True, exist_ok=True)
    frag = build()
    page = ('<!doctype html>\n<html lang="en">\n<head>\n<meta charset="utf-8">\n'
            '<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">\n</head>\n<body>\n'
            + frag + "\n</body>\n</html>\n")
    (out / "index.html").write_text(page, encoding="utf-8")
    (out / "fragment.html").write_text(frag, encoding="utf-8")
    print(f"{out / 'index.html'}: {len(page) // 1024} KB")


if __name__ == "__main__":
    main()
