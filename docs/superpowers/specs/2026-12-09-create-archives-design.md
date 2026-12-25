# Creating archives with 7-Zip (step 5, piece 1): design

Step 5 of the [translation plan](../../translation-plan.md) is creating
archives: the add panel, compression options and presets, the other
backends, and script export. This first piece creates archives with
7-Zip; presets, script export and the other backends follow in later
pieces. Source: PeaZip `a0fcc32`, `peach.pas`: `compose_archive_cl`,
`setarchivecomplevel`, `get_new_archive_name`, `getarch_baseoutname`.

## Why

CeaZip can open, test and extract archives but not make them, which is
half of what an archiver is for.

## Goals

- *Add to archive* (PeaZip's text; Ctrl+N, the toolbar and the File menu)
  on the files and folders selected in the folder shown
  opens a **Create archive** dialog:
  - the items to add (read only in this piece);
  - the archive's folder and name, filled in as below, editable;
  - **Type**: 7z, zip, tar, gzip, bzip2, xz, wim (the formats 7-Zip
    writes);
  - **Compression**: Store, Fastest, Fast, Normal, Maximum, Ultra
    (PeaZip's six levels), and **Method** for 7z and zip;
  - **Solid** for 7z: on (7-Zip's default) or off;
  - **Password** with confirmation, **Encrypt also file names** (7z), and
    AES-256 for zip (else ZipCrypto);
  - **Split** into volumes of a size (bytes, KB, MB, GB) or one of
    PeaZip's presets (CD 700 MB, FAT32 4092 MB, DVD 4480 MB...).
- The task runs in the existing task dialog; the password goes to 7-Zip
  through standard input, never on the command line. When it ends, the
  new archive is selected in the list.
- The last type, level and method are remembered.

## Non-goals (later pieces)

Presets, script export, the other backends (ZPAQ, Brotli, Zstd, PEA...),
updating an existing archive (PeaZip's update and sync modes),
self-extracting archives, advanced options (dictionary, word size,
passes, threads, memory, filters, timestamps, paths), adding to an
archive from inside it.

## Command

`sevenZipAddArguments(archive, inputs, options)` builds 7-Zip's
arguments in `compose_archive_cl`'s order:
`a -t<type> [-m0=|-mm=<method>] -mx<n> [-ms=off] [-p] [-mhe=on]
[-mem=AES256] -bb1 -bse1 -bsp2 [-v<bytes>] -snl -spd -- <archive> <inputs...>`.

- Type switch: `7z`, `zip`, `tar`, `gzip`, `bzip2`, `xz`, `wim`.
- Level: `-mx0/1/3/5/7/9` for Store..Ultra (`setarchivecomplevel`'s
  default branch). tar and wim take no level.
- Method: `-m0=` for 7z, `-mm=` for zip; `Copy` at Store. 7z methods:
  LZMA2 (default), LZMA, PPMd, BZip2, Deflate; zip: Deflate (default),
  Deflate64, BZip2, LZMA, PPMd.
- `-ms=off` when Solid is off (7z only).
- `-p` (password from stdin) when there is a password; `-mhe=on` with
  Encrypt also file names (7z); `-mem=AES256` for zip with AES (PeaZip's
  default), nothing for ZipCrypto.
- `-v<bytes>` when split.
- `-snl`: links are stored as links, as PeaZip does by default.
- The password is written to standard input twice: p7zip asks it again
  to verify; 7-Zip 21 and later read it once.
- `-spd` (not in PeaZip): the inputs are real names, so `*` and `?` in
  them must not act as wildcards.
- Inputs are absolute paths; 7-Zip stores each under its own name.

## Names

- Base name: a single item's name (a file without its last extension); for
  several items, the name of the folder holding them (PeaZip fills the
  same from the add panel's first item).
- Extension: `.7z`, `.zip`, `.tar`, `.gz`, `.bz2`, `.xz`, `.wim`; gzip,
  bzip2 and xz of one file keep its full name (`notes.txt.gz`).
- If the archive (or its first volume, `.001`) exists, ` - 1`, ` - 2`...
  is added before the extension, `.tar` staying with it
  (`get_new_archive_name`, `NAMEVARSTR = ' - '`).

## Checks before running

- gzip, bzip2 and xz take a single file (PeaZip's
  `txt_error_input_multi`; with several items or a folder, "TAR before" is set by itself:
  the items go in a tar first, made in a temporary folder beside the
  archive, and the tar in the archive, `docs.tar.gz`).
- The password and its confirmation must match.
- The folder must exist and be writable; the name must not be empty or
  contain `/`.

## Testing

Unit tests for the arguments of every type, level, method, solid,
password, encryption and split case; for naming and uniqueness; for the
dialog's options and checks. Window tests that create each type with the
real 7-Zip, list it back, and check password, split volumes and the
selection afterwards.
