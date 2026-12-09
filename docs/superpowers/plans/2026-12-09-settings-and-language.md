# Settings and Language Files Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** CeaZip keeps its own settings, imports a PeaZip `conf.txt` once, and shows its interface in a language read from PeaZip's language files through Qt's `tr()`.

**Architecture:** QtCore-only readers in `src/core/` (PeaZip conf, language files, settings, generated tables of PeaZip's conf layout and English texts); a `QTranslator` and startup wiring in `src/app/`. Tables are generated from PeaZip's Pascal by a committed Python script.

**Tech Stack:** C++20, Qt 6.4+ (Core, Widgets, Test), CMake, Python 3 (generator only).

**Spec:** `docs/superpowers/specs/2026-12-09-settings-and-language-design.md`

## Global Constraints

- Linux only; `src/core/` links QtCore only.
- Headers per `docs/file-header.md`; translated files name their Pascal units and revision `a0fcc32`.
- No PeaZip translation file (other than text written for CeaZip) is committed; fixtures are CeaZip-written.
- Settings file: `QSettings` native format, organisation and application "CeaZip" (`~/.config/CeaZip/CeaZip.conf`).
- Keys: `language/file` (default `default.txt` = built-in English), `extract/overwritePolicy` (default Skip), `import/peazipConf`, `import/date`.
- `extopt7z` 0,1,2,3 → Skip, RenameExtracted, RenameExisting, Overwrite; anything else keeps the default.
- Builds warning-free with GCC and Clang under `CEAZIP_WARNINGS_AS_ERRORS=ON`.

## Review Focus

1. A `conf.txt` from another PeaZip version whose layout differs mid-file: import only what precedes the first mismatched label (Task 2 test `stopsAtMismatchedLabel`).
2. A `conf.txt` with CRLF line endings or without a BOM: read the same values (Task 2 tests `crlf`, `noBom`).
3. The saved language file was uninstalled or is unreadable: start in English, no error dialog (Task 6 test `missingLanguageFallsBackToEnglish`).
4. A language file with a wrong first line, or truncated before its text group: rejected (Task 4 tests `rejectsWrongDeclaration`, `rejectsTruncatedHeader`).
5. A hand-edited settings file with an out-of-range or non-numeric overwrite policy: Skip (Task 3 test `invalidPolicyIsSkip`).

---

### Task 1: Generated tables (conf layout, English texts)

**Files:**
- Create: `tools/peazip/generate_tables.py`, `tools/peazip/README.md`
- Create: `src/core/PeaZipConfSchema.h`, `src/core/PeaZipConfSchema.cpp` (generated)
- Create: `src/core/DefaultTexts.h`, `src/core/DefaultTexts.cpp` (generated)
- Test: `tests/tst_generatedtables.cpp`

**Interfaces:**
- Produces:
  - `struct PeaZipConfGroup { std::string_view label; bool blankBefore; std::span<const std::string_view> names; };`
  - `std::span<const PeaZipConfGroup> peazipConfGroups();` (in order; first is `[language]`)
  - `std::span<const std::string_view> peazipConfThemeNames();` (the 12 lines before `[language]`, first `theme_path`)
  - `struct DefaultText { std::string_view key; std::string_view english; };` (UTF-8)
  - `std::span<const DefaultText> defaultTexts();` (peach.pas order, then unitgwrap.pas)
  - `QString defaultText(QStringView key);` (empty when unknown)

- [ ] **Step 1: Tests** `groupCount` (243), `firstGroupIsLanguage` (label `[language]`, `blankBefore` false, names `{"lang_file"}`), `knownGroups` (label of group holding `extopt7z` is `[overwrite / skip policy using 7z binary]`; `srec1`..`srec8` in the `[save history of recent archives]` group after `savehistory`), `lastGroup` (names `{"algo_7zenc"}`), `themeNames` (12, first `theme_path`, last `temperature`), `textCount` (equals the number of `txt_` lines in `default.txt` 11.4 is not assumed; assert ≥ 1380), `knownTexts` (`txt_11_0_good` → `Good`; a text with an apostrophe from `''` unescaped: `txt_11_2_funexp` contains `app's`), `unknownText` (empty).
- [ ] **Step 2: Run, expect compile failure.**
- [ ] **Step 3: Write the generator.** Reads `peach.pas` (`readconf_colors`, `readconf_defaults`, `writeconf_defaults`, `load_default_texts`) and `unitgwrap.pas` (`load_default_texts`); a bare `readln(conf,s);` is a skipped line, any other read names the assigned variable (strip `FormPeach.`, `.Caption`, `[n]`→`n`); pairs reads with the writer's labels and fails loudly if counts differ. Writes the two `.cpp` files with the translated-file header.
- [ ] **Step 4: Run generator, build, tests pass.**
- [ ] **Step 5: Commit.**

### Task 2: `core/PeaZipConf`

**Files:** Create `src/core/PeaZipConf.h/.cpp`; Test `tests/tst_peazipconf.cpp`

**Interfaces:**
- Consumes: Task 1 tables.
- Produces:
  - `struct PeaZipConfData { enum class Stop { EndOfLayout, EndOfFile, LabelMismatch, CannotRead }; Stop stop; int groupsRead; QString expectedLabel; QString foundLabel; QHash<QString, QString> values; QString value(const QString &name) const; };`
  - `PeaZipConfData parsePeaZipConf(QStringView text);`
  - `PeaZipConfData readPeaZipConf(const QString &path);`
  - `QString findPeaZipConf();` (`$XDG_CONFIG_HOME/peazip/conf.txt`, else `~/.config/peazip/conf.txt`; empty if absent)

- [ ] **Step 1: Tests** with a helper `writeConf(int groups, QString labelOverride…)` that builds text from the Task 1 tables with value `v:<name>`: `fullFile` (EndOfLayout, 243 groups, `extopt7z` = `v:extopt7z`, `theme_path`, `lang_file`), `stopsAtMismatchedLabel` (label 100 renamed → LabelMismatch, groupsRead 99, values of group 100 absent, expected/found labels reported), `endOfFile` (cut inside group 50 → EndOfFile, groupsRead 49, group 50 values absent), `crlf`, `noBom` / `bom`, `emptyValues` (empty `srec3` read as empty string), `cannotRead` (missing path → CannotRead), `findUsesXdgConfigHome`.
- [ ] **Step 2: Run, expect failure.**
- [ ] **Step 3: Implement.** Theme block first (12 lines), then each group: if `blankBefore` read a line (any content), read the label line and compare exactly, then read the group's value lines; only complete groups are stored.
- [ ] **Step 4: Tests pass.**
- [ ] **Step 5: Local check (not committed):** read `~/.config/peazip/conf.txt` (PeaZip 11.4) with a scratch program; record where it stops in the PR description.
- [ ] **Step 6: Commit.**

### Task 3: `core/Settings`

**Files:** Create `src/core/Settings.h/.cpp`; Test `tests/tst_settings.cpp`

**Interfaces:**
- Consumes: `PeaZipConfData` (Task 2), `OverwritePolicy` (`core/backends/SevenZipCommand.h`).
- Produces: `class Settings { public: Settings(); explicit Settings(const QString &iniPath); QString languageFile() const; void setLanguageFile(const QString &); OverwritePolicy overwritePolicy() const; void setOverwritePolicy(OverwritePolicy); bool peazipImported() const; void importPeaZipConf(const PeaZipConfData &, const QString &sourcePath); void sync(); };`

- [ ] **Step 1: Tests** `defaults`, `roundTrip` (new `Settings` on the same file reads back), `importMapsOverwritePolicy` (data-driven 0..3; 4, `x`, missing → Skip), `importLanguage` (`lang_file` = `it.txt`; empty keeps `default.txt`), `importRecorded` (`peazipImported()` true, `import/peazipConf` = source path), `invalidPolicyIsSkip` (file edited to `7` and `abc`).
- [ ] **Step 2–4: fail, implement, pass.** Policy stored as the `extopt7z` number.
- [ ] **Step 5: Commit.**

### Task 4: `core/LanguageFile`

**Files:** Create `src/core/LanguageFile.h/.cpp`; Create fixtures `tests/data/lang/{xx.txt,yy.txt}` (CeaZip-written, few keys); Test `tests/tst_languagefile.cpp`

**Interfaces:**
- Produces:
  - `struct LanguageFile { QString languageName, version, translators, lastRevisedBy, lastRevision; QHash<QString, QString> texts; QString aboutText; QString text(const QString &key) const; };`
  - `std::optional<LanguageFile> parseLanguageFile(QStringView text);`
  - `std::optional<LanguageFile> readLanguageFile(const QString &path);`
  - `struct LanguageFileInfo { QString fileName; QString path; QString languageName; };`
  - `QStringList languageFolders();` (writable GenericDataLocation + `/CeaZip/lang`; each GenericDataLocation + `/ceazip/lang`, + `/peazip/lang`; `/usr/lib/peazip/res/share/lang`; `/opt/peazip/res/share/lang`)
  - `QList<LanguageFileInfo> findLanguageFiles(const QStringList &folders);` (`*.txt` that parse; first folder wins per file name; sorted by language name)

- [ ] **Step 1: Tests** `header`, `textsFromAllGroups` (PeaZip and PeaLauncher groups), `valueAfterFirstColonSpace` (`txt_a: x: y` → `x: y`), `aboutText`, `bomAndCrlf`, `acceptsTwoEqualsDeclaration`, `rejectsWrongDeclaration`, `rejectsTruncatedHeader`, `missingKeyIsEmpty`, `findFirstFolderWins`, `findSkipsInvalidFiles`.
- [ ] **Step 2–4: fail, implement, pass.**
- [ ] **Step 5: Commit.**

### Task 5: `app/PeaZipTranslator`

**Files:** Create `src/app/PeaZipTranslator.h/.cpp`; Test `tests/tst_peazipttranslator.cpp`

**Interfaces:**
- Consumes: `defaultTexts()` (Task 1), `LanguageFile` (Task 4).
- Produces: `class PeaZipTranslator : public QTranslator { public: PeaZipTranslator(const QList<std::pair<QString, QString>> &englishByKey, const QHash<QString, QString> &translatedByKey, QObject *parent = nullptr); static std::unique_ptr<PeaZipTranslator> fromLanguageFile(const core::LanguageFile &); QString translate(const char *, const char *, const char *, int) const override; bool isEmpty() const override; };`

- [ ] **Step 1: Tests** `exactMatch`, `mnemonicStripped` (`&Extract` matches `Extract`), `ellipsisKept` (`Extract...` → translated + `...`), `colonKept`, `noMatchIsEmpty`, `untranslatedKeyIsEmpty`, `sharedEnglishFirstKeyWins`, `installedTranslatorTranslatesTr` (install into the app, `QCoreApplication::translate("x", "Good")`).
- [ ] **Step 2–4: fail, implement, pass.**
- [ ] **Step 5: Commit.**

### Task 6: Startup

**Files:** Create `src/app/Startup.h/.cpp`; Modify `src/app/main.cpp`, `src/app/CMakeLists.txt`; Test `tests/tst_startup.cpp`

**Interfaces:**
- Consumes: Tasks 2–5.
- Produces: `bool importPeaZipSettingsOnce(core::Settings &, const QString &peazipConfPath);` (true when it imported) and `std::unique_ptr<PeaZipTranslator> translatorFor(const QString &languageFile, const QStringList &folders);` (nullptr for `default.txt`, missing or unreadable files)

- [ ] **Step 1: Tests** `importsOnce`, `noConfNoImport`, `unreadableConfNoImport` (CannotRead → not recorded), `englishNeedsNoTranslator`, `findsLanguageInFolders`, `missingLanguageFallsBackToEnglish`.
- [ ] **Step 2–4: fail, implement, pass.** `main.cpp`: create `Settings`, import, install translator before creating the window, pass settings to the window, status note when imported.
- [ ] **Step 5: Commit.**

### Task 7: Main window uses settings; Language menu

**Files:** Modify `src/app/MainWindow.h/.cpp`; Modify `tests/tst_mainwindow.cpp`

**Interfaces:**
- Consumes: `Settings` (Task 3), `findLanguageFiles`, `languageFolders` (Task 4).
- Produces: `explicit MainWindow(core::Settings &settings, QWidget *parent = nullptr);`

- [ ] **Step 1: Tests** (existing ones construct with a temporary `Settings`): `extractUsesOverwritePolicy` (existing file kept with Skip, replaced with Overwrite), `languageMenuListsFiles` (fixture `xx.txt` in `$XDG_DATA_HOME/CeaZip/lang` appears by its language name; English entry present and checked), `choosingLanguageSavesIt`.
- [ ] **Step 2–4: fail, implement, pass.** Choosing a language shows "takes effect after restart".
- [ ] **Step 5: Commit.**

### Task 8: Docs and verification

- [ ] README: settings location and import, language files and where they are looked for.
- [ ] Translation plan: note step 2 progress (settings, language done; `list_utils`, `rfs_utils` remain).
- [ ] Clean GCC and Clang builds with warnings as errors; full `ctest`; ASan/UBSan run.
- [ ] Run the app against the installed PeaZip's Italian file and capture a screenshot.
- [ ] Commit, push, open PR.
