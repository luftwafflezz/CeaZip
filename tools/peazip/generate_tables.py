#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
#
# CeaZip: generate C++ tables from PeaZip's Pascal sources
# Copyright (C) 2026 _luftwaffle and CeaZip contributors
#
# Writes src/core/PeaZipConfSchema.cpp (the line layout of PeaZip's
# conf.txt), src/core/DefaultTexts.cpp (PeaZip's built-in English texts)
# and src/core/FileTypeTable.cpp (file types by extension). See
# tools/peazip/README.md.

import argparse
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
CORE = REPO / "src" / "core"

# readconf_colors reads these, after the theme path that readconf_file
# reads first. The bintheming line is decoded by a call rather than
# assigned, so the names are listed here rather than parsed.
THEME_NAMES = [
    "theme_path", "graphicsfolder", "opacity", "color1", "color2", "color3",
    "color4", "color5", "bintheming", "pzoom", "pspacing", "temperature",
]


def fail(message):
    sys.exit("generate_tables.py: " + message)


def routine(lines, header):
    """Lines of the Pascal routine whose declaration line is `header`. A unit
    declares its routines in its interface too; the body is at the last
    occurrence."""
    starts = [k for k, line in enumerate(lines) if line == header]
    if not starts:
        fail(f"routine not found: {header}")
    start = starts[-1]
    # The routine ends with the last "end;" before the next routine; inner
    # blocks sometimes close at the left margin too.
    following = re.compile(r"(procedure|function)\s")
    stop = next((k for k in range(start + 1, len(lines)) if following.match(lines[k])),
                len(lines))
    ends = [k for k in range(start + 1, stop) if lines[k].startswith("end;")]
    if not ends:
        fail(f"end of routine not found: {header}")
    return lines[start + 1:ends[-1]]


READ = re.compile(r"readln\(conf,(\w+)(?:\[(\d+)\])?\);")
ASSIGN = re.compile(r"(?:try\s+)?((?:FormPeach\.)?[\w.]+)\s*:=\s*[^;]*\bs\b")
BOOLEAN = re.compile(r"if\s*\(?\s*strtoint\(s\)\s*\)?\s*=\s*1\s+then\s+(\w+)\s*:=\s*true")


def conf_reads(lines):
    """One entry per readln in readconf_defaults, in order: the name of the
    variable the line is stored in, or None when it is read and dropped
    (blank lines, labels, unused values).

    The value of a read is often used on the same line, but sometimes a few
    lines later (local_desktop), so each read is named from the first
    assignment between it and the next read."""
    text = "\n".join(routine(lines, "procedure readconf_defaults;"))
    matches = list(READ.finditer(text))
    names = []
    for k, match in enumerate(matches):
        var, index = match.groups()
        if var != "s":
            names.append(var + (index or ""))
            continue
        after = text[match.end():matches[k + 1].start() if k + 1 < len(matches) else len(text)]
        if (found := BOOLEAN.search(after)):
            names.append(found.group(1))
        elif (found := ASSIGN.search(after)):
            name = found.group(1).removeprefix("FormPeach.")
            names.append(re.sub(r"\.(Caption|Text|ItemIndex|Checked)$", "", name))
        else:
            names.append(None)
    return names


TOKEN = re.compile(r"'(?:[^']|'')*'|//[^\n]*|\{[^}]*\}|\w+|\S")


class Writes:
    """The lines writeconf_defaults writes, in order, found by parsing its
    statements: begin/end blocks, if/then/else and simple statements.

    Each written line is the literal written when it is one ('' or a
    "[label]"), or None for a value. In an if/else, both branches must write
    the same number of lines, so the layout does not depend on run-time
    state; an if without else may not write at all."""

    def __init__(self, body):
        self.tokens = [t for t in TOKEN.findall("\n".join(body))
                       if not t.startswith("//") and not t.startswith("{")]
        self.pos = 0

    def peek(self):
        return self.tokens[self.pos].lower() if self.pos < len(self.tokens) else None

    def take(self, expected=None):
        token = self.tokens[self.pos]
        if expected and token.lower() != expected:
            fail(f"expected {expected}, found {token!r} in writeconf_defaults")
        self.pos += 1
        return token

    def statements(self, stop):
        written = []
        while self.peek() is not None and self.peek() not in stop:
            written += self.statement()
            if self.peek() == ";":
                self.take()
        return written

    def statement(self):
        if self.peek() == "begin":
            self.take()
            written = self.statements({"end"})
            self.take("end")
            return written
        if self.peek() == "try":
            self.take()
            written = self.statements({"except", "finally"})
            self.take()
            if self.statements({"end"}):
                fail("an exception handler writes a line")
            self.take("end")
            return written
        if self.peek() == "if":
            self.take()
            while self.peek() != "then":
                self.take()
            self.take("then")
            then_written = self.statement()
            if self.peek() != "else":
                if then_written:
                    fail("a line is written only on some runs (if without else)")
                return []
            self.take("else")
            else_written = self.statement()
            if len(then_written) != len(else_written):
                fail(f"if/else branches write {len(then_written)} and {len(else_written)} lines")
            return then_written
        tokens = []
        while self.peek() not in (";", "end", "else", None):
            tokens.append(self.take())
        if [t.lower() for t in tokens[:4]] == ["writeln", "(", "conf", ","]:
            argument = tokens[4:-1]
            if len(argument) == 1 and argument[0].startswith("'"):
                return [argument[0][1:-1].replace("''", "'")]
            return [Value(argument)]
        if any(t.lower() == "writeln" for t in tokens):
            fail("unrecognised write: " + " ".join(tokens))
        return []


class Value:
    """A written line that holds a value. Its name is the variable written,
    when the argument is a plain variable or inttostr() of one."""

    def __init__(self, argument):
        words = [t for t in argument if t not in ("(", ")")]
        if len(words) == 2 and words[0].lower() == "inttostr":
            words = words[1:]
        self.name = words[0] if len(words) == 1 and re.fullmatch(r"\w+", words[0]) else None


def conf_layout(lines):
    """[(label, [writer names])] from writeconf_defaults. Labels start with
    '[' (one PeaZip label has no closing ']'); an empty line just before a
    label is the blank line that separates groups; any other line is one of
    the current group's values."""
    parser = Writes(routine(lines, "procedure writeconf_defaults;"))
    # routine() leaves out the routine's own closing "end;".
    parser.tokens.append("end")
    written = parser.statement()
    if parser.pos != len(parser.tokens):
        fail("writeconf_defaults not parsed to its end")

    def is_label(line):
        return isinstance(line, str) and line.startswith("[")

    layout = []
    for k, line in enumerate(written):
        if is_label(line):
            layout.append((line, []))
            continue
        if line == "" and k + 1 < len(written) and is_label(written[k + 1]):
            continue
        if not layout:
            fail(f"value before the first label: {line!r}")
        layout[-1][1].append(line.name if isinstance(line, Value) else None)
    return layout


def conf_groups(lines):
    """[(label, blank_before, names)] for the whole file after the theme."""
    layout = conf_layout(lines)
    if not layout or layout[0][0] != "[language]" or len(layout[0][1]) != 1:
        fail("writeconf_defaults does not start with [language] and one value")

    # readconf_file reads [language] and its value; readconf_defaults reads
    # every later group as a blank line, the label and the values.
    reads = conf_reads(lines)
    groups = [("[language]", False, ["lang_file"])]
    unused = 0
    i = 0
    for label, written in layout[1:]:
        count = len(written)
        if i + 2 + count > len(reads):
            fail(f"readconf_defaults ends before {label}")
        if reads[i] is not None or reads[i + 1] is not None:
            fail(f"blank or label line of {label} is stored in a variable")
        names = []
        # The name PeaZip reads a value into; for a value it reads and drops,
        # the name it writes it from; else (the [UNUSED] groups) a number.
        for name, writer_name in zip(reads[i + 2:i + 2 + count], written):
            if name is None:
                name = writer_name
            if name is None:
                unused += 1
                name = f"unused{unused}"
            names.append(name)
        groups.append((label, True, names))
        i += 2 + count
    if i != len(reads):
        fail(f"readconf_defaults reads {len(reads) - i} lines more than are written")
    return groups


TEXT = re.compile(r"^(txt_\w+):='((?:[^']|'')*)';\s*$")


def default_texts(lines, path):
    texts = []
    body = routine(lines, "procedure load_default_texts;")
    for line in body:
        if not line.startswith("txt_"):
            continue
        match = TEXT.match(line)
        if not match:
            fail(f"{path}: unrecognised text: {line}")
        texts.append((match.group(1), match.group(2).replace("''", "'")))
    if not texts:
        fail(f"{path}: no texts found")
    return texts


TYPE_ENTRY = re.compile(r"((?:'[^']*'\s*,\s*)*'[^']*')\s*:\s*testext\s*:=\s*(\d+)\s*;")
QUOTED = re.compile(r"'([^']*)'")
# Labels of testext's case that are not plain "extensions: code" entries
# (".00" after ".rar", and the "[Content]" file name, which has no
# extension); FileTypes.cpp handles them in code.
TYPE_SPECIAL = {".00", "", "[Content]"}


def file_types(lines):
    """[(extension, code)] from the case in list_utils.pas' testext."""
    body = "\n".join(re.sub(r"//.*", "", l) for l in routine(lines, "function testext(s: ansistring): integer;"))
    start = body.find("case ext of")
    end = body.rfind("else")
    if start < 0 or end < start:
        fail("testext: case not found")
    cases = body[start + len("case ext of"):end]
    entries = []
    for match in TYPE_ENTRY.finditer(cases):
        code = int(match.group(2))
        entries += [(ext, code) for ext in QUOTED.findall(match.group(1))]
    listed = {ext for ext, _ in entries}
    leftover = set(QUOTED.findall(cases)) - listed
    if leftover != TYPE_SPECIAL:
        fail(f"testext: unexpected case labels {sorted(leftover ^ TYPE_SPECIAL)}")
    extensions = [ext for ext, _ in entries]
    if len(extensions) != len(set(extensions)):
        fail("testext: an extension is listed twice")
    if any(ext != ext.lower() or not ext.startswith(".") for ext in extensions):
        fail("testext: an extension is not lower case or lacks its dot")
    return entries


def cpp_string(text):
    escaped = text.replace("\\", "\\\\").replace('"', '\\"')
    return f'"{escaped}"sv'


def header(description, units, revision):
    return f"""// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: {description}
//
// Translated to C++/Qt 6 from PeaZip's {units}
// (https://github.com/peazip/PeaZip, revision {revision}).
//
// Original work: (C) Copyright 2006 Giorgio Tani
// Translation and modifications: Copyright (C) 2026 _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on 2026-12-09. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.
//
// Generated by tools/peazip/generate_tables.py. Do not edit by hand.
"""


def write_schema(groups, revision):
    out = [header("layout of PeaZip's conf.txt (generated)", "peach.pas", revision),
           '#include "core/PeaZipConfSchema.h"', "", "#include <array>", "",
           "namespace ceazip::core {", "", "namespace {", "",
           "using namespace std::string_view_literals;", ""]
    out.append(f"constexpr std::array<std::string_view, {len(THEME_NAMES)}> kThemeNames{{")
    out += [f"    {cpp_string(n)}," for n in THEME_NAMES]
    out += ["};", ""]
    for k, (_, _, names) in enumerate(groups):
        joined = ", ".join(cpp_string(n) for n in names)
        out.append(f"constexpr std::array<std::string_view, {len(names)}> kNames{k}{{{joined}}};")
    out += ["", f"constexpr std::array<PeaZipConfGroup, {len(groups)}> kGroups{{{{"]
    for k, (label, blank, _) in enumerate(groups):
        out.append(f"    {{{cpp_string(label)}, {'true' if blank else 'false'}, kNames{k}}},")
    out += ["}};", "", "} // namespace", "",
            "std::span<const std::string_view> peazipConfThemeNames()", "{",
            "    return kThemeNames;", "}", "",
            "std::span<const PeaZipConfGroup> peazipConfGroups()", "{",
            "    return kGroups;", "}", "", "} // namespace ceazip::core", ""]
    (CORE / "PeaZipConfSchema.cpp").write_text("\n".join(out), encoding="utf-8")


def write_texts(texts, revision):
    """texts: [(group, key, english)]."""
    out = [header("PeaZip's built-in English texts (generated)",
                  "peach.pas and unitgwrap.pas", revision),
           '#include "core/DefaultTexts.h"', "", "#include <QHash>", "", "#include <array>", "",
           "namespace ceazip::core {", "", "namespace {", "",
           "using namespace std::string_view_literals;", "",
           f"constexpr std::array<DefaultText, {len(texts)}> kTexts{{{{"]
    out += [f"    {{{cpp_string(g)}, {cpp_string(k)}, {cpp_string(v)}}}," for g, k, v in texts]
    out += ["}};", "", "QString latin1(std::string_view text)", "{",
            "    return QString::fromLatin1(text.data(), qsizetype(text.size()));", "}", "",
            "} // namespace", "",
            "std::span<const DefaultText> defaultTexts()", "{", "    return kTexts;", "}", "",
            "QString defaultText(QStringView key, std::string_view group)", "{",
            "    // Keyed by \"group/key\".",
            "    static const QHash<QString, QString> byKey = []() {",
            "        QHash<QString, QString> map;",
            "        map.reserve(qsizetype(kTexts.size()));",
            "        for (const DefaultText &text : kTexts) {",
            "            map.insert(latin1(text.group) + QLatin1Char('/') + latin1(text.key),",
            "                       QString::fromUtf8(text.english.data(), qsizetype(text.english.size())));",
            "        }",
            "        return map;",
            "    }();",
            "    return byKey.value(latin1(group) + QLatin1Char('/') + key.toString());",
            "}", "", "} // namespace ceazip::core", ""]
    (CORE / "DefaultTexts.cpp").write_text("\n".join(out), encoding="utf-8")


def write_file_types(entries, revision):
    out = [header("PeaZip's table of file types by extension (generated)", "list_utils.pas",
                  revision),
           '#include "core/FileTypeTable.h"', "", "#include <array>", "",
           "namespace ceazip::core {", "", "namespace {", "",
           "using namespace std::string_view_literals;", "",
           f"constexpr std::array<FileTypeEntry, {len(entries)}> kTypes{{{{"]
    out += [f"    {{{cpp_string(ext)}, {code}}}," for ext, code in entries]
    out += ["}};", "", "} // namespace", "",
            "std::span<const FileTypeEntry> fileTypeTable()", "{", "    return kTypes;", "}", "",
            "} // namespace ceazip::core", ""]
    (CORE / "FileTypeTable.cpp").write_text("\n".join(out), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("peazip", type=Path, help="PeaZip source checkout")
    parser.add_argument("--revision", required=True,
                        help="short commit of the checkout, recorded in the headers")
    args = parser.parse_args()

    dev = args.peazip / "peazip-sources" / "dev"
    peach = (dev / "peach.pas").read_text(encoding="utf-8").splitlines()
    gwrap = (dev / "unitgwrap.pas").read_text(encoding="utf-8").splitlines()
    listutils = (dev / "list_utils.pas").read_text(encoding="utf-8").splitlines()

    groups = conf_groups(peach)
    # Each unit fills its own text group of the language file.
    texts = [("PeaZip", k, v) for k, v in default_texts(peach, "peach.pas")]
    texts += [("PeaLauncher", k, v) for k, v in default_texts(gwrap, "unitgwrap.pas")]
    keys = [(g, k) for g, k, _ in texts]
    if len(keys) != len(set(keys)):
        fail("duplicate text keys within a group")

    types = file_types(listutils)

    write_schema(groups, args.revision)
    write_texts(texts, args.revision)
    write_file_types(types, args.revision)
    print(f"{len(groups)} conf groups, {len(texts)} texts, {len(types)} file types")


if __name__ == "__main__":
    main()
