# Source file headers

Every source file starts with a header that gives its license as an SPDX
identifier. The LGPLv3 (through GPLv3 section 5a) requires a modified work
to carry prominent notices that it was modified and when, and the original
copyright notices must be kept, so translated files use a longer header.

## Files translated from PeaZip

```cpp
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: <one-line description of the file>
//
// Translated to C++/Qt 6 from PeaZip's <unit>.pas
// (https://github.com/peazip/PeaZip, revision <short commit>).
//
// Original work: (C) Copyright <years as in the Pascal file> Giorgio Tani
// Translation and modifications: Copyright (C) <year> _luftwaffle and CeaZip contributors
//
// This file is a modified version of the original: it was translated from
// Free Pascal/Lazarus to C++ starting on <YYYY-MM-DD>. Later changes are
// recorded in the Git history.
//
// This library is free software; you can redistribute it and/or modify it
// under the terms of the GNU Lesser General Public License as published by
// the Free Software Foundation; either version 3 of the License, or (at
// your option) any later version. See LICENSE and NOTICE for details.
```

If one C++ file draws on several Pascal units, list each of them. Copy the
years from the Pascal file's own `(C) Copyright` line; when the file has none
(several form units don't), use the years of the PeaZip release you
translated from.

## Files translated from third-party code bundled in PeaZip

Some PeaZip sources are not Giorgio Tani's alone (see the "Do not translate,
or check first" section of the translation plan). If such a file is ever
translated, keep the original author's notice and license word for word,
use that license's SPDX identifier, mark the file as altered, and add the
license text to `LICENSES/`. For example, Wolfgang Ehrhardt's zlib-licensed
units need `SPDX-License-Identifier: Zlib`, his notice, and a line stating
"This is an altered version of the original source."

## New CeaZip files

```cpp
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// CeaZip: <one-line description of the file>
// Copyright (C) <year> _luftwaffle and CeaZip contributors
```
