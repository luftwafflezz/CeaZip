# Translation plan: PeaZip (Free Pascal/Lazarus) to CeaZip (C++/Qt 6)

CeaZip is a translation of PeaZip's own code, which Giorgio Tani publishes
under the LGPL, version 3 or later. This document records what PeaZip's
sources contain, which C++ component each part becomes, the order of work,
and which parts are not Giorgio Tani's code and must not be translated
without checking their licenses first.

## Source revision

Surveyed revision: `peazip/PeaZip` commit
`a0fcc32813a0b9ec4ac513eeeee4e324c177016a` (2026-12-07), PeaZip 11.x.
Record the revision you translate from in each file header (see
[file-header.md](file-header.md)), and update this line if we move to a
newer upstream release.

## What PeaZip is made of

PeaZip is mostly a graphical front end. Compression and extraction are done
by separate command-line programs (7-Zip, FreeArc, ZPAQ, Brotli, Zstd and
others) that PeaZip runs and whose output it reads. The exception is the
PEA format and the file tools, which PeaZip implements itself.

| Part | Pascal sources | Size | Author and license |
|---|---|---|---|
| PeaZip main program | `project_peach.lpr`, `peach.pas`, `peach.lfm` | 81,400 + 26,700 (form) lines | Giorgio Tani, LGPLv3 |
| Task runner ("PeaLauncher") | `unitgwrap.pas/.lfm` | 3,100 + 1,400 (form) lines | Giorgio Tani, LGPLv3 |
| PEA program and file tools | `project_pea.lpr`, `pea.pas`, `pea.lfm` | 9,100 + 1,500 lines | Giorgio Tani, LGPLv3 |
| Shared logic | `pea_utils`, `list_utils`, `ansiutf8_utils`, `rfs_utils`, `img_utils`, `externalprograms` | about 7,500 lines | Giorgio Tani, LGPLv3 |
| Dialogs | 15 `unit*.pas/.lfm` forms (below) | about 4,900 + 4,200 (forms) lines | Giorgio Tani, LGPLv3 (no header in most; covered by the repository license) |
| Crypto, hash and checksum library | about 140 units: `aes_*`, `tf_*`, `sp_*`, `sha*`, `blake*`, `crc*`, `md*`, `whirl512`, `rmd160`, `hmac*`, `kdf`, `pb_kdf`, `scrypt`, `mem_util`, `btypes`, ... | about 54,000 lines | **Wolfgang Ehrhardt, zlib license** |
| PEA key handling | `fcaes256`, `fctf256`, `fcsp256`, `fca256`, `fcrypts`, `fcryptt` | about 1,900 lines | **Wolfgang Ehrhardt and Giorgio Tani, zlib license** |
| Windows drag-out helper | `dragdropfilesdll.src/` | | Tani's wrapper is LGPLv3; it uses **Anders Melander's Drag and Drop Component Suite** (separate license) |
| Windows dark mode | `metadarkstyle/` | | **Double Commander code** (Richard Yu, Alexander Koblov): MIT and LGPL-2.1-or-later |
| Windows 11 context menu | `PeaZip.ShellEx/` | | C++ already, LGPLv3 |
| Resources | `res/share/` (icons, themes, 55 language files, presets, scripts, help PDF), `res/bin/` (backend programs) | | see below |

Test programs (`t_*.pas`), `.bat` build scripts and Inno Setup installer
scripts are not part of the plan.

## Platform scope

CeaZip targets **Linux only for now**. The build, CI and packaging cover
Linux; PeaZip's Windows- and macOS-specific parts (console code page
handling, the Windows shell extension, dark mode patches, macOS services)
are deferred and may be picked up later. The plan below still lists them so
the mapping stays complete.

## Target layout

The C++ code is split so that logic does not live in window classes, which
is the main structural change from PeaZip, where `peach.pas` holds nearly
everything in one form unit.

```
src/
  core/        QtCore only. File types, paths, settings, language files,
               backend command builders, backend output parsers.
  pea/         PEA format reader/writer, split/join, secure delete, compare,
               hashing tools. QtCore only.
  crypto/      Thin wrapper over a crypto library (see "Crypto" below).
  launcher/    Runs backend programs with QProcess, reports progress, maps
               exit codes. Replaces PeaLauncher.
  app/         Qt Widgets: main window, file and archive browser, dialogs.
  platform/    Desktop integration per OS (freedesktop files, Windows shell
               extension, macOS services).
tests/         Qt Test unit tests, one per core module.
```

Build: CMake, Qt 6 (Core, Gui, Widgets, Concurrent, Test), C++20.

## Module map

### Shared logic

| PeaZip unit | Becomes | Notes |
|---|---|---|
| `list_utils.pas` (202 routines) | `core/FileTypes`, `core/PathUtils`, `core/StringUtils` | Extension-to-format table (`testext`), path helpers, list import/export. Much string and path code reduces to `QString`, `QFileInfo` and `QDir`. The `testext` table is generated into `core/FileTypeTable` by `tools/peazip/`; `testext`, `testinput` and the browse-or-open rule are in `core/FileTypes`. |
| `ansiutf8_utils.pas` | mostly dropped | UTF-8/ANSI file wrappers. `QString` and `QFile` make them unnecessary; keep only the Windows console code page conversion, in `platform/`. |
| `rfs_utils.pas` | `pea/SplitJoinUtils` | Raw file split/join helpers. |
| `pea_utils.pas` (117 routines) | `pea/PeaHeaders`, `pea/PeaAlgorithms`, `pea/Entropy`, `app/ThemeColors` | PEA header build and parse, algorithm codes, keyfile and salt generation, plus a few theming helpers that belong in `app/`. |
| `img_utils.pas` | `app/ImageUtils` | Image info, resize, convert. `QImage` and `QImageWriter` cover it. |
| `externalprograms.pas` | `core/ExternalPrograms` | Locations of backend binaries and hash checks of them. |

### Main program (`peach.pas`)

`peach.pas` has about 3,450 procedures and functions, about 2,190 of them
event handlers on the main form. It is translated feature by feature, not top
to bottom. Each feature's logic goes into `core/` and its UI into `app/`.

| Feature in `peach.pas` | Becomes |
|---|---|
| Configuration (`load_conf`, `save_conf`, `readconf_*`, `writeconf_*`, `res/conf/conf.txt`) | `core/Settings` (CeaZip's own `QSettings` file) and `core/PeaZipConf`, which reads PeaZip's `conf.txt` for a one-time import; its layout is generated into `core/PeaZipConfSchema` by `tools/peazip/`. Imported so far: the language, the 7-Zip overwrite policy, browsing packages, the archive view, history and bookmarks; other settings are imported as their features arrive. |
| Language strings (about 1,300 `txt_*` variables loaded from `res/share/lang/*.txt`) | `core/LanguageFile` (reads the files by key), `core/DefaultTexts` (the built-in English, generated by `tools/peazip/`) and `app/PeaZipTranslator`, a `QTranslator` that translates CeaZip's `tr()` texts that match PeaZip's English. Moving to Qt `.ts` files can come later without changing window code. |
| Archive listing (`browse_arc`, `listun7z_*`, `open_archive_*`, parsing of `7z l -slt` output) | `core/backends/SevenZipList` (parser) and `app/ArchiveModel` (`QAbstractItemModel`) |
| File browser, address bar, bookmarks, history, search, content filter | `app/MainWindow` on `QFileSystemModel` and `app/ArchiveModel`; `core/Location` (places and typed addresses), `core/NavigationHistory`, `core/ArchiveTree` (`filter_archivecontent`'s folder filtering, indexed once). `core/Bookmarks` and `core/History` keep the bookmarks and history. Still to come: search and the content filter. |
| Add and extract panels, presets, command composition for each backend | `core/backends/*CommandBuilder` (7z, arc, zpaq, brotli, zstd, upx, paq/lpaq, quad, pea) and `app/AddPanel`, `app/ExtractPanel` |
| Export task as script (`setscripttarpipe`, `execute_cl`) | `core/ScriptExport` |
| Hashing and checksums of files in the browser | `core/Hashing` (uses `crypto/`) |
| Themes and colors (`load_theme`, `decodebintheming`, `getpcolors`) | `app/Theme`, mapped onto `QPalette` and style sheets |
| Background threads (`TMyThread*`) | `QtConcurrent` or `QThread` workers |
| Options screen | `app/SettingsDialog` |

### Task runner (`unitgwrap.pas`)

Becomes `launcher/TaskRunner` (`QProcess`, reads stdout and stderr, parses
percentages, maps backend exit codes to messages) and `app/TaskWindow`.
`unitreport.pas` becomes `app/ReportDialog`.

### PEA program (`pea.pas`)

| Pascal | Becomes |
|---|---|
| `pea_lib_procedure`, `unpea_lib_procedure` | `pea/PeaWriter`, `pea/PeaReader` |
| `rfs_*`, `rfj_*` (raw split/join) | `pea/Splitter`, `pea/Joiner` |
| `wipe`, `wipefixed` | `pea/SecureDelete` |
| `compare`, `listfiles`, `envstr` | `pea/FileTools` |
| Command-line entry (`project_pea.lpr`) | `ceazip-pea` CLI target, same arguments as `pea`, so CeaZip and PeaZip can drive each other's PEA tool |

PEA archives must stay byte-compatible with PeaZip in both directions.
Before translating `pea.pas`, collect test archives made by PeaZip for every
algorithm and option combination, and make them the acceptance tests.

### Dialogs

| Pascal form | Qt class |
|---|---|
| `unitdlg` (messages) | `app/MessageDialog`, or `QMessageBox` where it fits |
| `unitpw` (password and keyfile) | `app/PasswordDialog` |
| `unitkf` (keyfile and random password generator) | `app/KeyfileDialog` |
| `unitpm` (password manager) | `app/PasswordManager`. The stored file format must stay compatible. |
| `unitinput` (search, rename) | `app/InputDialog` |
| `unitadvf` (advanced filters) | `app/FilterDialog` |
| `unitselect` (selection filter) | `app/SelectDialog` |
| `unitcomment` (archive comment) | `app/CommentDialog` |
| `unitpaths` (copy paths) | `app/PathsDialog` |
| `unitweb` (web search for a file name) | `app/WebSearchDialog` |
| `unitimgviewer`, `unitimgres`, `unitimgcrop` | `app/ImageViewer`, `app/ImageResizeDialog`, `app/ImageCropDialog` |
| `unitdrop` (drag floater) | Qt drag and drop (`QDrag`, `QMimeData`) |
| `unitreport` | `app/ReportDialog` |
| `unit_demo_lib` | not translated (demo) |

`.lfm` form files are recreated as Qt Designer `.ui` files, using the `.lfm`
as the layout reference. The smaller forms can be converted by a script that
maps LCL controls to Qt widgets as a starting point.

## Order of work

1. **Skeleton.** CMake project, Qt 6, CI on Linux, test target, header
   template, `LICENSES/` layout.
2. **Core logic with tests.** `list_utils`, `rfs_utils`, settings and
   language file parsing. Test each against PeaZip's behaviour on the same
   inputs. (Settings and language files, and the file type table of
   `list_utils`: done. The rest of `list_utils` is translated as the
   browser needs it; `rfs_utils` with the file tools in step 6.)
3. **First usable build.** `TaskRunner` plus the 7-Zip command builder and
   listing parser; a minimal window that opens an archive, lists it, tests it
   and extracts it.
4. **File and archive browser.** The main window's browser, address bar,
   bookmarks and history. (Done.)
5. **Creating archives.** Add panel, compression options and presets, the
   other backends one at a time, script export. (Creating archives with
   7-Zip, presets and script export: done. Zstd and Brotli: done. ZPAQ:
   done. ACE and UPX: done. FreeArc, PAQ, LPAQ, QUAD, BALZ and BCM: left
   out for now, as none is packaged for Arch.)
6. **PEA and file tools.** Decide the crypto question (below), then
   `pea.pas`: PEA read/write, split/join, secure delete, compare, hashing,
   with PeaZip-made archives as tests. (Botan 3 chosen. Reading PEA
   archives, `ceazip-pea UNPEA`, encrypted ones included: done; the key
   schedules are translated under the zlib license in `src/pea/PeaKdf.*`.
   Writing them, `ceazip-pea PEA` and the *pea* type of *Add to archive*:
   done. Split and join, `ceazip-pea RFS` and `RFJ` and the *Tools*
   menu: done. Hashing and comparing, `CHECK` and `COMPARE`: done.
   Deleting and secure deleting, `WIPE`: done. Free space wiping
   (`SANITIZE`), benchmarks and previews: not translated for now.)
7. **Remaining dialogs.** Password and keyfile, password manager, comments,
   filters, image tools, web search. (Password and keyfile, password manager: done.
   Comments: done for zip. Filters: done. Selection (`unitselect`): done,
   without PeaZip's "sort by selection". Web search: done. Input
   (`unitinput`): renaming and new folders on the disk done; its search
   and "move to" uses are not translated. Image tools (rotate, resize and
   convert, crop) and the image viewer: done; the viewer's rename and
   secure delete are not. Copy paths (`unitpaths`), keyfiles and random
   passwords (`unitkf`), and the checksum report (`unitreport`; its text
   and hex preview uses are not translated): done.)
8. **Themes, layout options, settings screen.** (Themes: light and dark
   palettes instead of PeaZip's colour and icon themes. Layout: the bars
   and the side panel shown or hidden, the window's size kept. Settings
   screen: Options > Settings, with CeaZip's settings, not PeaZip's
   whole options tab.)
9. **Desktop integration and packaging.** freedesktop files and Flatpak or
   AppImage. (Done: the .desktop entry, AppStream metainfo, a MIME type
   for PEA, CeaZip's own icon, and an Arch PKGBUILD, kept outside this repository for the AUR.
   Flatpak and AppImage: not yet.) (Windows shell extension and installer, macOS bundle and
   services: deferred, see "Platform scope".)

## Do not translate, or check first

These parts of PeaZip's sources are not covered by Giorgio Tani's LGPLv3
grant alone. Each is listed with what to do instead.

**Crypto, hash and checksum library (Wolfgang Ehrhardt, zlib license).**
About 140 units and 54,000 lines. The zlib license does allow translation,
but each altered file must say it is altered and keep Ehrhardt's notice, and
those files would be zlib-licensed, not LGPL. The simpler path is not to
translate it: use [Botan](https://botan.randombit.net/) (BSD-2-Clause), which
covers AES, Twofish, Serpent, EAX mode, HMAC, PBKDF2, SHA-1/2/3, BLAKE2b,
Whirlpool, RIPEMD-160, MD4/MD5, CRC24/CRC32 and Adler-32. CRC16, CRC64 and
ED2K are short enough to write fresh; check BLAKE2s support in the Botan
version we pin. Whatever we pick must reproduce
PeaZip's results bit for bit, which the PEA test archives will check.

**PEA key handling (`fcaes256`, `fctf256`, `fcsp256`, `fca256`, `fcrypts`,
`fcryptt`).** Ehrhardt and Tani, zlib license. This is the exact key
derivation the PEA format depends on, so it probably has to be translated
rather than replaced. Do it under the zlib terms: keep both authors'
notices, mark the files as altered, use `SPDX-License-Identifier: Zlib`, and
add `LICENSES/Zlib.txt`.

**Drag and Drop Component Suite (`dragdropfilesdll.src/`).** Anders
Melander's Delphi library, adapted to Lazarus by Michael Köcher. Its
Lazarus package declares CC BY-SA 3.0. Windows-only and not needed: Qt's
drag and drop does the same job. Do not translate.

**`metadarkstyle/`.** Code from Double Commander by Richard Yu and
Alexander Koblov, under MIT and LGPL-2.1-or-later. It patches the LCL on
Windows for dark mode. Qt has its own dark mode handling, so it is not
needed. Do not translate.

**Backend programs (`res/bin/`).** 7-Zip and p7zip (LGPL-2.1, and 7-Zip's
RAR code carries the unRAR restriction), FreeArc, PAQ, LPAQ and ZPAQ (GPL),
UPX (GPL), Brotli (MIT), Zstd (BSD or GPLv2), BCM (LGPL and Apache-2.0),
zpaqfranz. These are separate programs that CeaZip runs, not code to
translate. On Linux, depend on the system packages. If we ship binaries on
Windows or macOS, ship their license files too (PeaZip keeps them in
`res/share/copying/third-parties/`).

**Icons (`res/share/icons/`) and the PeaZip logo.** They are in PeaZip's
LGPL repository with no separate license, but they are PeaZip's visual
identity. The LGPL gives no trademark rights, so CeaZip should have its own
name, logo and icons; use theme icons (`QIcon::fromTheme`) for toolbar
actions.

**Themes (`res/share/themes/*.theme.7z`).** PeaZip's built-in theme is
marked LGPLv3 in the code, but each theme archive records its own author and
license. Check each theme's `theme.txt` before bundling any of them.

**Language files (`res/share/lang/*.txt`).** 55 translations by volunteer
translators, each with a "Translated by" line. They ship inside PeaZip's
LGPL repository and are maintained in
[peazip/PeaZip-Translations](https://github.com/peazip/PeaZip-Translations),
which has no license file of its own. CeaZip ships them with every
translator's credit in `lang/` (see `lang/CREDITS.md`), as part of
PeaZip's LGPL repository; the owner's call, made on 2026-12-09. They are
unchanged except for the header corrections listed in `lang/CREDITS.md`
(so far `pt-br.txt`'s language name, 2026-12-17), which
`tools/peazip/import_translations.py` makes on every import.
Strings that CeaZip changes need new translations anyway.

**Help PDF (`res/share/peazip_help.pdf`).** PeaZip's manual. Not
translated or bundled; CeaZip writes its own documentation.

**`PeaZip.ShellEx/`.** Already C++ and LGPLv3, so it can be adapted
directly when Windows integration starts. Keep its header and mark it
modified.

## License notes

- CeaZip is `LGPL-3.0-or-later`, matching PeaZip's "version 3 or any later
  version" grant. Qt 6 is available under the LGPLv3, so they combine
  cleanly.
- Every translated file keeps Giorgio Tani's copyright line and states that
  it is a modified translation, with a date (GPLv3 section 5a, which the
  LGPLv3 incorporates). Use the template in [file-header.md](file-header.md).
- Anyone distributing CeaZip binaries must offer the corresponding source.
  Publishing releases from this public repository covers that.
- New license texts go in `LICENSES/`, named by SPDX identifier.
