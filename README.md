# CeaZip

CeaZip is a cross-platform archive manager written in C++ with Qt 6. It is a
translation of [PeaZip](https://github.com/peazip/PeaZip), Giorgio Tani's
free archive manager written in Free Pascal/Lazarus.

The work is at its start: see [docs/translation-plan.md](docs/translation-plan.md)
for how PeaZip's sources map to CeaZip and the order the translation will
follow.

## Building

CeaZip needs:

- CMake 3.21 or later and a C++20 compiler (GCC 11+, Clang 14+ or MSVC 2022)
- Qt 6.4 or later, with the Core, Gui, Widgets and Concurrent modules
  (and Test, for the unit tests)
- Ninja is recommended but not required

Configure, build and run the tests:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

The program is `build/src/app/ceazip` (`ceazip.exe` on Windows,
`ceazip.app` on macOS).

Build options:

| Option | Default | Effect |
|---|---|---|
| `CEAZIP_BUILD_TESTS` | `ON` | Build the Qt Test unit tests in `tests/`. |
| `CEAZIP_WARNINGS_AS_ERRORS` | `OFF` | Fail the build on compiler warnings (CI turns it on). |

### Linux

On Debian or Ubuntu (24.04 or later):

```sh
sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-base-dev-tools
```

On Fedora:

```sh
sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel
```

### Windows

Install Visual Studio 2022 (the "Desktop development with C++" workload,
which includes CMake and Ninja) and Qt 6 for MSVC 2022 from the
[Qt online installer](https://www.qt.io/download-qt-installer-oss). In a
"x64 Native Tools Command Prompt for VS 2022", point CMake at Qt:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64
cmake --build build
```

Add `C:\Qt\6.8.3\msvc2022_64\bin` to `PATH` to run the program and tests
from the build tree, or run `windeployqt` on `ceazip.exe`.

### macOS

```sh
brew install cmake ninja qt
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
```

### Source layout

| Directory | Contents |
|---|---|
| `src/core/` | `ceazip_core` library: QtCore-only logic (no GUI code). |
| `src/app/` | The `ceazip` Qt Widgets application. |
| `tests/` | Qt Test unit tests, one per core module. |
| `cmake/` | Shared CMake settings (warnings, Qt defines). |

More modules (`pea/`, `crypto/`, `launcher/`, `platform/`) are added as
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

CeaZip is an independent project and is not affiliated with or endorsed by
the PeaZip project. Please report CeaZip problems here, not to PeaZip.
