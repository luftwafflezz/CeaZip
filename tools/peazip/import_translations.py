#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: copies PeaZip's language files into lang/ and lists their
# translators in lang/CREDITS.md.
# Copyright (C) 2026 _luftwaffle and CeaZip contributors

"""Copy PeaZip's language files (res/share/lang/*.txt) into CeaZip's lang/.

Usage: python3 -I tools/peazip/import_translations.py <PeaZip checkout> --revision <commit>

The files are copied byte for byte, except for the header lines in
CORRECTIONS, which CeaZip changes. lang/CREDITS.md lists each file with its
language and the translator lines of its header, which must be kept, and
says what CeaZip changed and when.
"""

import argparse
import pathlib
import sys

REPO = pathlib.Path(__file__).resolve().parents[2]

# Header lines CeaZip corrects in PeaZip's files, on every import: file ->
# (line number, PeaZip's text, CeaZip's text, date, why). The header has a
# fixed layout with no room for a comment, so the change is noted in
# CREDITS.md instead. A file whose line already reads CeaZip's text is left
# as it is; any other text stops the import.
CORRECTIONS = {
    "pt-br.txt": (2, "English", "Portuguese (Brazil) - Portugu\u00eas (Brasil)", "2026-12-17",
                  "the language name was PeaZip's English placeholder, so the language "
                  "menu listed this file as English"),
}


def header(name, data):
    """The first six lines of a language file, without its BOM."""
    text = data.decode("utf-8-sig", errors="replace")
    lines = text.splitlines()
    if not lines or lines[0].strip() != "=== PeaZip language file ===":
        raise SystemExit(f"{name}: not a PeaZip language file")
    return [line.strip() for line in lines[1:6]] + [""] * 5


def correct(path, data):
    """data with path's CORRECTIONS applied, and a note for each change."""
    if path.name not in CORRECTIONS:
        return data, []
    number, old, new, date, why = CORRECTIONS[path.name]
    lines = data.split(b"\n")
    line = lines[number - 1]
    ending = b"\r" if line.endswith(b"\r") else b""
    text = line[: len(line) - len(ending)].decode("utf-8-sig")
    if text == new:
        return data, []
    if text != old:
        raise SystemExit(f"{path.name}: line {number} is {text!r}, not {old!r}; check CORRECTIONS")
    lines[number - 1] = new.encode("utf-8") + ending
    note = f'- `{path.name}`, {date}: line {number} was "{old}", now "{new}"; {why}.'
    return b"\n".join(lines), [note]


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

    # Everything is read and checked before lang/ is touched.
    copies = {}
    rows = []
    changes = []
    for path in files:
        data, notes = correct(path, path.read_bytes())
        copies[path.name] = data
        changes += notes
        name, _version, translated, revised_by, _revision = header(path.name, data)[:5]
        credit = translated
        if revised_by and revised_by.split(":", 1)[-1].strip() not in translated:
            credit += "; " + revised_by
        rows.append(f"| `{path.name}` | {name.replace('|', '/')} | {credit.replace('|', '/')} |")

    target = REPO / "lang"
    target.mkdir(exist_ok=True)
    for old in target.glob("*.txt"):
        old.unlink()
    for file_name, data in copies.items():
        (target / file_name).write_bytes(data)

    credits = [
        "# Translations",
        "",
        "These language files are PeaZip's, by its volunteer translators, copied",
        f"from [PeaZip](https://github.com/peazip/PeaZip) revision `{args.revision}`",
        "(`res/share/lang/`) by `tools/peazip/import_translations.py`. They are",
        "maintained in [PeaZip-Translations](https://github.com/peazip/PeaZip-Translations).",
        "Each file's header names its translators; keep it.",
        "",
        "| File | Language | Translated by |",
        "|---|---|---|",
        *rows,
        "",
        "## Changed by CeaZip",
        "",
    ]
    if changes:
        credits += ["CeaZip modified these files; the rest are unchanged.", "", *changes, ""]
    else:
        credits += ["None; every file is unchanged.", ""]
    (target / "CREDITS.md").write_text("\n".join(credits), encoding="utf-8")
    print(f"copied {len(files)} language files to {target}")


if __name__ == "__main__":
    sys.exit(main())
