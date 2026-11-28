#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
"""Make the site (GitHub Pages):

  index.html                  home.html: the front page (beta warning, installer, samples)
  firmware/bbl-jam-box-VER.fwsc  the package (+ LICENSE, LICENSING.md, LICENSES/: the package holds
                              JieLi SDK files under Apache-2.0, see LICENSING.md)
  webapp/installer/index.html index_pkg.html, self-contained (fm1pkg.js, fm1ota.js, metadata inlined)
  src/                        not touched

  web/make_site.py build/felucca-X.Y.fwsc X.Y OUT_DIR [--no-bundle]

--no-bundle: the package is not put on the site (a members' preview only they have): the page installs only from a
file the user chooses ("Install from a file", opened); the package still sets the model and the version shown.

The package must be one made by tools/fm1pkg_make.py (Felucca's own loader, no vendor files).
Its identity (FM-1_9xx) is read from the package; the device must report it after
the install.
"""
import base64
import json
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
BLOCKS, BLK, KEEP = 20, 0x30, 0x2F


def strip_module(src):
    src = re.sub(r"^export\s+", "", src, flags=re.M)
    return re.sub(r"^import .*?;\n", "", src, flags=re.M)


def product_of(raw):
    """the package identity: one marker byte after each of the first 20 blocks (fm1pkg.js productOf)"""
    return "".join(chr((m - i - 1) & 0xFF) for i in range(BLOCKS) if (m := raw[i * BLK + KEEP]) != 0x7D)


def inline_look(page, name):
    """Puts the font and the logo in a page, so it stays one file."""
    for mark, f, kind in (("/*FONT*/", "fonts/BLBPixel7-Chunky.ttf", "font/ttf"), ("/*LOGO*/", "logo/MEE.jpg", "image/jpeg")):
        if page.count(mark) != 1:
            raise SystemExit(f"{name} must contain {mark} once; update make_site.py")
        page = page.replace(mark, f"data:{kind};base64," + base64.b64encode((HERE.parent / "assets" / f).read_bytes()).decode())
    return page


def main(pkg, version, out, bundle=True):
    pkg, out = Path(pkg), Path(out)
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not re.fullmatch(r"FM-1_2212\d{3}|(FM-1|SMK-37 Pro|SMK-37 Elite)_9\d\d", product):
        raise SystemExit(f"{pkg}: identity {product!r} is not a BBL JAM BOX package (FM-1_2212xyz, FM-1_9xx, SMK-37 Pro_9xx, SMK-37 Elite_9xx)")
    if b"FELUCCA-LOADER-1" not in raw:              # Felucca loader marker: never publish a package with vendor files
        raise SystemExit(f"{pkg}: no Felucca loader in it; the site ships only fm1pkg_make.py packages "
                         "(a package patched from an official one carries vendor files)")
    html = inline_look((HERE / "index_pkg.html").read_text(encoding="utf-8"), "index_pkg.html")
    lib = strip_module((HERE / "fm1pkg.js").read_text(encoding="utf-8")) + "\n" + \
        strip_module((HERE / "fm1ota.js").read_text(encoding="utf-8")) + "\n" + \
        strip_module((HERE / "fm1backup.js").read_text(encoding="utf-8"))
    name = f"bbl-jam-box-{re.sub(r'[^A-Za-z0-9.-]', '-', version)}.fwsc"
    meta = json.dumps({"version": version, "product": product, "pkg": "../../firmware/" + name if bundle else None})
    for mark in ("/*LIB*/", "/*META*/"):
        if html.count(mark) != 1:
            raise SystemExit(f"index_pkg.html must contain {mark} once; update make_site.py")
    html = html.replace("/*LIB*/", lib).replace("/*META*/", meta)
    model = product.split("_")[0]
    if model != "FM-1":                             # (an SMK build's page: its model's name, no way back to the FM-1's V15)
        for a, b in (("const t = (k) => TEXT[lang][k];", f'const t = (k) => TEXT[lang][k].replace(/FM-1/g, "{model}");'),
                     ('<details class="pop c1">', '<details class="pop c1" style="display:none">'),
                     ("/^FM-1_(?:2212\\d{3}|9\\d\\d)$/", f"/^{model}_9\\d\\d$/"),
                     ("M-VAVE and FM-1 are trademarks", f"M-VAVE and {model} are trademarks")):
            if html.count(a) != 1:
                raise SystemExit(f"index_pkg.html: {a!r} must be there once; update make_site.py")
            html = html.replace(a, b)
    inst, fw = out / "webapp" / "installer", out / "firmware"
    for d in (inst, fw):
        d.mkdir(parents=True, exist_ok=True)
    for old in [*fw.glob("felucca-*.fwsc"), *fw.glob("bbl-jam-box-*.fwsc")]:   # one package: the current one
        old.unlink()
    (inst / "index.html").write_text(html, encoding="utf-8")
    smp = (HERE / "samples.html").read_text(encoding="utf-8")   # the sample uploader (webapp/samples/)
    if smp.count("/*LIB*/") != 1:
        raise SystemExit("samples.html must contain /*LIB*/ once; update make_site.py")
    if model != "FM-1":
        smp = smp.replace("FM-1", model)
    smp = smp.replace("/*LIB*/", "\n".join(strip_module((HERE / f).read_text(encoding="utf-8")).replace("FM-1", model if f != "fm1ota.js" else "FM-1")
                                           for f in ("smpimg.js", "fm1ota.js", "fm1smp.js", "smpui.js")))
    smp = inline_look(smp, "samples.html")
    (out / "webapp" / "samples").mkdir(parents=True, exist_ok=True)
    (out / "webapp" / "samples" / "index.html").write_text(smp, encoding="utf-8")
    (out / "webapp" / "mirror").mkdir(parents=True, exist_ok=True)   # the screen mirror (test; no LIB)
    shutil.copy(HERE / "mirror.html", out / "webapp" / "mirror" / "index.html")
    if model == "FM-1":                             # the manual (web/manual/build.py: one file, the FM-1's for now)
        import subprocess
        subprocess.run([sys.executable, str(HERE / "manual" / "build.py"), str(out / "webapp" / "manual")], check=True)
        (out / "webapp" / "manual" / "fragment.html").unlink()
    if bundle:
        shutil.copy(pkg, fw / name)
    lic = HERE.parent / "LICENSES"                  # the package holds JieLi SDK files (Apache-2.0): their
    (fw / "LICENSES").mkdir(exist_ok=True)          # licence travels next to it, with Felucca's own
    names = sorted(f.name for f in lic.glob("*.txt"))
    for n in names:
        shutil.copy(lic / n, fw / "LICENSES" / n)
    (fw / "LICENSES" / "index.html").write_text(    # the installer links this folder: Pages lists no folders
        '<!doctype html><meta charset="utf-8"><title>Felucca licences</title><h1>Licence texts</h1><ul>'
        + "".join(f'<li><a href="{n}">{n}</a></li>' for n in names)
        + '</ul><p><a href="../LICENSING.md">LICENSING.md</a> · <a href="../LICENSE">LICENSE (GPL-3.0)</a></p>\n',
        encoding="utf-8")
    for doc in ("LICENSE", "LICENSING.md"):
        shutil.copy(HERE.parent / doc, fw / doc)
    home = (HERE / "home.html").read_text(encoding="utf-8")   # the front page: the beta warning and the two tools
    if model != "FM-1":                             # (an SMK's: its name; the installer's full backup, not V15, is the way back)
        for a, b in (("Before you start, download the official FM-1 V15 firmware from M-VAVE\n    so you can go back to it.",
                      "The installer saves a full backup of the keyboard to your computer before it writes\n"
                      "    anything: keep that file safe (copy it to a USB stick or cloud drive too)."),
                     (' New to this? Read the <a href="https://github.com/UnkleBlairy/BBL-JAM-BOX/blob/main/FLASHING_GUIDE.md">'
                      'step-by-step guide</a>\n    (<a href="FLASHING_GUIDE.txt">plain text</a>) first: it explains how to go back '
                      'to the official firmware.', "")):
            if home.count(a) != 1:
                raise SystemExit(f"home.html: {a!r} must be there once; update make_site.py")
            home = home.replace(a, b)
        home = home.replace("FM-1", model)
    (out / "index.html").write_text(home, encoding="utf-8")
    if model == "FM-1":                             # (the FM-1's guide; an SMK's home page doesn't link it)
        shutil.copy(HERE.parent / "FLASHING_GUIDE.txt", out / "FLASHING_GUIDE.txt")
    (out / ".nojekyll").write_text("")              # GitHub Pages: serve the files as they are
    print(f"site: {out}: webapp/installer ({len(html)} B), " +
          (f"firmware/{name} ({len(raw)} B, {product})" if bundle else f"no package on the site ({product}: from a file)"))


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if a != "--no-bundle"]
    if len(args) != 3:
        sys.exit(__doc__)
    main(*args, bundle="--no-bundle" not in sys.argv)
