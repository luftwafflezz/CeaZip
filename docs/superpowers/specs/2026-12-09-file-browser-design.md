# File and archive browser (step 4, piece 1): design

Step 4 of the [translation plan](../../translation-plan.md) is the file and
archive browser. It is built in two pieces:

1. **The browser** (this design): one view that walks folders on disk and
   steps into archives as if they were folders, with an address bar, back,
   forward and up, and a side panel.
2. **Bookmarks and history** (a later design): the side panel's bookmarks
   and history, with a one-time import of PeaZip's `bookmarks.txt` and its
   recent archives and folders.

Source: PeaZip `a0fcc32` (`peach.pas`: `open_archive_fromname`,
`filter_archivecontent`, the browse-or-open rule; `list_utils.pas`:
`testext`).

## Why

CeaZip today only shows an archive picked with the Open dialog, as one flat
list of full paths. PeaZip's main window is a browser: it opens on a folder,
and archives are entered by double-clicking them like folders. People coming
from PeaZip expect that, and every later feature (creating archives from
selected files, file tools, bookmarks) acts on what the browser shows.

## Goals

- **One list for disk and archives.** The window opens on a folder.
  Double-clicking a folder enters it. Double-clicking a file follows PeaZip's
  rule from `core::opensAsArchive()` (PR 5): an archive is entered like a
  folder; anything else opens in its own application.
- **Folders inside archives.** Inside an archive the list shows one folder's
  contents (PeaZip's "browse" mode), folders first. A toggle switches to
  PeaZip's "flat" mode: every item with its full path, as CeaZip shows today.
- **Navigation:** back, forward and up buttons, and an editable address bar.
  Up from an archive's root goes to the folder holding the archive, with the
  archive selected.
- **PeaZip's layout:** toolbar; navigation buttons and address bar above the
  list; a left side panel beside the list, holding a folder tree of the disk
  in this piece (bookmarks and history join it in piece 2); status bar.
- **Starting place:** the home folder; or a folder or archive given on the
  command line (`ceazip some.7z`, `ceazip ~/Downloads`).
- **Settings, imported from PeaZip where it has them:**
  - *Browse packages and disk images* (PeaZip's `forcebrowse`, on by
    default), in the Options menu; it feeds `opensAsArchive()`.
  - *Archive view*, browse or flat (PeaZip's `browserstyle`: 0 and 20 are
    browse, 1 and 21 flat). CeaZip remembers the last choice.

## Non-goals (this piece)

- Bookmarks, persistent history of recent archives and folders, and their
  import: piece 2.
- Opening a file inside an archive (PeaZip extracts it to a temporary folder
  and opens it). Double-clicking a file inside an archive does nothing in
  this piece except select it; the status bar says to extract it first. A
  follow-up adds temporary extraction.
- Archives inside archives, searching, the content filter, flat view of disk
  folders, thumbnails, and file operations on disk (copy, move, delete,
  rename).
- An archive folder tree in the side panel: the tree shows the disk only.
- Matching PeaZip's look or icons: CeaZip uses its own (system theme icons
  for now).

## Anti-goals

- No 7-Zip run per folder change inside an archive: the archive is listed
  once on entering it, and moving between its folders only filters that
  listing in memory.
- The window must stay responsive in large folders and large archives (a
  folder of 50,000 files; an archive of 200,000 items).
- Double-clicking must never run or open a file the user only meant to
  browse: unknown types open with the desktop's default application through
  `QDesktopServices`, never by executing the file.

## Constraints

- Qt 6.4+ Widgets, C++20, Linux only; CI builds with GCC and Clang with
  warnings as errors on Ubuntu 24.04 (Qt 6.4).
- Window code goes through `tr()`, so `PeaZipTranslator` translates what
  matches PeaZip's English.
- Pure logic lives in `ceazip_core` (QtCore only) with Qt Test coverage; the
  window is tested offscreen with `tst_mainwindow`-style tests.
- New Pascal-derived files carry the "modified translation" header from
  `docs/file-header.md`.

## Approaches

The main choice was what feeds the list.

- **A. Two models in one list (chosen).** `QFileSystemModel` on disk, which
  reads folders in the background and follows changes on disk; the side
  panel's tree shares it. Inside an archive, `ArchiveModel` shows one folder
  of a listing kept in memory. The list switches its columns when entering
  or leaving an archive, as PeaZip's does.
- B. One model of CeaZip's own for both sides: one set of columns, but
  CeaZip would have to reread folders and keep large folders responsive
  itself, which `QFileSystemModel` already does.
- C. Ask 7-Zip for one folder at a time: 7-Zip cannot list one folder, so
  each click would rescan the whole archive. Ruled out.

## Design

### Core (QtCore, tested)

- **`core/Location`**: where the browser is.
  `struct Location { QString archive; QString folder; }`. On disk, `archive`
  is empty and `folder` an absolute, clean path. Inside an archive,
  `archive` is the archive's absolute path and `folder` a path inside it
  (`""` is the root, `"docs/img"` a folder; no leading or trailing `/`).
  Functions:
  - `Location parent(const Location &)`: the parent folder; from an
    archive's root, the folder holding the archive. The disk root's parent
    is itself.
  - `QString addressText(const Location &)`: what the address bar shows:
    the disk path; inside an archive, the archive path then the inner
    folder, `"/home/u/a.zip/docs/img"`.
  - `std::optional<Target> parseAddress(const QString &text, ...)`: the
    reverse, for typed addresses and the command line.
    `struct Target { Location location; QString selected; }`. `~` expands
    to the home folder; a trailing `/` is ignored. It walks the path from
    the left: the longest prefix that is an existing folder; if the next
    component is a file CeaZip can browse (see `canBrowse` below), the rest
    is a folder inside it. A path that ends at any other file gives its
    folder, with `selected` naming the file, as a file manager does. Takes
    a file-system probe (a function telling folder, file or missing) and the
    browse rule, so it is testable without disk access. Returns nothing for
    a path that does not exist on disk. Whether a folder inside an archive
    exists is only known after listing it; the window treats a missing one
    like a missing path.
  - `bool canBrowse(const QString &path, bool browsePackages)`:
    `opensAsArchive()` and handled by 7-Zip (`backendFor()` is
    `Backend::SevenZip`). PEA, ZPAQ, PAQ, LPAQ, QUAD, ACE, FreeArc, Brotli
    and Zstd files open as archives in PeaZip but need backends CeaZip does
    not have yet; double-clicking one says so in the status bar instead of
    running 7-Zip on it or handing it to another application. In
    `core/FileTypes`.
- **`core/NavigationHistory`**: back and forward stacks of `Location`.
  `visit(loc)` pushes the current place onto back and clears forward (no
  entry when `loc` equals the current place); `back()` and `forward()`
  return the place to go and move the current one across; `canGoBack()`,
  `canGoForward()`. Up is a visit. Session only; at most 100 entries back.
- **`core/ArchiveTree`**: an index over an `ArchiveListing` for browsing.
  - Built once per listing: for every folder path, the row numbers of its
    direct children in the listing. Folders the listing does not record
    (common in zip files) are added as synthetic folder items derived from
    file paths, so every folder can be entered.
  - `children(folder)`: the items directly inside a folder.
  - `contains(folder)`: whether a folder exists.
  - Building is linear in the number of items; `children()` does no
    scanning.
  - Item paths use `/`; a leading `/` or `./` in a listed path is dropped
    for indexing, so such archives still browse.
- **`core/Settings`** gains `browsePackages()` (default true) and
  `archiveView()` (`Browse` default, or `Flat`), each with a setter, both
  imported from PeaZip's `conf.txt` (`forcebrowse`, `browserstyle`).
- **Import of settings added later.** Today the import runs once, on the
  first start, so someone who already imported would never get these two.
  The import records a version (`import/version`; 1 is what PR 4 imported,
  2 adds these keys). On start, when PeaZip's `conf.txt` exists and the
  recorded version is older, only the keys added since are imported, and
  only those CeaZip has no value for yet. A first start imports everything
  and records the current version. Later pieces bump the version when they
  import more.

### App

- **`ArchiveModel`** shows either one folder (`setFolder(tree, folder)`) or
  the flat listing.
- **Flat view.** Flat is a way of showing the archive, not a place: it
  lists every item of the archive with its full path, whatever folder the
  location names. Switching between browse and flat is not a history step
  and leaves the location as it is, so switching back shows the same
  folder. The address bar shows the location as usual. In flat view,
  activating a folder row switches to browse view in that folder (a
  visit); Up, back and forward work on locations as in browse view. Folder rows: name, type "Folder", no size (synthetic
  folders have no dates either). Sorting keeps folders before files in both
  directions, as PeaZip does.
- **`MainWindow`**:
  - Layout: a splitter with the side panel (folder tree of the disk, folders
    only, sharing the disk model) and the list; above the list, a
    navigation bar (back, forward, up, the address bar as a `QLineEdit`, and
    the browse/flat toggle when inside an archive).
  - `navigate(const Location &)`: the one way the location changes; it
    updates the model, address bar, tree selection, history and actions.
    Entering an archive lists it with 7-Zip in the background as now; the
    location changes only once the listing succeeds, so a failed or
    cancelled listing leaves the user where they were. While listing, the
    list shows the previous place and the status bar says "Reading
    archive…".
  - Navigation stays available while an archive is being read. Any new
    navigation, and Esc in the list, cancels the pending listing
    (`TaskRunner::stop()`); a result that arrives for a cancelled listing is
    ignored. This replaces today's "Still opening…" refusal.
  - The listing of the archive last shown is kept with its password, so
    going back into it, or moving inside it, does not run 7-Zip again or ask
    for the password again. Entering a different archive replaces it.
  - Double-click and Enter open the current item: folder → enter; file
    inside an archive → status bar message; file on disk →
    `opensAsArchive(path, settings.browsePackages())` decides entering it,
    otherwise `QDesktopServices::openUrl`. A file that opens as an
    archive but that CeaZip cannot browse yet (`canBrowse()` false) gets a
    status bar message instead.
  - Keys: Backspace and Alt+Up go up; Alt+Left and Alt+Right go back and
    forward; Ctrl+L focuses the address bar.
  - Typed address: Enter navigates; a path that does not exist leaves the
    location unchanged, restores the address text and says so in the status
    bar.
  - If the folder shown on disk disappears, the window goes to its nearest
    existing parent.
  - Extract, Extract selected and Test act on the archive shown and are
    enabled only inside an archive. Extract selected with folders inside a
    browsed folder extracts the folders' contents too (7-Zip does, given the
    folder path). Selected items keep their full paths inside the archive,
    as today: selecting `img` while browsing `docs` extracts to
    `out/archive/docs/img/…`. Paths relative to the browsed folder (what
    PeaZip's "extract here" variants offer) need extraction to a temporary
    folder and are a follow-up.
  - `openArchive(path)` stays and navigates to the archive's root.
- **`main.cpp`**: a positional argument chooses the starting place through
  `parseAddress` (folder → that folder; archive CeaZip can browse → its
  root; another file → its folder with the file selected; missing → home,
  with a status bar message).

## Testing

- Core, data-driven: `parent` and `addressText` for disk and archive
  places; `parseAddress` with a fake probe (nested folders, archive with
  inner folder, `~`, trailing `/`, missing paths, a non-archive file in the
  middle); `NavigationHistory` (visit clears forward, repeated visit, back
  then forward, the 100 limit); `ArchiveTree` with listings that record
  every folder, none of them (zip style), leading `/` and `./`, and an
  empty archive; build time for 200,000 items stays under a second in
  Release.
- Settings: defaults, round trip, import of `forcebrowse` and each
  `browserstyle` value; the versioned import (version 1 settings get the
  new keys without losing values set since; values already set are kept;
  a current version imports nothing).
- Window (offscreen, temporary home folder and fixture archives):
  - starts in the given folder;
  - entering a folder and an archive by activation;
  - Up from an archive's root selects the archive;
  - back and forward across disk and archive;
  - the flat toggle;
  - typed addresses: folder, archive with inner folder, a plain file
    (its folder, file selected), a missing path, a missing folder inside an
    archive;
  - navigating away while an archive is being read cancels the listing,
    and a late result is ignored;
  - double-clicking a `.pea` file shows the status message and runs
    nothing;
  - opening a text file goes to `QDesktopServices` (intercepted with
    `QDesktopServices::setUrlHandler`);
  - a cancelled password leaves the location unchanged;
  - moving inside an archive does not run 7-Zip again.
- Existing tests keep passing; the window tests' expectations change where
  an archive's root now shows only its top-level items.

## Calls made in writing this up

Settled by the designer, not asked of the user; listed so they can be
checked: the flat view rules; navigation cancels a pending listing; archives
needing other backends get a status message; a typed path to a plain file
selects it in its folder; Extract selected keeps full paths; the versioned
import of settings added later.

## Left to the builder

- Column sets and widths on disk (`QFileSystemModel`'s own columns are fine).
- Icons: system theme icons with the existing fallbacks.
- The side panel's exact widgets, as long as piece 2 can add bookmarks and
  history to it (a panel with a selector, as PeaZip has, fits).
- How the window keeps the listing cache (the rule above is what matters).
