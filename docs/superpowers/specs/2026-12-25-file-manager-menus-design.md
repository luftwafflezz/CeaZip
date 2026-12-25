# Right-click menus for file managers

**Asked for:** menu options to open a folder in CeaZip, add files and folders
to a new archive, extract, and extract and trash the archive, in Dolphin,
Thunar, GNOME Files and the other major Linux file managers.

## Design

The menus only start `ceazip` with the files selected; what they do is in
CeaZip (`src/app/MenuTasks`), the same whichever file manager asks:

- `ceazip FOLDER`, as before.
- `ceazip --add FILES`: the *Add to archive* dialog, then the task.
- `ceazip --extract ARCHIVES`: each beside itself, one after the other.
- `ceazip --extract-and-trash ARCHIVES`: the same, then the trash.

The main window is made but never shown, so passwords, tarballs, names not
UTF-8 and every backend work as in it. Its task dialogs close by themselves
once done, and stay when something went wrong.

| File manager | How | Needs |
|---|---|---|
| Dolphin, Konqueror, Krusader | service menus | |
| Thunar | a small plugin | `thunar` to build |
| GNOME Files, Caja | one Python extension, filled in for each | `nautilus-python`, `python-caja` |
| Nemo | Nemo actions | |
| PCManFM, PCManFM-Qt | file-manager actions | |

Which archives they offer to extract comes from the desktop entry's
`MimeType`, through CMake.

## Rules for the trash

The archive goes only when all of it is on disk: always a new folder (the
*skip* setting would leave files out silently), no warnings from the
backend, the tar inside a tarball extracted too, no advanced filters, and
the archive unchanged meanwhile. All its volumes go together. It is never
deleted when the trash does not take it.

## Not done another way

- Thunar's custom actions (`uca.xml`) are the user's own file: a package
  cannot add to it, and CeaZip should not edit it. `thunar-archive-plugin`
  has no *extract and trash*, nor folders.
- A C extension for GNOME Files would do without `nautilus-python`, at the
  price of one more library to build against.

## Left out

Texts are in English only. PCManFM offers extraction only for archives of
one type at a time (it matches the selection against each type in turn).
