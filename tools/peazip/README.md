# Tables generated from PeaZip's sources

`generate_tables.py` reads PeaZip's Pascal sources and writes two C++ files,
which are committed:

| File | From | Contents |
|---|---|---|
| `src/core/PeaZipConfSchema.cpp` | `peach.pas`: `readconf_defaults`, `writeconf_defaults` | The line layout of PeaZip's `conf.txt`: each group's label and the names of its value lines. |
| `src/core/DefaultTexts.cpp` | `load_default_texts` in `peach.pas` and `unitgwrap.pas` | PeaZip's built-in English texts, by text group and key. |
| `src/core/FileTypeTable.cpp` | `testext` in `list_utils.pas` | File extensions and the type code PeaZip gives each. The special cases in `testext` are in `src/core/FileTypes.cpp`. |

The script is run by hand when CeaZip moves to a newer PeaZip revision:

```sh
git clone https://github.com/peazip/PeaZip.git /path/to/PeaZip
git -C /path/to/PeaZip checkout <commit>
python3 tools/peazip/generate_tables.py /path/to/PeaZip --revision <short commit>
```

Then rebuild, run the tests, and update the revision in
`docs/translation-plan.md`.

How it reads the Pascal:

- **Layout.** The groups and how many value lines each has come from
  `writeconf_defaults`, parsed statement by statement (`begin`/`end`,
  `if`/`then`/`else`, `try`/`except`), so conditional writes count once.
  Both branches of an `if`/`else` must write the same number of lines, or
  the script stops.
- **Names.** Each value line is named after the variable
  `readconf_defaults` reads it into (`srec[1]` becomes `srec1`). When
  PeaZip reads a value and drops it, the name it is written from is used;
  the `[UNUSED]` groups become `unused1`, `unused2`...
- **Checks.** The script stops without writing anything when the reader
  and the writer disagree on the number of lines, a blank or label line is
  stored in a variable, or a text line is not a plain quoted string.

## Translations

`import_translations.py` copies PeaZip's language files
(`res/share/lang/*.txt`) into `lang/` and writes `lang/CREDITS.md` from
each file's header. The files are copied unchanged, except for the header
lines in its `CORRECTIONS` table (`pt-br.txt` names itself "English" in
PeaZip), which it corrects and lists, with the date, under "Changed by
CeaZip" in `lang/CREDITS.md`. If PeaZip changes such a line, the script
stops; update the table.

```sh
python3 -I tools/peazip/import_translations.py /path/to/PeaZip --revision <short commit>
```

`tst_languagefile` checks that every shipped file parses and keeps its
translator credit, and that `lang/CREDITS.md` names each file's language.
