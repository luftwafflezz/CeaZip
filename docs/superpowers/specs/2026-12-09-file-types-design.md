# File types: design

Part of step 2 of the [translation plan](../../translation-plan.md):
the file type table of `list_utils.pas`. Source: PeaZip `a0fcc32`.

## Why

The step 4 browser has to know which files are archives, which program
handles each, and which open as archives rather than in their usual
application. PeaZip answers all three from one table (`testext`).

## Goals

- PeaZip's type codes, exactly: `peazipTypeCode(path)` returns what
  `testext` returns, so code translated later can compare codes by number.
- Named views of the codes: the group (archive, package, disk image,
  usually-not-archive, other backend, split volume, PEA) and the backend
  that handles a file (`testinput`).
- PeaZip's rule for opening a file (`peach.pas`, browse-or-open by type):
  unknown types and codes 501–503 open in their own application; packages
  and disk images (100–499) are browsed only when the "browse packages"
  option is on (PeaZip's `forcebrowse`, on by default); everything else is
  browsed as an archive.
- A visible use now: an "Archives" filter in the Open dialog listing what
  CeaZip opens as an archive with 7-Zip.

## Non-goals

- Detection by file contents (`getmagicbytes_arc`); PeaZip uses it only
  for a window title and a ZPAQ workaround.
- The `forcebrowse` setting itself, and folders (`testinput`'s 1000);
  step 4 adds them when the browser uses them.
- `istexttype`, `testpcomp` and the rest of `list_utils.pas`.

## Approaches

- **Generated table (chosen).** The extension-to-code table is generated
  from `testext`'s `case` by `tools/peazip/generate_tables.py`, like the
  conf layout and English texts. No hand-copying of ~330 extensions, and
  it regenerates for a newer PeaZip.
- Hand-written table: simpler tooling, but typos would go unnoticed.

## Design

- `core/FileTypeTable` (generated): `{extension, code}` pairs in source
  order. The generator stops if an entry is not a plain list of quoted
  extensions with one code.
- `core/FileTypes`:
  - `int peazipTypeCode(const QString &path)`: lower-cased extension of
    the file name, looked up in the table; plus `testext`'s special cases:
    `.00` after `.rar` is 13, a file named `[Content]` is 108, and an
    unknown extension of 3+ characters ending in `aa` is 10000.
  - `FileTypeGroup fileTypeGroup(int code)`.
  - `Backend backendFor(const QString &path)` as `testinput` for files.
  - `bool opensAsArchive(const QString &path, bool browsePackages)`.
  - `QStringList archiveNameFilters()`: `*.ext` for every table extension
    whose code opens as an archive with 7-Zip when packages are browsed
    (codes 0–500 and 10000), plus `*.rar.00`.
- `app/MainWindow`: the Open dialog offers "Archives (…)" first and "All
  files (*)".

## Testing

Data-driven rows per code range, the special cases, upper-case
extensions, paths with dots in folder names, `backendFor` for each
`testinput` case, `opensAsArchive` with the option on and off, the name
filters (contents and exclusions), and a table spot check.
