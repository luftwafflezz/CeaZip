#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: copies PeaZip's language files into lang/ and lists their
# translators in lang/CREDITS.md.
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

"""Copy PeaZip's language files (res/share/lang/*.txt) into CeaZip's lang/.

Usage: python3 -I tools/peazip/import_translations.py <PeaZip checkout> --revision <commit>

The files are copied byte for byte. lang/CREDITS.md lists each file with
its language and the translator lines of its header, which must be kept.
"""

import argparse
import pathlib
import shutil
import sys

REPO = pathlib.Path(__file__).resolve().parents[2]


def header(path):
    """The first six lines of a language file, without its BOM."""
    text = path.read_bytes().decode("utf-8-sig", errors="replace")
    lines = text.splitlines()
    if not lines or lines[0].strip() != "=== PeaZip language file ===":
        raise SystemExit(f"{path.name}: not a PeaZip language file")
    return [line.strip() for line in lines[1:6]] + [""] * 5


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("peazip", type=pathlib.Path)
    parser.add_argument("--revision", required=True)
    args = parser.parse_args()

    source = args.peazip / "peazip-sources" / "res" / "share" / "lang"
    if not source.is_dir():
        source = args.peazip / "res" / "share" / "lang"
    files = sorted(source.glob("*.txt"))
    if not files:
        raise SystemExit(f"no language files in {source}")

    target = REPO / "lang"
    target.mkdir(exist_ok=True)
    for old in target.glob("*.txt"):
        old.unlink()

    rows = []
    for path in files:
        name, _version, translated, revised_by, _revision = header(path)[:5]
        shutil.copyfile(path, target / path.name)
        credit = translated
        if revised_by and revised_by.split(":", 1)[-1].strip() not in translated:
            credit += "; " + revised_by
        rows.append(f"| `{path.name}` | {name.replace('|', '/')} | {credit.replace('|', '/')} |")

    credits = [
        "# Translations",
        "",
        "These language files are PeaZip's, by its volunteer translators, copied",
        f"unchanged from [PeaZip](https://github.com/peazip/PeaZip) revision `{args.revision}`",
        "(`res/share/lang/`) by `tools/peazip/import_translations.py`. They are",
        "maintained in [PeaZip-Translations](https://github.com/peazip/PeaZip-Translations).",
        "Each file's header names its translators; keep it.",
        "",
        "| File | Language | Translated by |",
        "|---|---|---|",
        *rows,
        "",
    ]
    (target / "CREDITS.md").write_text("\n".join(credits), encoding="utf-8")
    print(f"copied {len(files)} language files to {target}")


if __name__ == "__main__":
    sys.exit(main())
