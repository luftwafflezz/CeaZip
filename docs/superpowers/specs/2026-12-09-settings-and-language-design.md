# Settings and language files: design

Step 2 of the [translation plan](../../translation-plan.md), the settings
and language parts. Source: PeaZip commit `a0fcc32`.

## Why

Everything after this (the step 4 browser's bookmarks and history, the
options screen, every new dialog) needs somewhere to keep options and
needs its strings to be translatable from the start. A PeaZip user moving
to CeaZip should keep their language and the options CeaZip already has.

## Goals

- CeaZip keeps its own settings, and imports a PeaZip `conf.txt` once.
- CeaZip's interface shows in the language chosen, using PeaZip's language
  files, without changing how window code is written (`tr()` stays).
- English never depends on any file being present.

## Non-goals

- An options screen (step 8). The language is chosen from a small menu.
- Switching language without restarting.
- Writing PeaZip's `conf.txt` format, or keeping CeaZip and PeaZip
  settings in sync after the first import.
- Bundling PeaZip's translations (see Constraints).
- Importing settings CeaZip has no use for yet. The reader understands the
  whole file, so later steps can import more without touching it.

## Anti-goals

- Importing a value into the wrong setting. An unrecognised or differently
  laid out `conf.txt` must import less, never import wrongly.
- A language file with missing, extra or reordered keys shifting every
  string after the difference (PeaZip's positional reading does this).

## Constraints

- Linux only. QtCore only in `core/`.
- File headers as in [file-header.md](../../file-header.md); code
  translated from PeaZip names its units (`peach.pas`, `unitgwrap.pas`,
  `list_utils.pas`).
- The PeaZip-Translations repository has no license file, so translations
  other than Giorgio Tani's English are read from where PeaZip is
  installed (or a folder the user fills), never copied into this
  repository. Test fixtures are small files written for CeaZip.

## Approaches

**Settings storage** (decided: own INI plus import). CeaZip saves named
keys with `QSettings` in `~/.config/CeaZip/CeaZip.conf` and imports a
PeaZip `conf.txt` once. The alternative, reading and writing PeaZip's
positional format, would tie every new CeaZip setting to PeaZip's fixed
line order.

**How window code gets translated text** (decided: B).

- A. Window code asks by PeaZip key (`text("txt_extract")`). Mirrors
  PeaZip, but rewrites existing code and needs invented keys for strings
  PeaZip lacks.
- **B. Keep `tr()`; a `QTranslator` maps English to the chosen language
  through PeaZip's keys.** No change to window code, and a later move to
  Qt `.ts` files needs none either. A string is translated only when its
  English matches PeaZip's; code can still ask by key where wording must
  differ.
- C. Convert PeaZip's language files to `.ts`/`.qm` at build time. Needs
  the files in the repository, which the license question rules out.

**Reading language files by key, not by position.** PeaZip assigns each
line to a fixed variable and ignores the `txt_` names. CeaZip reads the
names, so files from other PeaZip versions still line up.

## Design

### `core/PeaZipConf`: read a PeaZip `conf.txt`

Translated from `load_conf`, `readconf_file`, `readconf_colors` and
`readconf_defaults` (`peach.pas`), and `read_header` (`list_utils.pas`).

- Layout: optional UTF-8 BOM; theme path; the theme block
  (`readconf_colors`, 11 lines); `[language]`; the language file name;
  then 242 more groups, each a blank line, a `[label]` line and one or
  more value lines.
- A schema table lists the groups in order: the expected label and the
  names of its value lines. Names are PeaZip's variable names
  (`extopt7z`, `indir`, `srec1`…`srec8`), so each value can be traced to
  PeaZip's code. The table is generated from `readconf_defaults` (names
  and line counts) and `writeconf_defaults` (labels) by a script kept in
  `tools/peazip/`, so it can be regenerated for a newer PeaZip.
- `readPeaZipConf(path)` returns the theme path, the language file name
  and a name-to-raw-string map. It stops at the first group whose label
  differs from the table, or at the end of the file. Values read before
  that point are kept, and the result says how many groups were read and
  why it stopped.
- `findPeaZipConf()` returns PeaZip's configuration on Linux:
  `$XDG_CONFIG_HOME/peazip/conf.txt` (normally `~/.config/peazip/`), or
  an empty string.

### `core/Settings`: CeaZip's settings

- A thin typed wrapper over `QSettings` (INI format, organisation and
  application name "CeaZip").
- Settings now: `language/file` (default `default.txt`, meaning built-in
  English) and `extract/overwritePolicy` (default Skip).
- `importPeaZipConf(const PeaZipConfData &)` sets those two from
  `lang_file` and `extopt7z`. `extopt7z` 0 to 3 map to Skip,
  RenameExtracted, RenameExisting and Overwrite, as PeaZip passes them to
  7z (`-aos`, `-aou`, `-aot`, `-aoa`); 4 (ask, in PeaZip's console mode)
  and anything unreadable keep the default.
- The import is recorded (`import/peazipConf` = source path and date), so
  it happens once.

### `core/DefaultTexts`: English built in

- A generated table of every `txt_` key and its English text, from
  `load_default_texts` in `peach.pas` and `unitgwrap.pas` (Giorgio
  Tani's LGPL code). Same generator folder as the conf schema.

### `core/LanguageFile`: read a PeaZip language file

Translated from `load_texts`, `valorize_headers` and `valorize_text`
(`peach.pas`) and the PeaLauncher loader in `unitgwrap.pas`.

- Checks the first line is `=== PeaZip language file ===` (or PeaZip's
  accepted `== PeaZip language file ===`); reads the language name,
  version, translators, last reviser and revision date.
- Reads every `key: value` line in the text groups into a map; the value
  is the text after the first `": "` as in PeaZip. Keeps the about text.
- Tolerates the BOM and CRLF line endings. Missing keys are left out;
  callers fall back to English.
- `findLanguageFiles()` lists files from CeaZip's own folder
  (`~/.local/share/CeaZip/lang`, then `/usr/share/ceazip/lang`) and an
  installed PeaZip's (`/usr/share/peazip/lang`,
  `/usr/lib/peazip/res/share/lang`, `/opt/peazip/res/share/lang`), the
  first found winning for each file name.

### `app/PeaZipTranslator`: `tr()` through PeaZip's files

- A `QTranslator` built from the English table and one language file.
  It maps each English text to its key (the first key in table order wins
  when two keys share the same English) and returns the language file's
  text for that key.
- Matching tries the source text as is, then without `&` mnemonics and a
  trailing `...` or `:`, putting the `...` or `:` back on the result.
  No match returns an empty string, so Qt shows the English.

### Startup and the Language menu

- `main.cpp`: on first start (no `import/peazipConf` and no language set)
  import PeaZip's `conf.txt` if found and say so in the status bar; then
  install the translator for the chosen language unless it is English or
  the file cannot be found or read.
- A *Language* submenu (under a new *Options* menu) lists the language
  files found, by the name in their header, plus English. Choosing one
  saves it and says it applies after restarting CeaZip.
- Extract uses `extract/overwritePolicy`.

## Testing

- `PeaZipConf`: a fixture written by a test helper in the documented
  layout with distinctive values; files that stop early, have a renamed
  label in the middle, lack the BOM, use CRLF. A local, uncommitted check
  against a real PeaZip 11.4 `conf.txt` confirms where reading stops.
- `Settings`: import mapping for every `extopt7z` value, the
  once-only import, defaults, round trip through `QSettings` in a
  temporary folder.
- `DefaultTexts`: count and spot checks against known keys.
- `LanguageFile`: CeaZip-written fixtures (header, groups, about text,
  BOM/CRLF, a missing key, a value containing ": ", a bad first line).
- `PeaZipTranslator`: exact, mnemonic and ellipsis matches, no match,
  shared English.
- Startup: the import and translator selection as functions in
  `ceazip_app`, tested without `main()`.

## Left to the builder

- Exact class and function names, and how the schema table is laid out in
  C++.
- Generator script details (Python, run by hand; its output is committed).
