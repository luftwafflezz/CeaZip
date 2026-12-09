# File and Archive Browser (Step 4, Piece 1) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn CeaZip's main window into PeaZip's browser: one list that walks folders on disk and steps into archives like folders, with back, forward, up, an address bar and a side panel.

**Architecture:** Pure logic in `ceazip_core`: `Location` (a place on disk or inside an archive, with address parsing), `NavigationHistory`, `ArchiveTree` (a folder index over a 7-Zip listing) and new settings. The window swaps two models in one `QTreeView`: `QFileSystemModel` on disk, `ArchiveModel` (one folder, or flat) inside an archive. All location changes go through one `navigate()`.

**Tech Stack:** C++20, Qt 6.4+ (Core, Widgets, Test), CMake/Ninja, 7-Zip.

**Spec:** `docs/superpowers/specs/2026-12-09-file-browser-design.md`

## Global Constraints

- Qt 6.4 is the floor (CI: Ubuntu 24.04); no API newer than Qt 6.4.
- GCC and Clang build with `-DCEAZIP_WARNINGS_AS_ERRORS=ON`; tests run with `CEAZIP_REQUIRE_7Z=1`.
- `ceazip_core` links QtCore only.
- New window texts use `tr()`. Where PeaZip has the same text, use PeaZip's exact English (search `src/core/DefaultTexts.cpp`), so `PeaZipTranslator` translates it; e.g. *Browse packages and disk images* is `txt_8_0_forcebrowse`: "Browse non-canonical archive types (containers, disk images, installers,...)".
- Files translated from Pascal carry the header in `docs/file-header.md` (source: PeaZip `a0fcc32`); new CeaZip-only files carry the short header used by `src/app/Startup.h`.
- Double-clicking never executes a file: other files go to `QDesktopServices::openUrl`.
- Disk view hides hidden files (`QFileSystemModel`'s default filter); typed addresses may still name them. (Call made in planning.)
- Addresses must be absolute or start with `~`; relative typed addresses are rejected. The command line makes arguments absolute against the working folder first. (Call made in planning.)

## Review Focus

The five inputs the spec implies but no task's main tests exercise, most likely first:

1. **Archive listings with odd paths**: a folder recorded as `dir/`, the same folder recorded twice, `./` prefixes. Expected: one folder each, browsable. Test: `ArchiveTree` rows `trailingSlash`, `duplicateFolder` (Task 3).
2. **Spaces and non-ASCII in typed addresses** (`~/My Files/fotos été.zip/a b`). Expected: parsed like any other. Test: `parseAddress` row `spacesAndAccents` (Task 1).
3. **A disk folder without read permission.** Expected: location unchanged, status bar says it cannot be opened. Test: `unreadableFolderIsRefused` (Task 6).
4. **Up at `/`.** Expected: Up disabled, `parent()` of `/` is `/`. Tests: `parent` row `root` (Task 1), `upDisabledAtRoot` (Task 6).
5. **The archive changes on disk while browsed** (rewritten between visits). Expected: re-entering lists it again instead of reusing the cached listing. Test: `changedArchiveIsListedAgain` (Task 6).

---

### Task 1: Location, address parsing and `canBrowse`

**Files:**
- Create: `src/core/Location.h`, `src/core/Location.cpp` (CeaZip header)
- Modify: `src/core/FileTypes.h/.cpp` (add `canBrowse`), `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/tst_filetypes.cpp`
- Test: `tests/tst_location.cpp`

**Interfaces:**
- Produces:
  ```cpp
  namespace ceazip::core {
  struct Location {
      QString archive; // empty on disk
      QString folder;  // disk: absolute clean path; archive: "" root or "a/b"
      bool isInArchive() const { return !archive.isEmpty(); }
      friend bool operator==(const Location &, const Location &) = default;
  };
  Location diskLocation(const QString &folder);                       // QDir::cleanPath
  Location archiveLocation(const QString &archive, const QString &folder = {}); // trims '/'
  Location parent(const Location &);
  QString addressText(const Location &);
  enum class PathKind { Missing, Folder, File };
  using PathProbe = std::function<PathKind(const QString &absolutePath)>;
  using BrowseRule = std::function<bool(const QString &filePath)>;
  struct Target { Location location; QString selected; };
  std::optional<Target> parseAddress(const QString &text, const QString &homePath,
                                     const PathProbe &probe, const BrowseRule &canBrowse);
  PathKind probeDisk(const QString &absolutePath); // QFileInfo, follows links
  bool canBrowse(const QString &path, bool browsePackages); // in FileTypes
  }
  ```

- [ ] **Step 1: Write the failing tests** in `tests/tst_location.cpp` (data-driven, `QTEST_GUILESS_MAIN`):
  - `parent`: `/home/u` → `/home`; `root`: `/` → `/`; archive `"/d/a.zip","x/y"` → `"/d/a.zip","x"`; archive root → disk `/d`.
  - `addressText`: disk `/home/u` → `"/home/u"`; archive root → `"/d/a.zip"`; archive `"x/y"` → `"/d/a.zip/x/y"`.
  - `parseAddress` with a fake probe over a map {`/home/u`: Folder, `/home/u/docs`: Folder, `/home/u/a.zip`: File, `/home/u/notes.txt`: File, `/home/u/My Files`: Folder, `/home/u/My Files/fotos été.zip`: File} and a rule "ends with `.zip`":
    - `"~"` → disk `/home/u`; `"~/docs/"` → disk `/home/u/docs`;
    - `"/home/u/a.zip"` → archive root; `"~/a.zip/x/y/"` → archive `"x/y"`;
    - `"~/notes.txt"` → disk `/home/u`, selected `"notes.txt"`;
    - `"~/notes.txt/x"` → nothing; `"~/missing"` → nothing; `"docs"` (relative) → nothing; `""` → nothing;
    - `spacesAndAccents`: `"~/My Files/fotos été.zip/a b"` → archive `"/home/u/My Files/fotos été.zip"`, folder `"a b"`.
  - In `tst_filetypes.cpp`, `canBrowse` rows: `.zip` → true; `.iso` with browsePackages false → false, true → true; `.pea`, `.zst`, `.zpaq` → false; `.txt` → false.
- [ ] **Step 2: Run** `ctest --test-dir <build> -R 'tst_location|tst_filetypes' --output-on-failure`. Expected: FAIL (link errors until stubs exist; add stubs, then assertion failures).
- [ ] **Step 3: Implement** in `src/core/Location.cpp`. `parseAddress`: expand a leading `~`, require an absolute path, `QDir::cleanPath`, then walk components from `/`: Folder → keep walking; File → if `canBrowse`, the rest is the inner folder; else if it is the last component, its folder with `selected`; else nothing; Missing → nothing. `canBrowse` = `opensAsArchive(path, browsePackages) && backendFor(path) == Backend::SevenZip`.
- [ ] **Step 4: Run** the same command. Expected: PASS.
- [ ] **Step 5: Commit** `git commit -m "Add browser locations and address parsing"`.

### Task 2: Navigation history

**Files:**
- Create: `src/core/NavigationHistory.h/.cpp`; Test: `tests/tst_navigationhistory.cpp`
- Modify: `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `core::Location` (Task 1).
- Produces:
  ```cpp
  class NavigationHistory {
  public:
      explicit NavigationHistory(const Location &start);
      const Location &current() const;
      void visit(const Location &);            // no-op when equal to current
      std::optional<Location> backTarget() const;
      std::optional<Location> forwardTarget() const;
      void goBack();                           // only after the window reached backTarget()
      void goForward();
      static constexpr int kMaxBack = 100;
  };
  ```
  Peek-then-commit lets the window move only once an archive listing succeeds.

- [ ] **Step 1: Write the failing tests**: `startsWithNothingBack`; `visitThenBack` (back target is the start; after `goBack`, current is the start and forward target is the visited place); `visitClearsForward`; `repeatedVisitAddsNothing`; `backLimit` (101 visits: exactly 100 back steps).
- [ ] **Step 2: Run** `ctest … -R tst_navigationhistory`. Expected: FAIL.
- [ ] **Step 3: Implement** with two `QList<Location>` stacks.
- [ ] **Step 4: Run.** Expected: PASS.
- [ ] **Step 5: Commit** `"Add navigation history for the browser"`.

### Task 3: Archive tree

**Files:**
- Create: `src/core/ArchiveTree.h/.cpp` (header: modified translation of `filter_archivecontent`, `peach.pas`); Test: `tests/tst_archivetree.cpp`
- Modify: `src/core/CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `core::ArchiveListing`, `core::ArchiveEntry` (`src/core/backends/ArchiveListing.h`).
- Produces:
  ```cpp
  class ArchiveTree {
  public:
      ArchiveTree() = default;
      explicit ArchiveTree(const ArchiveListing &listing);
      // The listing's entries, in order, then synthetic folders. Entry paths
      // stay as listed (extraction needs them).
      const QList<ArchiveEntry> &items() const;
      int listedCount() const;                       // entries from the listing
      QList<int> children(const QString &folder) const; // indexes into items()
      bool contains(const QString &folder) const;    // "" always true
      static QString normalized(const QString &path); // drops leading "/", "./", trailing "/"
  };
  ```

- [ ] **Step 1: Write the failing tests** (helper builds a listing from `{path, isFolder}` pairs):
  - `allFoldersRecorded` (7z style): root children are `dir`, `b.txt`; `dir` children `dir/a.txt`, `dir/c d.txt`.
  - `noFoldersRecorded` (zip style, `a/b/c.txt` only): synthetic `a` and `a/b`, both `isFolder`, names `a` and `b`; `items().size() == 3`; `listedCount() == 1`.
  - `leadingSlashAndDot`: `/x/y.txt` and `./z.txt` browse under `x` and the root.
  - `trailingSlash`: a folder listed as `dir/` is one folder `dir`; `duplicateFolder`: `dir` listed twice gives one child at the root.
  - `emptyArchive`: root has no children; `contains("")` true; `contains("nope")` false.
  - `largeArchiveBuildsQuickly`: 200,000 files across 1,000 folders; under 1,000 ms with `#ifdef NDEBUG` (only check correctness otherwise).
- [ ] **Step 2: Run** `ctest … -R tst_archivetree`. Expected: FAIL.
- [ ] **Step 3: Implement**: one pass over entries keyed by `normalized(path)`, a `QHash<QString,int>` of folder path → item index, creating missing parents as synthetic items, and a `QHash<QString, QList<int>>` of children.
- [ ] **Step 4: Run.** Expected: PASS.
- [ ] **Step 5: Commit** `"Index archive listings by folder"`.

### Task 4: Browser settings and the versioned PeaZip import

**Files:**
- Modify: `src/core/Settings.h/.cpp`, `src/app/Startup.h/.cpp`, `src/app/main.cpp`, `tests/tst_settings.cpp`, `tests/tst_startup.cpp`

**Interfaces:**
- Produces:
  ```cpp
  enum class ArchiveView { Browse, Flat };
  bool Settings::browsePackages() const;   void setBrowsePackages(bool);   // "browse/packages", default true
  ArchiveView Settings::archiveView() const; void setArchiveView(ArchiveView); // "browse/archiveView": "browse"|"flat"
  static constexpr int Settings::kImportVersion = 2;
  int Settings::importVersion() const; // "import/version"; 1 when imported before versions existed; 0 never
  // Imports each key whose version is newer than importVersion() and that has no value yet; records kImportVersion.
  void Settings::importPeaZipConf(const PeaZipConfData &, const QString &sourcePath);
  // Replaces importPeaZipSettingsOnce: imports when importVersion() < kImportVersion and the conf is readable.
  bool app::importPeaZipSettings(core::Settings &, const QString &peazipConfPath);
  ```
  Key versions: `language/file` and `extract/overwritePolicy` 1; `browse/packages` (`forcebrowse`: "1" true, "0" false, else skip) and `browse/archiveView` (`browserstyle`: "0","20" Browse; "1","21" Flat; else skip) 2.

- [ ] **Step 1: Write the failing tests** in `tst_settings.cpp`: `browseDefaults` (true, Browse); `browseRoundTrip`; `importsBrowseSettings` (data rows for each `forcebrowse` and `browserstyle` value above, plus `"7"` skipped); `importVersion` (0 new; `kImportVersion` after import); `olderImportGetsNewKeys` (write `import/peazipConf` without `import/version` and `language/file=de.txt` via `QSettings` directly; import a conf with `lang_file=it.txt`, `forcebrowse=0`: language stays `de.txt`, `browsePackages()` false, version 2); `setValuesAreKept` (version 1, `browse/packages` already true, conf says 0: stays true). In `tst_startup.cpp`, rename to `importPeaZipSettings`; `existingSettingsAreNotReplaced` becomes `existingValuesAreKept` (returns true, language unchanged); add `currentVersionImportsNothing`.
- [ ] **Step 2: Run** `ctest … -R 'tst_settings|tst_startup'`. Expected: FAIL.
- [ ] **Step 3: Implement**: a key table `{settings key, conf name, version, converter}` drives `importPeaZipConf`; `main.cpp` calls `importPeaZipSettings`.
- [ ] **Step 4: Run** the full suite. Expected: PASS.
- [ ] **Step 5: Commit** `"Add browser settings and import new PeaZip settings on upgrade"`.

### Task 5: ArchiveModel shows one folder or the flat listing

**Files:**
- Create: `src/app/FoldersFirstProxy.h/.cpp`
- Modify: `src/app/ArchiveModel.h/.cpp`, `src/app/CMakeLists.txt`, `tests/tst_archivemodel.cpp`

**Interfaces:**
- Consumes: `core::ArchiveTree` (Task 3).
- Produces:
  ```cpp
  void ArchiveModel::setListing(const core::ArchiveListing &); // builds the tree; shows the root
  const core::ArchiveListing &ArchiveModel::listing() const;
  void ArchiveModel::showFolder(const QString &folder);         // browse view
  void ArchiveModel::showFlat();                                // every listed entry, full paths
  bool ArchiveModel::isFlat() const; QString ArchiveModel::folder() const;
  const core::ArchiveTree &ArchiveModel::tree() const;
  static constexpr int ArchiveModel::IsFolderRole = Qt::UserRole + 3;
  // PathRole keeps the listed path (synthetic folders: their normalized path).
  class FoldersFirstProxy : public QSortFilterProxyModel; // folders before files in both sort orders, using IsFolderRole
  ```
  Name column: the item's name in browse view, its full path in flat view (keeping the " *" encrypted mark).

- [ ] **Step 1: Write the failing tests**: `showsRootFolder` (fixture `list-7z.txt` parsed with `sevenZipListingFromRun`; root rows are its top-level items); `showsSubfolderByName`; `flatShowsEveryEntryWithPaths` (row count equals `listing().entries.size()`); `syntheticFoldersAreFolders` (zip-style listing); `foldersFirstBothOrders` (proxy sorted by name ascending and descending: folder rows come first both times).
- [ ] **Step 2: Run** `ctest … -R tst_archivemodel`. Expected: FAIL.
- [ ] **Step 3: Implement**: the model keeps a `QList<int>` of shown item indexes; reset on `showFolder`/`showFlat`. Remove the "0"/"1" prefix from `sortData` (the proxy now does it).
- [ ] **Step 4: Run** the full suite (window tests still pass: `MainWindow` keeps calling `setListing`, then `showFlat()` until Task 6).
- [ ] **Step 5: Commit** `"Show one archive folder at a time, folders first"`.

### Task 6: The browser window: navigation on disk and in archives

**Files:**
- Modify: `src/app/MainWindow.h/.cpp`, `tests/tst_mainwindow.cpp`, `tests/CMakeLists.txt`
- Create test: `tests/tst_browser.cpp` (`ceazip_add_test(tst_browser LIBRARIES CeaZip::App)`, needs 7-Zip like `tst_mainwindow`, same `CEAZIP_REQUIRE_7Z` rule)

**Interfaces:**
- Consumes: Tasks 1–5.
- Produces (public on `MainWindow`):
  ```cpp
  void navigate(const core::Location &);      // a visit; archives list first, location changes on success
  void showTarget(const core::Target &);      // navigate, then select target.selected
  void goBack(); void goForward(); void goUp();
  core::Location location() const;
  bool isReading() const;                     // an archive listing is pending
  void openArchive(const QString &path);      // navigate(archiveLocation(path))
  QString archivePath() const;                // location().archive
  ```
  Object names for tests: actions `back`, `forward`, `up`; `QLineEdit` `addressBar`. The window starts at `QDir::homePath()`.

- [ ] **Step 1: Write the failing tests** in `tst_browser.cpp`. Fixture (in `initTestCase`): `HOME` set to a temporary folder holding `folder/inner/`, `notes.txt`, `plain.7z` (as in `tst_mainwindow`: `dir/a.txt`, `dir/c d.txt`, `b.txt`), `hidden.7z` (`-ppw -mhe=on`), `x.pea` (any bytes), `locked/` (mode 000); a handler object registered with `QDesktopServices::setUrlHandler("file", …)` records opened URLs. Tests (helper `activateRow(name)` finds the row whose name column matches and emits `m_view->activated(index)`; `QTRY_` waits for `QFileSystemModel`):
  - `startsInHome`: `location()` is disk `$HOME`; `notes.txt` is listed.
  - `entersFolder`; `entersArchiveByActivation` (root rows `dir`, `b.txt`); `entersArchiveFolder`.
  - `upFromArchiveRootSelectsArchive`: after Up, location is `$HOME` and the selected row is `plain.7z`.
  - `backAndForwardAcrossArchive`.
  - `upDisabledAtRoot`: after `navigate(diskLocation("/"))`, action `up` is disabled.
  - `typedAddresses` (data rows): `~/folder` → disk; `~/plain.7z/dir` → archive `"dir"`; `~/notes.txt` → `$HOME`, `notes.txt` selected; `~/missing` and `~/plain.7z/nope` → location unchanged, address text restored, status bar mentions it.
  - `opensOtherFilesWithDesktop`: activating `notes.txt` records `file://$HOME/notes.txt`; location unchanged.
  - `unsupportedArchiveSaysSo`: activating `x.pea` records nothing, location unchanged, status bar non-empty.
  - `fileInsideArchiveSaysExtractFirst`.
  - `cancelledPasswordStays` (from `hidden.7z`, cancel the dialog: location unchanged).
  - `navigatingAwayCancelsReading`: start `openArchive(hidden.7z)`, then `goUp()` before answering; the password dialog (if shown) is closed by the test; after both settle, location is the up target and `isReading()` is false.
  - `movingInsideArchiveNeedsNo7z`: enter `plain.7z`, rename it, activate `dir`: rows shown, no warning dialog.
  - `reenteringUsesCachedPassword`: enter `hidden.7z` (answer `pw`), go up, go back: no password dialog the second time.
  - `changedArchiveIsListedAgain`: enter `plain.7z`, go up, add a file to it with `7z a`, go back: the new file is listed.
  - `unreadableFolderIsRefused`: activating `locked` leaves the location unchanged with a status message (skip when running as root).
  - `currentFolderDeletedGoesToParent`: inside `folder/inner`, remove it: `QTRY_COMPARE` location is `folder`.
  - Update `tst_mainwindow.cpp`: `startsEmpty` becomes `startsInHomeFolder`; tests that count 4 rows or select `dir/c d.txt` set `m_settings->setArchiveView(core::ArchiveView::Flat)` in `init()`, so they keep testing extraction unchanged.
- [ ] **Step 2: Run** `ctest … -R 'tst_browser|tst_mainwindow' --timeout 300`. Expected: FAIL.
- [ ] **Step 3: Implement** in `MainWindow`:
  - Navigation bar above the list: back, forward, up actions (PeaZip texts if present, theme icons `go-previous`, `go-next`, `go-up`) and the address bar; keys Alt+Left, Alt+Right, Backspace and Alt+Up, Ctrl+L, Esc (cancel reading).
  - `QFileSystemModel` (root `/`) shown directly in the list on disk; `FoldersFirstProxy` over `ArchiveModel` inside archives. Swapping models replaces the view's selection model: reconnect `selectionChanged` after every `setModel`.
  - Each listing gets its own `launcher::TaskRunner` and a generation number; a result whose generation is not the current one is ignored and the runner deleted. Starting any navigation stops the pending runner.
  - Cache: archive path, its `lastModified()` and size at listing time, the listing and password. Reuse only when both still match.
  - Disk folders: refuse when `QFileInfo` says it is not a readable, executable folder. Watch the shown folder with `QFileSystemWatcher`; when it disappears, navigate to the nearest existing parent.
  - Selecting after Up and in `showTarget`: select once `QFileSystemModel::directoryLoaded` fires for the folder (or at once if already loaded).
  - Activation rules from the spec (`canBrowse`, `QDesktopServices::openUrl`, status messages); `updateActions` enables Extract/Test only inside an archive; `selectedPaths()` uses `PathRole`.
- [ ] **Step 4: Run** the full suite with `--timeout 300`. Expected: PASS.
- [ ] **Step 5: Commit** `"Browse folders on disk and inside archives"`.

### Task 7: Side panel, flat toggle, options and the command line

**Files:**
- Modify: `src/app/MainWindow.h/.cpp`, `src/app/main.cpp`, `tests/tst_browser.cpp`, `tests/tst_languagemenu.cpp` (only if menu layout changes break it)

**Interfaces:**
- Consumes: Tasks 1–6, `Settings::archiveView`, `Settings::browsePackages`.
- Produces: object names `folderTree` (a `QTreeView` in a left side panel inside a `QSplitter`, folders only via a second `QFileSystemModel` with `QDir::Dirs | QDir::NoDotAndDotDot`), `sidePanelSelector` (a `QComboBox` with one entry, the folder tree, for piece 2 to extend), action `flatView` (checkable, enabled inside archives), action `browsePackages` (checkable, Options menu).

- [ ] **Step 1: Write the failing tests** in `tst_browser.cpp`: `treeFollowsLocation` (after entering `folder/inner`, the tree's current index is that path); `clickingTreeNavigates` (emit `clicked` on the tree index for `folder`: location is `folder`, also from inside an archive); `flatToggleKeepsLocation` (inside `plain.7z/dir`, check `flatView`: 4 rows with full paths, location still `dir`, no back step added; uncheck: `dir`'s rows; the setting is saved); `activatingFolderInFlatViewBrowsesIt`; `browsePackagesOption` (unchecking makes `canBrowse` false for a `.iso` fixture file: activating it goes to `QDesktopServices`; setting saved).
  Command line: move the starting logic into `app::startTarget(const QStringList &arguments, const core::Settings &, QString *message)` in `Startup.h/.cpp` and test it in `tst_startup.cpp`: no argument → home; a folder; an archive → its root; a plain file → its folder with it selected; a missing path → home with a message; a relative path resolved against the working folder.
- [ ] **Step 2: Run** `ctest … -R 'tst_browser|tst_startup|tst_languagemenu'`. Expected: FAIL.
- [ ] **Step 3: Implement**: splitter with the side panel (selector above the tree) and the list; `flatView` switches `ArchiveModel` and saves `archiveView`; the tree's `clicked` calls `navigate(diskLocation(path))`; `main.cpp` passes `QCoreApplication::arguments()` to `startTarget`, calls `showTarget`, and shows the message if any.
- [ ] **Step 4: Run** the full suite. Expected: PASS.
- [ ] **Step 5: Commit** `"Add the side panel, flat view toggle and browse options"`.

### Task 8: Documentation and verification

**Files:**
- Modify: `README.md` (browsing, the command line, the new options), `docs/translation-plan.md` (step 4: piece 1 done, piece 2 next)

- [ ] **Step 1:** Update both documents.
- [ ] **Step 2:** Fresh GCC and Clang builds with warnings as errors, `CEAZIP_REQUIRE_7Z=1 ctest`: Expected `100% tests passed`.
- [ ] **Step 3:** ASan/UBSan Clang build and `ctest --timeout 300`: Expected `100% tests passed`, no sanitizer reports.
- [ ] **Step 4:** Screenshots (offscreen) of the window on a folder and inside an archive folder; send them to the user.
- [ ] **Step 5:** Commit, push, open a ready PR against `main`, bind it and turn on Auto-fix (the user's standing preference).
