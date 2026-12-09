# Bookmarks and history (step 4, piece 2): design

Completes step 4 of the [translation plan](../../translation-plan.md): the
side panel's bookmarks and history, with a one-time import from PeaZip.
Source: PeaZip `a0fcc32` (`peach.pas`: `load_bookmarks`, `save_bookmarks`,
`addtobookmarks`, `extractbookmarkname`, `autobookmarks`; `conf.txt` groups
`[save history of recent archives]` and `[save history of recent
directories]`).

## Why

PeaZip's side panel switches between Bookmarks, Filesystem and History.
People coming from PeaZip have bookmarks and recent archives they expect to
find.

## Goals

- **Bookmarks** of places on disk and inside archives, with PeaZip's fields:
  view (browse or flat), description, use count, last use and creation
  date. *Add to Bookmarks* (Ctrl+D) bookmarks the location shown;
  *Remove bookmark* removes the one selected in the side panel; a
  *Bookmarks* menu lists them. Activating one (double-click or Enter, as
  in the file list) goes there and counts the use; its view applies to
  that visit and does not replace the saved default view.
- **History**: the 8 most recent archives and the 8 most recent folders
  (PeaZip's `srec1..8`, `srecf1..8`), recorded as the browser enters them,
  shown in the side panel and openable from there; *Clear history*; and
  PeaZip's `savehistory` switch (on by default; off records nothing).
- **Side panel**: the selector lists Bookmarks, Filesystem and History, as
  PeaZip's does; Filesystem stays the default.
- **Import** (import version 3): `srec*`, `srecf*` and `savehistory` from
  `conf.txt`, and the bookmarks from `bookmarks.txt` beside it, only when
  CeaZip has no bookmarks yet. Without PeaZip, CeaZip starts with default
  bookmarks: the home folder and the XDG user folders that exist.

## PeaZip's bookmarks.txt

UTF-8, optional BOM; a single line `" "` means no bookmarks. Each bookmark
is 8 lines: view (`0` browse, `1` flat, `2` search results; older files have
text), path, include filter, exclude filter, description, use count, last
use, creation date (`yyyy-mm-dd hh:mm:ss`). A `" "` line ends the list.
Folders end with `/`. An archive bookmark's include filter names the folder
inside it (`docs/*`).

Mapping (calls made in this design):
- A path ending in `/` is a folder on disk; another path is a folder if the
  disk says so, else an archive if CeaZip can browse it. Other files
  (PeaZip also bookmarks selected files) are skipped: CeaZip bookmarks
  places.
- The include filter becomes the folder inside an archive: `*` or empty is
  the root; `a/b/*` is `a/b`; a filter with other wildcards is the root.
  The exclude filter is dropped (CeaZip has no content filter yet).
- View `1` is flat; anything else browses.
- Paths that are empty or not absolute (PeaZip's special places such as
  "Computer's root") are skipped.

## Design

- `core/Bookmarks`: `struct Bookmark { Location location; bool flat;
  QString description; int uses; QDateTime lastUsed, created; }`,
  `bookmarkName()`, `parsePeaZipBookmarks(text, probe)`,
  `readPeaZipBookmarks(path, probe)`, `addBookmark()` (no duplicates by
  location), `recordUse()`.
- `core/History`: `withRecent(list, path, max = 8)`: the path first, no
  duplicates, at most max.
- `core/Settings`: `bookmarks()`, `setBookmarks()`, `hasBookmarks()` (a
  list was saved, even an empty one), `recentArchives()`,
  `recentFolders()` and setters, `saveHistory()`; import version 3.
- `app/Startup`: `importPeaZipSettings` also imports `bookmarks.txt` when
  upgrading from a version below 3 and CeaZip has no bookmarks;
  `ensureDefaultBookmarks(settings, home, folders)` fills an empty, never
  saved list.
- `MainWindow`: a stacked side panel driven by the selector; bookmark and
  history lists (`QTreeWidget`); the actions and the Bookmarks menu; history
  is recorded in `commit()`.

## Testing

Parser rows for each mapping rule above, BOM and CRLF, the `" "` markers,
a record cut short at the end of the file; settings round trips and the
version 3 import; startup import and defaults; window tests for adding,
opening (with its view and use count) and removing bookmarks, recording,
opening and clearing history, and the save-history switch.
