# CeaZip

CeaZip is an archive manager for Linux written in C++ with Qt 6. It is a
translation of [PeaZip](https://github.com/peazip/PeaZip), Giorgio Tani's
free archive manager written in Free Pascal/Lazarus.

The work is at its start: see [docs/translation-plan.md](docs/translation-plan.md)
for how PeaZip's sources map to CeaZip and the order the translation will
follow.

For now CeaZip targets Linux only. Windows and macOS support will be added once stable.

## Building

CeaZip needs:

- CMake 3.21 or later and a C++20 compiler (GCC 11+ or Clang 14+)
- Qt 6.4 or later, with the Core, Gui, Widgets and Concurrent modules
  (and Test, for the unit tests)
- Ninja is recommended but not required

To run, CeaZip needs [7-Zip](https://www.7-zip.org/) (`7zz`, `7z` or `7za`),
which does the archive work. CeaZip looks for it in this order: the
program named by the `CEAZIP_7Z` environment variable, a `7z` folder next
to the `ceazip` program, then `PATH`. The main window tests also use it,
and are skipped when it is missing.

Configure, build and run the tests:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

The program is `build/src/app/ceazip`.

Installing (`sudo cmake --install build`, to `/usr/local` unless
`-DCMAKE_INSTALL_PREFIX` says otherwise) puts in the programs, PeaZip's
language files, a menu entry, the icon, a software centre description,
and a file type for PEA archives. Under `/usr/local`, run
`update-mime-database /usr/local/share/mime` and
`gtk-update-icon-cache /usr/local/share/icons/hicolor` afterwards so the
desktop sees them (packages do this through their hooks). Caja
and Thunar look for their right-click menus under `/usr` only, so
those need `-DCMAKE_INSTALL_PREFIX=/usr`.

### Arch Linux

The `ceazip` package's PKGBUILD is kept outside this repository, for the
AUR. It builds the latest release tag and runs the tests. Building
Thunar's menu needs `thunar` installed.

Build options:

| Option | Default | Effect |
|---|---|---|
| `CEAZIP_BUILD_TESTS` | `ON` | Build the Qt Test unit tests in `tests/`. |
| `CEAZIP_THUNAR_PLUGIN` | `ON` | Build Thunar's right-click menu, when `thunarx-3` (Thunar's development files) is found. |
| `CEAZIP_WARNINGS_AS_ERRORS` | `OFF` | Fail the build on compiler warnings (CI turns it on). |

### Installing the dependencies

CeaZip needs Qt 6.4 or later, zlib and Botan 3 (for PEA archives). On
Arch:

```sh
sudo pacman -S base-devel cmake ninja pkgconf qt6-base zlib botan 7zip
```

On Debian or Ubuntu (24.04 or later), Botan 3 is not packaged yet: build
it from source as the CI workflow does (`.github/workflows/build.yml`),
then:

```sh
sudo apt install build-essential cmake ninja-build pkg-config zlib1g-dev qt6-base-dev qt6-base-dev-tools 7zip
```

On Fedora:

```sh
sudo dnf install gcc-c++ cmake ninja-build pkgconf zlib-devel botan3-devel qt6-qtbase-devel 7zip
```

### Using CeaZip

CeaZip opens on your home folder, or on the folder or archive given on
the command line (`ceazip ~/Downloads/photos.zip`). Like PeaZip, it
browses folders and archives in one list:

- Double-click a folder to enter it, and an archive to look inside it as
  if it were a folder. Other files open with your desktop's application.
- *Back*, *Forward* and *Up* (Alt+Left, Alt+Right, Alt+Up or Backspace)
  move around, and *Refresh* (F5) reads the folder or archive shown
  again; the address bar takes a path to go to (Ctrl+L), including
  a folder inside an archive (`~/photos.zip/2026/summer`).
- The side panel switches between *Bookmarks*, *Filesystem* (the folder
  tree of the disk) and *History* (the last eight archives and folders
  you opened). *Bookmarks > Add to Bookmarks* (Ctrl+D) bookmarks the
  place shown, including a folder inside an archive and its view;
  right-click a bookmark to remove it. *Go > Clear history* empties the
  history, and *Options > Save history data* stops recording it.
- Inside an archive, *Flat view* (F6) lists every item with its path
  instead of one folder at a time. Extract, Extract selected and Test act
  on the archive shown. Extract makes a folder named after the archive
  (`_extracted` added when a file has that name); as in PeaZip, a
  compressed tarball (`.tar.gz`, `.tar.zst`...) extracts to its files,
  not to the tar inside, and a folder alone in the new folder takes its
  place, so `proj-1.0.tar.gz` gives `proj-1.0/README`, not
  `proj-1.0/proj-1.0/README`. Extract selected finds names that are not
  UTF-8 by pattern (7-Zip takes them no other way) and leaves out the
  other names that pattern matches; when one cannot be left out, it
  refuses, saying why. Telling those names apart is quick for archives as
  they come, but some made so take long: then a dialog shows, whose
  *Cancel*, like closing the window meanwhile, extracts nothing.
  Opening a file inside an archive extracts
  it to a temporary folder in `~/.cache/CeaZip`, without its executable
  bit, and opens it with its application, or browses it if it is an
  archive itself. That folder is removed when CeaZip closes, which first
  offers to save copies of the files changed since (and of files saved
  beside them, but not editors' backups such as `a.txt~` or `a.txt.bak`,
  hidden files, hidden folders made there, or what CeaZip extracted there
  itself); one left by a crash is removed the next time CeaZip starts,
  unless such files are in it: then CeaZip asks whether to open the
  folder, delete it, or keep it. It asks the same about a folder left by
  an older CeaZip, which recorded nothing of what it opened; but not while
  another CeaZip of yours runs (that older one may still be using it) or
  a program has a file in it open, works in it, or runs from it (its
  program or a library), and Delete leaves it if one has since. A kept
  folder (`~/.cache/CeaZip/opened-*`, marked by a `.kept` file in it) is
  not asked about again: delete it yourself once done.
- **File managers' right-click menus.** *Open in CeaZip* (a folder),
  *Add to Archive…*, *Extract Here*, and *Extract Here and Move Archive to
  Trash*, in Dolphin, Thunar, GNOME Files, Nemo, Caja, PCManFM and
  PCManFM-Qt. Each archive is extracted beside itself into a new folder,
  numbered when the name is taken (`photos_1`), so nothing there is
  replaced or skipped. An archive goes to the trash, with all its volumes,
  only once it was extracted whole and without a warning; it is never
  deleted, and it stays where it is when the advanced filters are on or
  the disk has no trash. The menus run `ceazip --extract`,
  `--extract-and-trash` and `--add` with the files, which work from a
  terminal or a script too. GNOME Files needs `nautilus-python`
  (`python3-nautilus` on Debian and Ubuntu) and Caja `python-caja`
  (`python3-caja`); restart the file manager after installing.
- Files dropped on the window from a file manager: one archive is opened;
  anything else goes to *Add to archive*. Folders and archives dropped on
  the bookmarks become bookmarks.
- *Add to archive* (Ctrl+N) creates an archive from the files and
  folders selected: 7z, zip, tar, gzip, bzip2, xz, wim, zstd, brotli or zpaq, with a
  compression level and method, a password (and, for 7z, encrypted file
  names), and splitting into volumes. An existing archive is never added
  to: the new one gets a free name (`notes - 1.7z`). The dialog shows the
  7-Zip command it will run and can save it as a shell script (in
  `~/.local/share/CeaZip/Scripts`; a password is asked when the script
  runs, and the script stops if its archive exists already), and keeps
  named presets of its options (never the password).
  *TAR before*, as PeaZip's, puts the items in a tar first and archives
  that (`docs.tar.zst`, `docs.tar.7z`); it is set by itself when several
  items or a folder go in a type that holds one file (gzip, bzip2, xz,
  zstd, brotli). The tar is made in a hidden folder beside the archive,
  which needs room for it meanwhile, and removed afterwards. For zstd,
  *Long window* passes `--long=31`, which finds repeats up to 2 GB apart
  (good for large tars); CeaZip extracts such archives as any other, while
  `zstd` itself needs `--long=31` again.
- **Keyfiles.** Wherever a password is asked or set, a keyfile can be
  given too, or instead. As in PeaZip, for 7z, zip and the other formats
  that take only a password, the keyfile's SHA-256 (of its first 100 MB,
  in base64) goes before the password, so such archives open in PeaZip
  with the same password and keyfile; PEA archives take the keyfile
  itself (with a keyfile only, the password is `default`, as in PeaZip).
- **Keyfiles and passwords** (*Tools > Keyfiles and passwords...*), as
  PeaZip's: suggests a random password (4 to 64 characters; letters and
  digits only, or all printable characters but the space and quotes),
  creates a keyfile of 256 random bytes (readable by its owner only), and
  gives any file's hash to use as a password. The random numbers come
  from the kernel, not from mouse moves as in PeaZip.
- **Copy paths** (*Edit > Copy paths...*, Ctrl+Shift+C): the selected
  items' paths, one per line (folders end in `/`), to copy; inside an
  archive, the archive's place first.
- **Password manager** (menu *Tools*). A list of passwords, each with what
  it is for, kept encrypted with a master password and/or keyfile in
  PeaZip's own format (AES-256 in EAX mode), as `pm` beside CeaZip's
  settings (`~/.config/CeaZip/pm`); PeaZip's `pm` file can be copied
  there and opened with its master password. Once opened, the password
  prompt offers its passwords by description.
- **Advanced filters** (*Options > Advanced filters...*), as PeaZip's:
  wildcards (`*.log`, `tmp`), one a line, of names to leave out when
  adding and extracting, and of the only names to take when extracting,
  each in subfolders too or not. While they are on, the status bar says
  so. They apply to what 7-Zip adds and extracts; with them on, paths
  with `*` or `?` in them cannot be told from patterns, and adding or
  extracting them is refused. Otherwise CeaZip always passes 7-Zip
  `-spd`, so that names are names: an archive named `q*.7z` is not also
  `qZ.7z`.
- Packages and disk images (`.deb`, `.iso`...) are browsed as archives
  unless *Options > Browse non-canonical archive types* is turned off.
  zstd (`.zst`, `.tzst`) and brotli (`.br`) files are opened, tested,
  extracted and created with the `zstd` and `brotli` programs, when
  installed. ZPAQ archives (`.zpaq`) likewise, with `zpaq` (on Arch, from
  the AUR): items are stored under their own names, archives stored at
  absolute paths extract under the chosen folder, and archives with names
  leading out of it (`../`) are refused. Encrypted ZPAQ archives cannot
  be opened yet (zpaq takes the password only on its command line, where
  other users could read it). ACE archives (`.ace`) are opened, tested and
  extracted whole with `unace` (CeaZip reads their contents itself, as
  `unace`'s own list breaks on long names); encrypted ones, and ones with
  names leading out of the folder or absolute names, are refused. The
  *upx* type of *Add to archive* writes a copy of a program packed with
  `upx`, beside it (`prog - 1`). PEA archives (PeaZip's own format,
  `.pea` and `.000001.pea` volumes) are read by CeaZip itself and tested
  and extracted whole by its `ceazip-pea` program, which takes PeaZip's
  `pea UNPEA` arguments; extraction makes a folder named after the
  archive, as PeaZip does. Encrypted PEA archives (all of PeaZip's
  ciphers, cascades included) ask for their password on opening, as
  their names are encrypted too; CeaZip hands it to `ceazip-pea` over
  standard input (`STDIN` mode), never on its command line. The *pea*
  type of *Add to archive* creates PEA archives with `ceazip-pea PEA`
  (PeaZip's `pea PEA` arguments), with PeaZip's default checks (SHA3-256
  volumes, CRC32 objects, RIPEMD-160 stream) and, with a password,
  SRIATS encryption (AES, Twofish and Serpent; scrypt); they can be split
  into volumes, and PeaZip reads them.
- **Selecting** (menu *Edit*): *Select all*, *Invert selection*, and
  *Select...*, as PeaZip's: items like the current one, by type, first
  letter, attributes, date (this year... this hour, the same year... hour
  as the current item, newer or older) or size (fixed ranges, within 10%
  or 50%, smaller or larger; packed size too in archives), selected,
  added to the selection or taken from it.
- **Web search** (*Tools > Search the web...*), as PeaZip's: the
  current item's name, or any text, searched with one or several of
  PeaZip's 18 engines (Google first) in the desktop's browser. Nothing is
  sent until you press OK.
- **Rename and new folder** (menu *File*, on the disk): *Rename...*
  (F2) with PeaZip's helpers (lower or upper case, a timestamp in four
  styles, the folder's name before or after, back to the name as it was)
  and *New folder...* (Ctrl+Shift+N). Names PeaZip refuses (`/ \ * ? <
  > |`, control characters) are refused, and an existing file or folder
  is never replaced, even one made meanwhile.
- **Image tools** (*Tools > Images*, on the selected images on the disk:
  BMP, PNG, TIFF and JPEG files, as PeaZip's): rotate left, right or
  180°, flip, mirror, resize (to a size or a percentage, or fit inside a
  box) and convert (BMP, ICO, JPEG with its quality, PNG, TIFF, PPM,
  XPM), and crop (pixels or percentages from each side). Each asks
  whether to replace the originals or write new files beside them
  (`name - 1.png`); converting always writes a new file, never over
  another. JPEG orientation tags are applied (they are not written
  back), and other metadata is not kept.
- **Image viewer** (*Tools > Images > View...*): the folder's images, in
  the list's order, from the current one. Right and Left (or Page Down
  and Page Up, Space and Backspace, the wheel) move between them, Home
  and End go to the first and last; + and − zoom by steps, 1 to 5 to
  100%–500%, 0 fits; Enter or F11 goes full screen; Delete moves the
  image to the trash, after asking. More in its right-click menu.
- **Appearance.** *Options > Theme* follows the desktop's colours, or
  uses CeaZip's own light or dark ones whatever the desktop's (drawn with
  Qt's Fusion style). The menu *View* shows or hides the toolbar, the
  address bar, the side panel (F9) and the status bar. The window opens
  again where and as large as it was closed.
- **Settings** (*Options > Settings...*, Ctrl+,): the language, theme,
  history, the window's bars, the archive view, browsing non-canonical
  types, and what extracting does with files already there (skip,
  rename either, or overwrite), in one place; it also shows the 7-Zip
  CeaZip uses.
- **Comments.** The comment of a `.zip` or `.zipx` archive is marked in
  the status bar (its text as the tip) and edited with *Archive >
  Comment...*: loaded from or saved to a text file, and written into the
  archive in place, as PeaZip does, unless the archive changed since it
  was opened; a write that fails part way puts the old comment back.
  Comments that are not UTF-8 (from older programs) are shown but not
  changed. RAR comments, which PeaZip edits with the non-free `rar`, are
  not.
- **File tools** (menu *Tools*). *Split file...* cuts the selected file
  into volumes (`name.001`, `name.002`...) of a size chosen from the
  same presets as archive volumes, with an optional check of each volume
  stored in `name.check`; *Join files* (on a selected `.001` file) puts
  them back together beside them, checking each volume when there is a
  `.check` file. Both run `ceazip-pea RFS` and `RFJ`, which take PeaZip's
  `pea` arguments and write the same files, so PeaZip joins what CeaZip
  splits and the other way round. Existing files are never overwritten:
  the volumes or the joined file take a free name (`name - 1.ext`).
  *Checksums and hashes* shows PeaZip's common algorithms (CRC32, CRC64,
  MD5, RIPEMD-160, SHA-1, BLAKE2s, SHA-256, SHA3-256) of the selected
  files and of the files in the selected folders in a table, as PeaZip's
  report: *Copy* puts it on the clipboard tab-separated, *Save report*
  writes it as txt, tsv or csv, and *Save hashes* writes one algorithm's
  hashes as a list `sha256sum -c` and the like check. And *Compare files*
  compares two files byte by byte (`ceazip-pea CHECK` and `COMPARE`;
  `CHECK` takes all 17 of pea's algorithms, and its `CRC32SAVE`,
  `MD5SAVE`, `SHA1SAVE`, `SHA256SAVE` and `BLAKE2BSAVE` write the same
  hash files as pea, never over an existing one). *Secure delete...*
  lists what it will delete and asks how: to the trash, deleted, or
  overwritten first (zeros, or one to three passes of random data, the
  stronger ones also truncating and renaming before the delete), as
  PeaZip's `pea WIPE` levels (`ceazip-pea WIPE`). Links are removed,
  never followed; files with other hard links are not overwritten, and
  other file systems mounted inside a folder are left. Overwriting
  happens in place and is flushed to the disk, but it cannot reach copies
  kept elsewhere: on SSDs, on file systems that copy on write or journal
  data, in snapshots and in backups, old data may survive.
  Archives that need another program (FreeArc...) cannot be opened yet.

### Settings and languages

CeaZip keeps its settings in `~/.config/CeaZip/CeaZip.conf`. When it
starts, it imports what it can use from PeaZip's settings
(`~/.config/peazip/conf.txt`) and has not imported yet, if PeaZip has
been used on the machine: for now the language, what extraction does
with existing files, whether packages and disk images are browsed, the
browse or flat view, the history of recent archives and folders, and
the bookmarks (from `bookmarks.txt` beside `conf.txt`, when CeaZip has
none of its own). A value already set in CeaZip is never replaced.
Without PeaZip, CeaZip starts with your home folder and your desktop's
user folders (Documents, Downloads...) as bookmarks.

CeaZip's interface is in English. It can show the 52 translations of
PeaZip's language files (besides its three English ones), which CeaZip ships in [lang/](lang/) and installs
to `/usr/share/ceazip/lang`; choose one under *Options > Language* (as in
PeaZip, a language is read at start, so CeaZip offers to restart, back
where it was). Files in `~/.local/share/CeaZip/lang`
come first, and an installed PeaZip's are used too. Texts that PeaZip
does not have stay in English.

### Source layout

| Directory | Contents |
|---|---|
| `src/core/` | `ceazip_core` library: QtCore-only logic (no GUI code), including the 7-Zip command builder and output parser in `backends/`. |
| `src/launcher/` | `ceazip_launcher` library: runs backend programs and reports their progress (QtCore only). |
| `src/pea/` | `ceazip_pea` library and the `ceazip-pea` program: PEA archives (QtCore, zlib and Botan). See `docs/pea-format.md`. |
| `src/thunar/` | The plugin with Thunar's right-click menu. The other file managers' are in `data/file-managers/`. |
| `src/app/` | The `ceazip` Qt Widgets application (`ceazip_app` library plus `main.cpp`). |
| `tests/` | Qt Test unit tests, one per module; `tests/data/` holds captured 7-Zip output. |
| `cmake/` | Shared CMake settings (warnings, Qt defines). |
| `tools/pea/` | Makes the PEA test archives in `tests/data/pea` with PeaZip's own `pea`. |
| `tools/peazip/` | Generator for the tables taken from PeaZip's sources (`conf.txt` layout, English texts). |

More modules (`crypto/`, `platform/`) are added as
their translation starts; see the plan's "Target layout".

## License

CeaZip is free software under the **GNU Lesser General Public License,
version 3 or (at your option) any later version** (`LGPL-3.0-or-later`).

- [LICENSE](LICENSE): the LGPLv3 text.
- [LICENSES/](LICENSES/): every license text used in the repository,
  including the GPLv3, which the LGPLv3 builds on.
- [NOTICE](NOTICE): copyright and attribution notices.

Every source file carries an SPDX license identifier. Files translated from
PeaZip keep PeaZip's copyright notice and say that they are modified
translations; the header to use is in
[docs/file-header.md](docs/file-header.md).

## Credits

CeaZip is based on **PeaZip**, Copyright (C) 2006-2026 Giorgio Tani,
released under the LGPLv3. All credit for PeaZip's design, features and
original code belongs to Giorgio Tani and PeaZip's contributors.

The translations in [lang/](lang/) are PeaZip's, by its volunteer
translators, each credited in its file and in
[lang/CREDITS.md](lang/CREDITS.md), which also lists the few header lines
CeaZip corrected.

CeaZip is an independent project and is not affiliated with or endorsed by
the PeaZip project. Please report CeaZip problems here, not to PeaZip.
